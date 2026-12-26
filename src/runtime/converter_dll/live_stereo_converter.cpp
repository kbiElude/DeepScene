/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/recipe/recipe_loader.h"
#include "capture/api_dump_loader/api_info.h"
#include "common/frame_boundary.h"
#include "common/vtable.h"
#include "interception/hooks/D3D8/types.h"
#include "stereo/session/session_environment.h"
#include "live_stereo_converter.h"
#include "stereo/core/call_draw_class_combiner.h"
#include "stereo/OpenGL/gl_recorded_call_player.h"
#include "bitmap_file_writer.h"
#include "D3D9/d3d9_eye_renderer.h"
#include "D3D9/d3d9_render_target_eye_renderer.h"
#include "environment_variable_reader.h"
#include "own_call_scope.h"
#include "scoped_tick_adder.h"
#include <array>
#include <set>
#include <stdlib.h>
#include <string.h>
#include <Windows.h>

Stereo::ConverterDLL::LiveStereoConverter::LiveStereoConverter(const Stereo::Session::SessionInfo&              in_session_info,
                                                               const Analysis::Recipe::Recipe&                  in_recipe,
                                                               std::unique_ptr<Stereo::Transport::FrameChannel> in_channel_ptr)
    :m_channel_ptr(std::move(in_channel_ptr) ),
     m_log        (in_session_info)
{
    const auto write_failure_func = [this](const std::string& in_message)
    {
        write_failure_and_exit(in_message);
    };

    /* If the converter finds that it cannot convert the application correctly, it ends the application and writes the reason to the log. */
    m_live_state.core_ptr.reset(new Stereo::Core::RecipeStereoPlanner(in_recipe,
                                                                      write_failure_func) );

    m_live_state.finish_detector = Stereo::Core::FinishedApplicationDetector(in_recipe.finish_condition);

    /* Register the callbacks for the calls that the call analyzer follows (Direct3D 7, Direct3D 8 and OpenGL). A Direct3D 8 frame is passed on before
     * the present, because the content of the back buffer after a present is undefined.
     */
    /* A call that nothing in the converter reads gets no callback, so the application's call costs what it costs without the converter. The calls that set a value for
     * the vertices that follow (a color, a normal, a texture coordinate) are such calls: the analysis leaves them out, and the renderer ignores them, except that a recipe
     * which serves pixel reads from one picture drops the picture on any call. A call that passes a vertex is analysed before it is made and has no result, so it needs no
     * callback after it.
     */
    const bool is_picture_dropped_by_any_call = m_live_state.core_ptr->get_caches_pixel_reads();

    /* The immediate-mode blocks of an OpenGL application (glBegin to glEnd) can be recorded and made again for each eye, instead of being compiled into a display list that the driver
     * calls. The recipe says so (record_immediate_mode_blocks); a person can set APISTEREO_RECORD_IMMEDIATE_MODE_BLOCKS to 1 or 0 to decide it for a run. A recipe that serves pixel reads
     * from one picture needs a callback on every call, which the recording does not give, so such a recipe never records.
     */
    bool records_immediate_mode_blocks = m_live_state.core_ptr->get_records_immediate_mode_blocks();
    bool is_recording_set_by_person    = false;

    {
        float value = 0.0f;

        if (EnvironmentVariableReader::get_number("APISTEREO_RECORD_IMMEDIATE_MODE_BLOCKS",
                                                  &value) )
        {
            records_immediate_mode_blocks = (value != 0.0f);
            is_recording_set_by_person    = true;
        }
    }

    const bool is_recording_refused = (records_immediate_mode_blocks && is_picture_dropped_by_any_call);

    if (is_recording_refused)
    {
        records_immediate_mode_blocks = false;

        m_log.write("The immediate-mode blocks are not recorded: the recipe serves pixel reads from one picture (cache_pixel_reads), which needs a callback on every call");
    }

    if (in_recipe.shader_edit_set.is_enabled)
    {
        const auto write_log_func = [this](const std::string& in_message)
        {
            m_log.write(in_message);
        };

        /* An application that computes with pixel shaders has a list of them in its recipe. */
        const bool has_pixel_shader_list = (in_recipe.shader_edit_set.pixel_shader_vec.empty() == false);

        if (has_pixel_shader_list)
        {
            m_live_state.d3d9_renderer_ptr.reset(new D3D9RenderTargetEyeRenderer(in_recipe,
                                                                                 write_failure_func,
                                                                                 write_log_func) );
        }
        else
        {
            m_live_state.d3d9_renderer_ptr.reset(new D3D9EyeRenderer(in_recipe,
                                                                     write_failure_func,
                                                                     write_log_func) );
        }
    }

    for (uint32_t n_api_func = 0;
                  n_api_func < APIInterceptor::APIFUNCTION_COUNT;
                ++n_api_func)
    {
        const auto function    = static_cast<APIInterceptor::APIFunction>(n_api_func);
        const bool is_d3d9     = (Capture::APIDumpLoader::get_api_group(function) == Capture::APIDumpLoader::APIGroup::D3D9);
        bool       has_handler = false;

        if (is_d3d9)
        {
            const bool is_d3d9_call_followed = (m_live_state.d3d9_renderer_ptr != nullptr                  &&
                                                m_live_state.d3d9_renderer_ptr->is_followed(function) );

            if (is_d3d9_call_followed)
            {
                APIInterceptor::register_for_pre_callback(function,
                                                         &LiveStereoConverter::on_pre_callback,
                                                          this);

                if (m_live_state.d3d9_renderer_ptr->is_followed_after_the_call(function) )
                {
                    APIInterceptor::register_for_post_callback(function,
                                                              &LiveStereoConverter::on_post_callback,
                                                               this);
                }
            }
            else
            if (m_live_state.d3d9_renderer_ptr == nullptr                                                  &&
                function                       == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE)
            {
                APIInterceptor::register_for_pre_callback(function,
                                                         &LiveStereoConverter::on_unconverted_d3d9_device_callback,
                                                          this);
            }

            /* The hook of a call without a callback makes no data chunks, so there is nothing to release. */
            has_handler = true;
        }
        else
        if (LiveCallAnalyzer::is_followed(function) )
        {
            /* A block that is recorded needs only the renderer to see its calls. The analysis is not given the vertex calls that the recorder holds: it is given how many
             * there were when the block ends (see on_pre()).
             */
            Stereo::OpenGL::RecordedCallLayout layout;

            const bool is_attribute = LiveCallAnalyzer::is_attribute_call(function);
            const bool is_recorded  = (records_immediate_mode_blocks                                               &&
                                       (is_attribute                                                                ||
                                        (Stereo::OpenGL::GLRecordedCallPlayer::find_layout(function,
                                                                                          &layout)                  &&
                                         Stereo::OpenGL::GLRecordedCallPlayer::is_vertex  (layout.kind) ) ) );
            const bool is_unneeded  = (is_picture_dropped_by_any_call == false &&
                                       is_attribute                            &&
                                       records_immediate_mode_blocks == false);

            if (is_recorded)
            {
                APIInterceptor::register_for_pre_callback(function,
                                                         &LiveStereoConverter::on_attribute_callback,
                                                          this);

                has_handler = true;
            }
            else
            if (is_unneeded == false)
            {
                if (LiveCallAnalyzer::is_analyzed_before_the_call(function) == false)
                {
                    APIInterceptor::register_for_post_callback(function,
                                                              &LiveStereoConverter::on_post_callback,
                                                               this);
                }

                APIInterceptor::register_for_pre_callback(function,
                                                         &LiveStereoConverter::on_pre_callback,
                                                          this);

                has_handler = true;
            }
        }

        /* A hook makes the data chunks of its call whether the converter looks at the call or not, and a chunk that nobody releases is kept
         * for as long as the application runs.
         */
        if (has_handler == false)
        {
            APIInterceptor::register_for_post_callback(function,
                                                      &LiveStereoConverter::on_unused_post_callback,
                                                       this);
            APIInterceptor::register_for_pre_callback (function,
                                                      &LiveStereoConverter::on_unused_pre_callback,
                                                       this);
        }
    }

    /* Environment variables that set the values normally set by the viewer, for a run without the viewer, and that dump frames for inspection. */
    {
        float value = 0.0f;

        if (EnvironmentVariableReader::get_number("APISTEREO_EYE_SEPARATION",
                                                  &value) )
        {
            m_live_state.core_ptr->set_eye_separation(value);

            m_log.write("The eye separation is "           +
                        std::to_string(value)              +
                        ", from APISTEREO_EYE_SEPARATION");
        }

        if (EnvironmentVariableReader::get_number("APISTEREO_DEPTH_STRENGTH",
                                                  &value) )
        {
            m_live_state.core_ptr->set_depth_strength(value);

            m_log.write("The strength of the 3D is "       +
                        std::to_string(value)              +
                        ", from APISTEREO_DEPTH_STRENGTH");
        }

        if (EnvironmentVariableReader::get_number("APISTEREO_PUSH_OVERLAY",
                                                  &value) )
        {
            m_live_state.core_ptr->set_is_overlay_pushed(value != 0.0f);

            m_live_state.is_overlay_push_forced = true;

            m_log.write("What the recipe leaves alone is pushed toward the viewer: " +
                        std::to_string(value != 0.0f)                                +
                        ", from APISTEREO_PUSH_OVERLAY");
        }

        if (EnvironmentVariableReader::get_number("APISTEREO_DUMP_EVERY",
                                                  &value) )
        {
            m_live_state.dump_every = static_cast<uint64_t>(value);
        }

        if (EnvironmentVariableReader::get_number("APISTEREO_DUMP_FIRST_FRAME",
                                                  &value) )
        {
            m_live_state.dump_first_frame = static_cast<uint64_t>(value);
        }

        if (EnvironmentVariableReader::get_number("APISTEREO_DUMP_FRAME",
                                                  &value) )
        {
            m_live_state.dump_frame = static_cast<uint64_t>(value);
        }

        m_live_state.is_scene_dump_enabled = EnvironmentVariableReader::is_set("APISTEREO_DUMP_SCENES");
    }

    /* What to do when no screen keeps time comes from the recipe, and the person can override it for a run. It is the same for every API. */
    Analysis::Recipe::FramePacing frame_pacing = in_recipe.frame_pacing;

    {
        float frames_per_second = 0.0f;

        if (EnvironmentVariableReader::get_number("APISTEREO_FRAME_RATE",
                                                  &frames_per_second) )
        {
            if (frames_per_second >= 1.0f)
            {
                frame_pacing.frames_per_second = frames_per_second;
                frame_pacing.mode              = Analysis::Recipe::FramePacingMode::HOLD_TO_RATE;
            }
            else
            {
                frame_pacing.mode = Analysis::Recipe::FramePacingMode::SCREEN_ONLY;
            }
        }

        if (EnvironmentVariableReader::is_set("APISTEREO_NO_FRAME_LIMIT") )
        {
            frame_pacing.mode = Analysis::Recipe::FramePacingMode::SCREEN_ONLY;
        }

        m_log.write( (frame_pacing.mode == Analysis::Recipe::FramePacingMode::HOLD_TO_RATE) ? "With no screen to keep time, the application is held to " +
                                                                                              std::to_string(static_cast<int>(frame_pacing.frames_per_second) ) +
                                                                                              " frames a second"
                                                                                            : "With no screen to keep time, the application runs free");

        if (frame_pacing.max_frames_per_second > 0.0f)
        {
            m_log.write("With or without a screen, the application is never faster than " +
                        std::to_string(static_cast<int>(frame_pacing.max_frames_per_second) ) +
                        " frames a second");
        }
    }

    m_live_state.d3d7_renderer_ptr.reset(new D3D7EyeRenderer(m_live_state.core_ptr.get(),
                                                            &m_live_state.d3d7_windowed_mode) );
    m_live_state.d3d8_renderer_ptr.reset(new D3D8EyeRenderer(m_live_state.core_ptr.get() ));

    {
        std::unique_ptr<Stereo::Transport::IFrameExporter> d3d7_exporter_ptr(new D3D7HostMemoryExporter(m_channel_ptr.get(),
                                                                                                        frame_pacing) );
        std::unique_ptr<Stereo::Transport::IFrameExporter> d3d8_exporter_ptr(new D3D8HostMemoryExporter(m_channel_ptr.get(),
                                                                                                        frame_pacing) );
        std::unique_ptr<Stereo::Transport::IFrameExporter> d3d9_exporter_ptr(new D3D9HostMemoryExporter(m_channel_ptr.get(),
                                                                                                        frame_pacing) );

        /* The picture inside the eye images. The Direct3D 8 scaler exists only with an eye size. */
        const auto get_d3d7_picture_func = [this]()
        {
            return m_live_state.d3d7_windowed_mode.get_placement().get_picture();
        };
        const auto get_d3d8_picture_func = [this]()
        {
            return (m_live_state.scaler_ptr != nullptr) ? m_live_state.scaler_ptr->get_placement().get_picture()
                                                        : Stereo::Core::PixelRect();
        };
        const auto get_d3d9_picture_func = [this]()
        {
            return m_live_state.d3d9_renderer_ptr->get_placement().get_picture();
        };

        m_paced_frame_publisher_ptr.reset     (new PacedFramePublisher(std::move(d3d8_exporter_ptr),
                                                                       get_d3d8_picture_func,
                                                                       m_log) );
        m_d3d7_paced_frame_publisher_ptr.reset(new PacedFramePublisher(std::move(d3d7_exporter_ptr),
                                                                       get_d3d7_picture_func,
                                                                       m_log) );
        m_d3d9_paced_frame_publisher_ptr.reset(new PacedFramePublisher(std::move(d3d9_exporter_ptr),
                                                                       get_d3d9_picture_func,
                                                                       m_log) );
    }

    {
        /* The viewer reports the size of the eye images before it starts the application, because the device is created with it. */
        uint32_t target_height = 0;
        uint32_t target_width  = 0;

        bool is_shown_elsewhere = m_channel_ptr->get_target_eye_size(&target_width,
                                                                     &target_height);

        /* Environment variables that set the size for a run without VRPlayer. VRPlayer reports it through the channel. */
        {
            float height = 0.0f;
            float width  = 0.0f;

            if (is_shown_elsewhere == false)
            {
                const bool has_width = EnvironmentVariableReader::get_number("APISTEREO_TARGET_EYE_WIDTH",
                                                                             &width);

                if (has_width)
                {
                    const bool has_height = EnvironmentVariableReader::get_number("APISTEREO_TARGET_EYE_HEIGHT",
                                                                                  &height);

                    if (has_height)
                    {
                        target_height      = static_cast<uint32_t>(height);
                        target_width       = static_cast<uint32_t>(width);
                        is_shown_elsewhere = true;

                        m_log.write("The images of the eyes are " + std::to_string(target_width) + " x " + std::to_string(target_height) + ", from APISTEREO_TARGET_EYE_WIDTH and APISTEREO_TARGET_EYE_HEIGHT");
                    }
                }
            }
        }

        /* When a viewer reports the size of the eye images (0 x 0: the size the application asks for), the application is not shown on the screen
         * and its window is made invisible. Without a viewer the application stays on the screen as it is and its window is left alone.
         */
        m_live_state.d3d7_windowed_mode.set_target_eye_size(target_width,
                                                            target_height);
        m_live_state.d3d7_windowed_mode.set_is_enabled     (is_shown_elsewhere);
        m_live_state.d3d9_window_hider.set_is_enabled      (is_shown_elsewhere);

        if (m_live_state.d3d9_renderer_ptr != nullptr)
        {
            m_live_state.d3d9_renderer_ptr->set_target_eye_size(target_width,
                                                                target_height);
        }

        m_live_state.gl_renderer_ptr.reset(new GLEyeRenderer(m_live_state.core_ptr.get(),
                                                             is_shown_elsewhere,
                                                             target_width,
                                                             target_height) );

        const auto get_gl_chunk_func = [this](const uint32_t& in_chunk_id,
                                              const void**    out_data_ptr_ptr,
                                              uint32_t*       out_n_bytes_ptr)
        {
            return m_live_state.call_analyzer.get_last_call_chunk(in_chunk_id,
                                                                  out_data_ptr_ptr,
                                                                  out_n_bytes_ptr);
        };

        m_live_state.gl_renderer_ptr->set_get_chunk_func(get_gl_chunk_func);

        m_live_state.gl_renderer_ptr->set_records_immediate_mode_blocks(records_immediate_mode_blocks);

        /* The right eye can be drawn once for a run of the application's calls, after the left eye was drawn for each block (see GLRunRecorder). The recipe says so (render_left_then_right_eye);
         * a person can set APISTEREO_RENDER_LEFT_THEN_RIGHT_EYE to 1 or 0 to decide it for a run. The blocks must be recorded, because a run holds the calls that were recorded.
         */
        {
            bool  is_set_by_person = false;
            float value            = 0.0f;
            bool  renders          = m_live_state.core_ptr->get_renders_left_then_right_eye();

            if (EnvironmentVariableReader::get_number("APISTEREO_RENDER_LEFT_THEN_RIGHT_EYE",
                                                      &value) )
            {
                renders          = (value != 0.0f);
                is_set_by_person = true;
            }

            if (renders &&
                records_immediate_mode_blocks == false)
            {
                renders = false;

                m_log.write("The right eye is not drawn once for a run of calls: the immediate-mode blocks are not recorded, which a run needs");
            }

            m_live_state.gl_renderer_ptr->set_defers_right_eye(renders);

            if (renders)
            {
                m_log.write( (is_set_by_person) ? "The right eye is drawn once for a run of the application's calls, after the left eye, from APISTEREO_RENDER_LEFT_THEN_RIGHT_EYE"
                                                : "The right eye is drawn once for a run of the application's calls, after the left eye, from the render_left_then_right_eye of the recipe");
            }
        }

        if (records_immediate_mode_blocks)
        {
            m_log.write( (is_recording_set_by_person) ? "The immediate-mode blocks (glBegin to glEnd) are recorded and made again for each eye, from APISTEREO_RECORD_IMMEDIATE_MODE_BLOCKS"
                                                    : "The immediate-mode blocks (glBegin to glEnd) are recorded and made again for each eye, from the record_immediate_mode_blocks of the recipe");
        }

        const auto get_gl_matrices_func = [this](std::array<float, 16>* out_modelview_f32mat_ptr,
                                                 std::array<float, 16>* out_projection_f32mat_ptr,
                                                 uint32_t*              out_matrix_mode_ptr)
        {
            return m_live_state.call_analyzer.get_current_gl_matrices(out_modelview_f32mat_ptr,
                                                                      out_projection_f32mat_ptr,
                                                                      out_matrix_mode_ptr);
        };

        m_live_state.gl_renderer_ptr->set_get_matrices_func(get_gl_matrices_func);

        {
            /* A run that writes images to files needs their pixels, which a shared texture does not give the converter. A person can set
             * APISTEREO_SHARE_TEXTURES to 0 to send the images through the memory of the processor.
             */
            float share_value = 1.0f;

            const bool is_share_set = EnvironmentVariableReader::get_number("APISTEREO_SHARE_TEXTURES",
                                                                            &share_value);
            const bool may_share    = (m_live_state.dump_every            == 0     &&
                                       m_live_state.dump_frame            == 0     &&
                                       m_live_state.is_scene_dump_enabled == false &&
                                       (is_share_set == false || share_value != 0.0f) );

            GLFrameExporter* const                             exporter_ptr    = new GLFrameExporter(m_channel_ptr.get(),
                                                                                                     frame_pacing,
                                                                                                     m_log,
                                                                                                     may_share);
            std::unique_ptr<Stereo::Transport::IFrameExporter> gl_exporter_ptr(exporter_ptr);

            const auto takes_targets_func = [exporter_ptr](const GLEyeTargets& in_targets)
            {
                return exporter_ptr->prepare_sharing(in_targets);
            };

            m_live_state.gl_renderer_ptr->set_takes_targets_func(takes_targets_func);

            m_gl_paced_frame_publisher_ptr.reset(new PacedFramePublisher(std::move(gl_exporter_ptr),
                                                                         PacedFramePublisher::PictureFunc(), /* the images of OpenGL carry their picture */
                                                                         m_log) );
        }

        const auto get_render_target_func = [this]()
        {
            return m_live_state.d3d8_renderer_ptr->get_render_target_ptr();
        };

        const auto write_log_func = [this](const std::string& in_message)
        {
            m_log.write(in_message);
        };

        m_live_state.scaler_ptr.reset(new D3D8ResolutionScaler(target_width,
                                                               target_height,
                                                               m_live_state.core_ptr.get(),
                                                               get_render_target_func,
                                                               write_log_func) );

        const auto restore_chunk_func = [this](const APIInterceptor::APIFunction& in_function,
                                               std::vector<uint8_t>*              inout_chunk_ptr)
        {
            m_live_state.scaler_ptr->restore_chunk(in_function,
                                                   inout_chunk_ptr);
        };

        /* The analysis must see the application as it asked to be, or the signatures of its draws would depend on the scale. */
        m_live_state.call_analyzer.set_chunk_func(restore_chunk_func);
    }

    for (const auto& note : Analysis::Recipe::RecipeLoader::describe_pass_selectors_live_ignores(in_recipe) )
    {
        m_log.write("Warning: " +
                    note);
    }

    m_log.write("The converter is loaded");
}

Stereo::ConverterDLL::LiveStereoConverter::~LiveStereoConverter()
{
    m_log.write("The converter is removed");
}

void Stereo::ConverterDLL::LiveStereoConverter::count_draw(const Analysis::Recipe::DrawClass& in_draw_class)
{
    switch (in_draw_class)
    {
        case Analysis::Recipe::DrawClass::SKIPPED:
        {
            m_live_state.n_skipped_draws++;

            break;
        }

        case Analysis::Recipe::DrawClass::UNAFFECTED:
        {
            m_live_state.n_unaffected_draws++;

            break;
        }

        case Analysis::Recipe::DrawClass::AFFECTED:
        default:
        {
            m_live_state.n_affected_draws++;

            break;
        }
    }
}

void Stereo::ConverterDLL::LiveStereoConverter::count_frame(std::vector<std::string>* out_log_line_vec_ptr)
{
    constexpr uint64_t N_FRAMES_BETWEEN_STATISTICS = 600;

    const uint64_t n_draws            = get_n_draws();
    const uint64_t n_draws_of_frame   = n_draws - m_live_state.n_draws_before_frame;
    const uint64_t now_n_milliseconds = ::GetTickCount64();
    const bool     is_finished        = m_live_state.finish_detector.on_frame_ended(n_draws_of_frame,
                                                                                    now_n_milliseconds);

    m_live_state.n_draws_before_frame = n_draws;

    m_live_state.n_frames++;

    if (is_finished                 == true  &&
        m_live_state.is_finish_told == false)
    {
        m_channel_ptr->set_application_finished();

        m_live_state.is_finish_told = true;

        out_log_line_vec_ptr->push_back("The application has shown everything (finished_when), after " +
                                        std::to_string(m_live_state.n_frames)                          +
                                        " frames");
    }

    /* The first frame shows that the calls of the application reach the converter, and how far the application has come. */
    if (m_live_state.n_frames == 1)
    {
        out_log_line_vec_ptr->push_back("The first frame ends, after " +
                                        std::to_string(n_draws)        +
                                        " draws");
    }

    if (m_live_state.n_frames % N_FRAMES_BETWEEN_STATISTICS == 0)
    {
        out_log_line_vec_ptr->push_back(make_statistics_line() );
    }

    read_channel_settings(out_log_line_vec_ptr);
}

std::unique_ptr<Stereo::ConverterDLL::LiveStereoConverter> Stereo::ConverterDLL::LiveStereoConverter::create_ptr()
{
    std::string                  error;
    std::unique_ptr<LiveStereoConverter>   result_ptr;
    Stereo::Session::SessionInfo session_info;

    if (Stereo::Session::SessionEnvironment::read(&session_info) )
    {
        Analysis::Recipe::Recipe recipe;
        auto                     channel_ptr = Stereo::Transport::FrameChannel::open_ptr(session_info.session_id,
                                                                                        &error);

        if (channel_ptr != nullptr)
        {
            const bool is_recipe_loaded = Analysis::Recipe::RecipeLoader::load(session_info.recipe_path,
                                                                               &recipe,
                                                                               &error);

            if (is_recipe_loaded)
            {
                result_ptr.reset(new LiveStereoConverter(session_info,
                                                         recipe,
                                                         std::move(channel_ptr) ));
            }
        }
    }

    return result_ptr;
}

bool Stereo::ConverterDLL::LiveStereoConverter::find_dump_path(std::string* out_path_ptr) const
{
    const uint64_t n_frame         = m_live_state.n_frames;
    const bool     is_every_dumped = (m_live_state.dump_every           != 0                             &&
                                      n_frame                           >= m_live_state.dump_first_frame &&
                                      n_frame % m_live_state.dump_every == 0);
    const bool     is_one_dumped   = (m_live_state.dump_frame != 0                        &&
                                      m_live_state.dump_frame == n_frame);
    bool           result          = false;

    if (is_every_dumped ||
        is_one_dumped)
    {
        char temp_i8vec260[MAX_PATH] = {};

        if (::GetTempPathA(MAX_PATH,
                           temp_i8vec260) != 0)
        {
            *out_path_ptr = std::string(temp_i8vec260) +
                            "apistereo_frame_"         +
                            std::to_string(n_frame)    +
                            ".bmp";
            result        = true;
        }
    }

    return result;
}

bool Stereo::ConverterDLL::LiveStereoConverter::follow_frame(const uint64_t&                 in_scene_key,
                                                             const bool&                     in_has_depth,
                                                             const Stereo::Core::DepthRange& in_depth_range,
                                                             const float&                    in_projection_scale,
                                                             const uint32_t&                 in_depth_lag)
{
    LARGE_INTEGER frame_qpc;
    LARGE_INTEGER frequency;

    /* The eyes follow a scene over time, not over a number of frames, so the core needs the time that this frame took after the previous one. */
    ::QueryPerformanceCounter  (&frame_qpc);
    ::QueryPerformanceFrequency(&frequency);

    if (m_live_state.last_frame_qpc != 0)
    {
        const double frame_seconds = static_cast<double>(frame_qpc.QuadPart - m_live_state.last_frame_qpc) / static_cast<double>(frequency.QuadPart);

        m_live_state.core_ptr->set_frame_interval_seconds(static_cast<float>(frame_seconds) );
    }

    m_live_state.last_frame_qpc = frame_qpc.QuadPart;

    const bool result = m_live_state.core_ptr->on_frame_ended(in_scene_key,
                                                              in_has_depth,
                                                              in_depth_range,
                                                              in_projection_scale,
                                                              in_depth_lag);

    if (result)
    {
        m_live_state.last_depth_range      = in_depth_range;
        m_live_state.last_projection_scale = in_projection_scale;

        m_live_state.n_measured_frames++;
    }

    return result;
}

uint64_t Stereo::ConverterDLL::LiveStereoConverter::get_n_draws() const
{
    uint64_t result = m_live_state.n_affected_draws   +
                      m_live_state.n_skipped_draws    +
                      m_live_state.n_unaffected_draws;

    /* The renderer of Direct3D 9 counts its draws itself. */
    if (m_live_state.d3d9_renderer_ptr != nullptr)
    {
        const EyeRendererStatistics statistics = m_live_state.d3d9_renderer_ptr->get_statistics();

        result += statistics.n_scene_draws  +
                  statistics.n_single_draws;
    }

    return result;
}

std::unique_lock<Utils::Parallel::SrwMutex> Stereo::ConverterDLL::LiveStereoConverter::lock_state_for_call(const APIInterceptor::APIFunction& in_api_func)
{
    std::unique_lock<Utils::Parallel::SrwMutex> result;

    /* A graphics driver calls GetDC from threads of its own while a thread of the application, which holds the lock, waits for the driver.
     * Waiting for the lock would then never end.
     */
    if (in_api_func == APIInterceptor::APIFUNCTION_USER32_GETDC)
    {
        result = std::unique_lock<Utils::Parallel::SrwMutex>(m_live_state.mutex,
                                                             std::try_to_lock);
    }
    else
    {
        result = std::unique_lock<Utils::Parallel::SrwMutex>(m_live_state.mutex);
    }

    return result;
}

std::string Stereo::ConverterDLL::LiveStereoConverter::make_statistics_line() const
{
    /* The application uses one API, so only one of the two renderers has twins. */
    const uint64_t n_failed_twins = m_live_state.d3d7_renderer_ptr->get_n_failed_twins() + m_live_state.d3d8_renderer_ptr->get_n_failed_twins();
    const uint64_t n_twins        = m_live_state.d3d7_renderer_ptr->get_n_twins       () + m_live_state.d3d8_renderer_ptr->get_n_twins       ();
    LARGE_INTEGER  frequency;

    ::QueryPerformanceFrequency(&frequency);

    const double      n_frames_d = static_cast<double>((m_live_state.n_frames > 0) ? m_live_state.n_frames : 1);
    const std::string cost_text  = ", the callbacks took "                                                                                                                    +
                                   std::to_string(1000.0 * static_cast<double>(m_live_state.n_callback_ticks.load() ) / static_cast<double>(frequency.QuadPart) / n_frames_d) +
                                   " ms a frame, "                                                                                                                            +
                                   std::to_string(1000.0 * static_cast<double>(m_live_state.n_draw_ticks.load    () ) / static_cast<double>(frequency.QuadPart) / n_frames_d) +
                                   " of them in the draws";
    const std::string twin_text  = (n_twins + n_failed_twins > 0) ? ", "                                                                      +
                                                                    std::to_string(n_twins)                                                   +
                                                                    " surfaces with a twin, "                                                 +
                                                                    std::to_string(n_failed_twins)                                            +
                                                                    " twins that could not be made, "                                         +
                                                                    std::to_string(m_live_state.d3d7_renderer_ptr->get_n_unmirrored_calls() ) +
                                                                    " calls not made for the right eye"                                       +
                                                                    ", "                                                                      +
                                                                    std::to_string(m_live_state.d3d7_renderer_ptr->get_n_pixel_calls() )      +
                                                                    " calls on the back buffer in pixels it no longer has"
                                                                  : std::string();

    const auto&       gl_stats  = m_live_state.gl_renderer_ptr->get_statistics();
    const std::string gl_text   = (m_live_state.gl_renderer_ptr->is_ready() ) ? ", OpenGL: "                                                  +
                                                                                    std::to_string(gl_stats.n_block_draws)             +
                                                                                    " blocks, "                                        +
                                                                                    std::to_string(gl_stats.n_array_draws)             +
                                                                                    " array draws, "                                    +
                                                                                    std::to_string(gl_stats.n_list_draws)              +
                                                                                    " list calls, "                                     +
                                                                                    std::to_string(gl_stats.n_skipped_draws)           +
                                                                                    " skipped, "                                        +
                                                                                    std::to_string(gl_stats.n_camera_attached_draws)   +
                                                                                    " attached to the camera, "                         +
                                                                                    std::to_string(gl_stats.n_clears)                  +
                                                                                    " clears, "                                         +
                                                                                    std::to_string(gl_stats.n_texture_copies)          +
                                                                                    " texture copies, "                                 +
                                                                                    std::to_string(gl_stats.n_twin_textures)           +
                                                                                    " twin textures, "                                  +
                                                                                    std::to_string(gl_stats.n_unmirrored_calls)        +
                                                                                    " calls made for the left eye only, "                +
                                                                                    std::to_string(gl_stats.n_recorded_blocks)         +
                                                                                    " blocks made from a recording, "                    +
                                                                                    std::to_string(gl_stats.n_fallback_blocks)         +
                                                                                    " of them handed to a display list" +
                                                                                    ", "                                              +
                                                                                    std::to_string(gl_stats.n_runs)                    +
                                                                                    " runs of the right eye ("                          +
                                                                                    std::to_string(gl_stats.n_run_draws)               +
                                                                                    " blocks, "                                         +
                                                                                    std::to_string(gl_stats.n_run_states)              +
                                                                                    " state calls, "                                    +
                                                                                    std::to_string(gl_stats.n_run_mismatches)          +
                                                                                    " mismatches)"
                                                                                  : std::string();

    std::string d3d9_text;

    if (m_live_state.d3d9_renderer_ptr != nullptr)
    {
        const float convergence_distance = m_live_state.core_ptr->get_effective_convergence_distance();
        const auto  d3d9_stats           = m_live_state.d3d9_renderer_ptr->get_statistics();
        const float eye_separation       = m_live_state.core_ptr->get_effective_eye_separation();

        d3d9_text = ", Direct3D 9: "                                 +
                    std::to_string(d3d9_stats.n_scene_draws)         +
                    " draws made for each eye, "                     +
                    std::to_string(d3d9_stats.n_single_draws)        +
                    " made once, "                                   +
                    std::to_string(d3d9_stats.n_failed_draws)        +
                    " refused by the device, "                       +
                    std::to_string(d3d9_stats.n_eye_textures)        +
                    " textures for each eye, the depth measured in " +
                    std::to_string(m_live_state.n_measured_frames)   +
                    " frames, the eyes now "                         +
                    std::to_string(eye_separation)                   +
                    " apart and converged at "                       +
                    std::to_string(convergence_distance);
    }

    return "After "                                                       +
           std::to_string(m_live_state.n_frames)                          +
           " frames: "                                                    +
           std::to_string(m_live_state.n_affected_draws)                  +
           " affected draws, "                                            +
           std::to_string(m_live_state.n_unaffected_draws)                +
           " unaffected, "                                                +
           std::to_string(m_live_state.n_skipped_draws)                   +
            " skipped, "                                                  +
           std::to_string(m_live_state.core_ptr->get_n_unknown_draws() )  +
           " of a signature the recipe does not know, "                   +
           std::to_string(m_live_state.core_ptr->get_n_unknown_frames() ) +
           " frames of a scene it has no distance for, "                  +
           std::to_string(m_live_state.n_kept_matrices)                   +
           " matrices kept"                                               +
           twin_text                                                      +
           gl_text                                                        +
           d3d9_text                                                      +
           cost_text;
}

void Stereo::ConverterDLL::LiveStereoConverter::on_d3d7_frame_ending(const APIInterceptor::APIFunction&         in_api_func,
                                                                     const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                                     std::vector<std::string>*                  out_log_line_vec_ptr)
{
    /* The frame that a flip is about to show is in the back buffer of the surface that the flip is called for. */
    if (in_api_func == APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAWSURFACE7_FLIP)
    {
        pass_d3d7_frame(const_cast<void*>(in_arguments_ptr[0].get_ptr() ),
                        nullptr); /* in_back_buffer_ptr: the one the primary surface has */

        m_live_state.d3d7_windowed_mode.keep_windows_invisible();
    }
    else
    /* An application in a window shows its frame by blitting the surface it rendered to onto the primary surface. That surface is the frame. */
    if (in_api_func == APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAWSURFACE7_BLT     ||
        in_api_func == APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAWSURFACE7_BLTFAST)
    {
        constexpr uint32_t SOURCE_ARGUMENT = 2;

        pass_d3d7_frame(const_cast<void*>(in_arguments_ptr[0].get_ptr() ),
                        const_cast<void*>(in_arguments_ptr[SOURCE_ARGUMENT].get_ptr() ) );

        m_live_state.d3d7_windowed_mode.keep_windows_invisible();
    }

    /* Log the notes about calls that were not made for the right eye (the first calls of each kind). */
    for (const auto& note : m_live_state.d3d7_renderer_ptr->take_unmirrored_notes() )
    {
        out_log_line_vec_ptr->push_back(note);
    }

    count_frame(out_log_line_vec_ptr);
}

void Stereo::ConverterDLL::LiveStereoConverter::on_d3d9_frame_ended()
{
    const auto report = m_live_state.d3d9_renderer_ptr->take_frame_report();

    follow_frame(report.scene_key,
                 report.has_depth,
                 report.depth_range,
                 report.projection_x_scale,
                 report.depth_lag);

    const float convergence_distance = m_live_state.core_ptr->get_effective_convergence_distance();
    const float eye_separation       = m_live_state.core_ptr->get_effective_eye_separation      ();

    m_live_state.d3d9_renderer_ptr->set_eye_placement(eye_separation,
                                                      convergence_distance);
}

void Stereo::ConverterDLL::LiveStereoConverter::on_d3d9_post(const APIInterceptor::APIFunction&         in_api_func,
                                                             const uint32_t&                            in_n_arguments,
                                                             const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                             const APIInterceptor::APIFunctionArgument& in_returned_value)
{
    const HRESULT hresult = (in_returned_value.type == APIInterceptor::ARGTYPE_I32) ? static_cast<HRESULT>(in_returned_value.get_i32() )
                                                                                    : static_cast<HRESULT>(in_returned_value.get_u32() );

    {
        const std::unique_lock<Utils::Parallel::SrwMutex> lock = lock_state_for_call(in_api_func);

        m_live_state.d3d9_renderer_ptr->on_post(in_api_func,
                                                in_arguments_ptr,
                                                hresult);
    }

    /* The lock is not held for the rest: a window that is hidden sends messages to the application, which can make calls of its own, and the wait can last a whole frame. */
    if (in_api_func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_PRESENT)
    {
        m_live_state.d3d9_window_hider.keep_windows_invisible();

        m_d3d9_paced_frame_publisher_ptr->wait_for_pace();
    }
    else
    if (SUCCEEDED(hresult)                                                      &&
        (in_api_func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE ||
         in_api_func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET) )
    {
        auto* const device_ptr = m_live_state.d3d9_renderer_ptr->get_device_ptr();
        std::string error;

        const bool are_windows_hidden = m_live_state.d3d9_window_hider.hide_windows_of(device_ptr,
                                                                                      &error);

        if (are_windows_hidden == false)
        {
            write_failure_and_exit(error);
        }
    }

    release_chunks(in_n_arguments,
                   in_arguments_ptr);
}

void Stereo::ConverterDLL::LiveStereoConverter::on_d3d9_pre(const APIInterceptor::APIFunction&         in_api_func,
                                                            const uint32_t&                            in_n_arguments,
                                                            const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                            bool*                                      out_should_pass_through_ptr)
{
    const bool               is_present   = (in_api_func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_PRESENT);
    std::vector<std::string> log_line_vec;

    {
        const std::unique_lock<Utils::Parallel::SrwMutex> lock = lock_state_for_call(in_api_func);

        if (is_present)
        {
            count_frame(&log_line_vec);
        }

        *out_should_pass_through_ptr = m_live_state.d3d9_renderer_ptr->on_pre(in_api_func,
                                                                              in_n_arguments,
                                                                              in_arguments_ptr);

        if (is_present)
        {
            std::string dump_path;

            on_d3d9_frame_ended();

            /* The picture is finished now. */
            if (find_dump_path(&dump_path) )
            {
                uint32_t             height       = 0;
                std::vector<uint8_t> pixel_u8_vec;
                uint32_t             width        = 0;
                bool                 is_written   = m_live_state.d3d9_renderer_ptr->read_eyes(&width,
                                                                                              &height,
                                                                                              &pixel_u8_vec);

                if (is_written)
                {
                    is_written = BitmapFileWriter::write(dump_path,
                                                         width,
                                                         height,
                                                         true, /* in_is_top_row_first */
                                                         pixel_u8_vec.data() );
                }

                log_line_vec.push_back((is_written) ? "A frame is written to a file"
                                                    : "A frame cannot be written to a file");
            }
        }
    }

    for (const auto& log_line : log_line_vec)
    {
        m_log.write(log_line);
    }

    if (is_present)
    {
        void* const device_ptr          = m_live_state.d3d9_renderer_ptr->get_device_ptr         ();
        void* const picture_surface_ptr = m_live_state.d3d9_renderer_ptr->get_picture_surface_ptr();

        m_d3d9_paced_frame_publisher_ptr->on_present(device_ptr,
                                                     picture_surface_ptr,
                                                     nullptr); /* in_right_surface_ptr: the picture has both eyes */
    }

    release_chunks(in_n_arguments,
                   in_arguments_ptr);
}

bool Stereo::ConverterDLL::LiveStereoConverter::on_gl_draws(Analysis::Recipe::DrawClass* out_draw_class_ptr,
                                                            bool*                        out_is_pushed_ptr,
                                                            std::vector<std::string>*    out_log_line_vec_ptr)
{
    /* This runs for every block of a live application: the combiner does not allocate. */
    Stereo::Core::CallDrawClassCombiner combiner;

    for (const auto& draw_keys : m_live_state.call_analyzer.get_last_call_draw_key_vec() )
    {
        const auto draw_class = m_live_state.core_ptr->classify_draw(draw_keys.signature_key,
                                                                     draw_keys.cover_key,
                                                                     draw_keys.is_sampling_copied_color);

        count_draw(draw_class);

        combiner.add(draw_class,
                     m_live_state.core_ptr->get_is_last_draw_pushed() );
    }

    *out_draw_class_ptr = combiner.get_draw_class();
    *out_is_pushed_ptr  = combiner.is_pushed     ();

    /* The driver makes all draws of a display list in one call, so they cannot be made for an eye one at a time. If the draws of a list do not all have the same
     * class, the first such list is logged and every one is counted.
     */
    if (combiner.has_many_classes() )
    {
        if (m_live_state.n_mixed_class_calls == 0)
        {
            out_log_line_vec_ptr->push_back("A call of a display list made draws that the recipe makes different things of: it cannot be made for an eye one draw at a time.");
        }

        m_live_state.n_mixed_class_calls++;
    }

    return combiner.has_draws();
}

void Stereo::ConverterDLL::LiveStereoConverter::on_attribute_callback(APIInterceptor::APIFunction                in_api_func,
                                                                      uint32_t                                   in_n_arguments,
                                                                      const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                                      void*                                      in_user_arg_ptr,
                                                                      bool*                                      out_should_pass_through_ptr)
{
    auto* this_ptr         = static_cast<LiveStereoConverter*>(in_user_arg_ptr);
    bool  is_analyzed_here = false;

    if (OwnCallScope::is_active() == false)
    {
        std::lock_guard<Utils::Parallel::SrwMutex> lock(this_ptr->m_live_state.mutex);

        *out_should_pass_through_ptr = this_ptr->m_live_state.gl_renderer_ptr->on_attribute(in_api_func,
                                                                                            in_n_arguments,
                                                                                            in_arguments_ptr);

        /* A list that the application compiles keeps its vertex calls, so the analysis needs them to know what a call of the list draws. Elsewhere it is given only how many vertices
         * a block had (see on_pre()).
         */
        if (this_ptr->m_live_state.gl_renderer_ptr->is_compiling_application_list() )
        {
            is_analyzed_here = this_ptr->m_live_state.call_analyzer.on_attribute(in_api_func,
                                                                                 in_n_arguments,
                                                                                 in_arguments_ptr);
        }
    }

    /* The analysis took the chunks of the call that it was given. For the others, the renderer keeps the values, not the chunk. */
    if (is_analyzed_here == false)
    {
        release_chunks(in_n_arguments,
                       in_arguments_ptr);
    }
}

void Stereo::ConverterDLL::LiveStereoConverter::on_post_callback(APIInterceptor::APIFunction                in_api_func,
                                                                 void*                                      in_user_arg_ptr,
                                                                 uint32_t                                   in_n_arguments_out,
                                                                 const APIInterceptor::APIFunctionArgument* in_arguments_out_ptr,
                                                                 const APIInterceptor::APIFunctionArgument* in_returned_value_ptr)
{
    const bool is_own_call = OwnCallScope::is_active();
    auto*      this_ptr    = static_cast<LiveStereoConverter*>(in_user_arg_ptr);

    if (is_own_call)
    {
        release_chunks(in_n_arguments_out,
                       in_arguments_out_ptr);
    }
    else
    if (Capture::APIDumpLoader::get_api_group(in_api_func) == Capture::APIDumpLoader::APIGroup::D3D9)
    {
        this_ptr->on_d3d9_post(in_api_func,
                               in_n_arguments_out,
                               in_arguments_out_ptr,
                              *in_returned_value_ptr);

        goto end;
    }

    if (is_own_call == false)
    {
        const std::unique_lock<Utils::Parallel::SrwMutex> lock = this_ptr->lock_state_for_call(in_api_func);

        if (lock.owns_lock() == false)
        {
            goto end;
        }

        uint64_t shape_key = 0;

        this_ptr->m_live_state.call_analyzer.on_post(in_api_func,
                                                     in_n_arguments_out,
                                                     in_arguments_out_ptr,
                                                     in_returned_value_ptr);

        /* The draws of the frame that just ended identify the scene (the shape key). The draws that follow are converged for that scene. */
        if (this_ptr->m_live_state.call_analyzer.take_completed_frame_shape_key(&shape_key) )
        {
            /* The depth of the frame as the application drew it, if the recipe has depth measured (see Comfort::measures_depth). Otherwise the core uses the depth baked for this kind of frame. */
            Stereo::Core::DepthRange depth_range;
            float                    projection_scale = 0.0f;

            /* The depth buffer can be read into a graphics card buffer that is not waited for (see GLEyeRenderer::get_depth_lag()). Then the depth
             * that is returned belongs to the previous frame, so it is applied to the scene of that frame.
             */
            const uint32_t depth_lag = this_ptr->m_live_state.gl_renderer_ptr->get_depth_lag();
            const bool     has_depth = this_ptr->m_live_state.gl_renderer_ptr->take_frame_depth(&depth_range,
                                                                                                &projection_scale);

            const bool is_measured = this_ptr->follow_frame(shape_key,
                                                            has_depth,
                                                            depth_range,
                                                            projection_scale,
                                                            depth_lag);

            /* A debugging aid for tuning a recipe: it writes a frame of each scene to a file, together with the key that the recipe knows the scene by. The frame
             * is taken only after the run of frames of the scene has lasted long enough for the eyes to settle. The eyes follow a scene over a fraction of a second,
             * whatever the frame rate is, so this skips scene cuts that last only a frame or two.
             */
            constexpr double N_SECONDS_IN_A_SCENE_TO_SETTLE = 1.5;

            if (shape_key != this_ptr->m_live_state.scene_run_key)
            {
                LARGE_INTEGER run_begin_qpc = {};

                ::QueryPerformanceCounter(&run_begin_qpc);

                this_ptr->m_live_state.scene_run_begin_qpc = run_begin_qpc.QuadPart;
                this_ptr->m_live_state.scene_run_key       = shape_key;
                this_ptr->m_live_state.scene_run_n_samples = 0;
            }

            /* A scene that continues is sampled again, because a scene is not a single picture: the camera moves with the time of the demo. The samples are
             * half a second apart, whatever the frame rate is. Only the run of the scene in which the first sample was written continues.
             */
            constexpr uint32_t N_SAMPLES_OF_A_SCENE      = 60;
            constexpr double   N_SECONDS_BETWEEN_SAMPLES = 0.5;

            bool     is_sampled_now = false;
            uint32_t n_sample       = this_ptr->m_live_state.scene_run_n_samples;

            if (this_ptr->m_live_state.is_scene_dump_enabled &&
                this_ptr->m_live_state.has_last_gl_images)
            {
                LARGE_INTEGER frequency = {};
                LARGE_INTEGER now_qpc   = {};

                ::QueryPerformanceCounter  (&now_qpc);
                ::QueryPerformanceFrequency(&frequency);

                const double n_seconds_in_run       = static_cast<double>(now_qpc.QuadPart - this_ptr->m_live_state.scene_run_begin_qpc)       / static_cast<double>(frequency.QuadPart);
                const double n_seconds_since_sample = static_cast<double>(now_qpc.QuadPart - this_ptr->m_live_state.scene_run_last_sample_qpc) / static_cast<double>(frequency.QuadPart);

                if (n_sample == 0)
                {
                    if (n_seconds_in_run >= N_SECONDS_IN_A_SCENE_TO_SETTLE)
                    {
                        is_sampled_now = this_ptr->m_live_state.scene_seen_set.insert(shape_key).second;
                    }
                }
                else
                if (n_sample               <  N_SAMPLES_OF_A_SCENE      &&
                    n_seconds_since_sample >= N_SECONDS_BETWEEN_SAMPLES)
                {
                    is_sampled_now = true;
                }
            }

            if (is_sampled_now)
            {
                this_ptr->m_live_state.scene_run_n_samples++;

                LARGE_INTEGER sample_qpc = {};

                ::QueryPerformanceCounter(&sample_qpc);

                this_ptr->m_live_state.scene_run_last_sample_qpc = sample_qpc.QuadPart;

                char temp_i8vec260[MAX_PATH] = {};

                if (::GetTempPathA(MAX_PATH,
                                   temp_i8vec260) != 0)
                {
                    char key_i8vec19[19] = {};

                    ::snprintf(key_i8vec19,
                               sizeof(key_i8vec19),
                               "0x%016llx",
                               static_cast<unsigned long long>(shape_key) );

                    const std::string filename = std::string(temp_i8vec260) + "apistereo_scene_" + key_i8vec19 + ( (n_sample == 0) ? std::string() : "_" + std::to_string(n_sample) ) + ".bmp";

                    GLFrameExporter::write_debug_image(this_ptr->m_live_state.last_gl_images,
                                                       filename);

                    /* The depth range of the last frame that was measured stays in the state, so it is told only for a frame that was measured. */
                    const std::string depth_text = (is_measured) ? std::string("; measured near ")    + std::to_string(this_ptr->m_live_state.last_depth_range.near_depth)   +
                                                                   ", median "                        + std::to_string(this_ptr->m_live_state.last_depth_range.median_depth) +
                                                                   ", far "                           + std::to_string(this_ptr->m_live_state.last_depth_range.far_depth)    +
                                                                   ", scale "                         + std::to_string(this_ptr->m_live_state.last_projection_scale)
                                                                 : std::string("; the depth of this frame was not measured, so the baked values of the scene are used");

                    this_ptr->m_log.write(std::string("A scene has settled: ") + key_i8vec19 + ", sample " + std::to_string(n_sample) + ", frame " + std::to_string(this_ptr->m_live_state.n_frames) + ", the eyes converge at " + std::to_string(this_ptr->m_live_state.core_ptr->get_effective_convergence_distance() ) + " and are " + std::to_string(this_ptr->m_live_state.core_ptr->get_effective_eye_separation() ) + " apart" + depth_text);
                }
            }
        }

        /* Each API has its own eye renderer, which follows the calls after they are made. */
        const auto api_group = Capture::APIDumpLoader::get_api_group(in_api_func);

        if (api_group == Capture::APIDumpLoader::APIGroup::D3D8)
        {
            this_ptr->m_live_state.d3d8_renderer_ptr->on_post(in_api_func,
                                                              in_n_arguments_out,
                                                              in_arguments_out_ptr);
        }
        else
        if (api_group == Capture::APIDumpLoader::APIGroup::D3D7)
        {
            this_ptr->m_live_state.d3d7_renderer_ptr->on_post(in_api_func,
                                                              in_n_arguments_out,
                                                              in_arguments_out_ptr,
                                                              in_returned_value_ptr);
        }
        else
        {
            /* A followed call that is not Direct3D belongs to OpenGL. */
            this_ptr->m_live_state.gl_renderer_ptr->on_post(in_api_func,
                                                            in_n_arguments_out,
                                                            in_arguments_out_ptr);
        }
    }

    /* After a present, the application makes the next frame when the screen wants it, as reported by the viewer (if it reports it). This runs outside the
     * lock of the converter because the wait can last a whole frame.
     */
    if (is_own_call == false                                                     &&
        in_api_func == APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_PRESENT)
    {
        this_ptr->m_paced_frame_publisher_ptr->wait_for_pace();
    }
    else
    if (is_own_call == false                                                     &&
        in_api_func == APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAWSURFACE7_FLIP)
    {
        this_ptr->m_d3d7_paced_frame_publisher_ptr->wait_for_pace();
    }
    else
    if (is_own_call == false                                                    &&
        in_api_func == APIInterceptor::APIFUNCTION_GDI32_SWAPBUFFERS)
    {
        this_ptr->m_gl_paced_frame_publisher_ptr->wait_for_pace();
    }
    else
    if (is_own_call == false)
    {
        const bool is_frame_boundary = APIInterceptor::is_frame_boundary(in_api_func,
                                                                         in_n_arguments_out,
                                                                         in_arguments_out_ptr);

        if (is_frame_boundary                                                                  &&
            (in_api_func      == APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAWSURFACE7_BLT      ||
             in_api_func      == APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAWSURFACE7_BLTFAST) )
        {
            this_ptr->m_d3d7_paced_frame_publisher_ptr->wait_for_pace();
        }
    }

end:
    return;
}

void Stereo::ConverterDLL::LiveStereoConverter::on_pre(const APIInterceptor::APIFunction&         in_api_func,
                                                       const uint32_t&                            in_n_arguments,
                                                       const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                       bool*                                      out_should_pass_through_ptr)
{
    const bool               is_present        = (in_api_func    == APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_PRESENT &&
                                                  in_n_arguments >  0);
    GLFrameImages            gl_images;
    bool                     has_gl_images     = false;
    std::vector<std::string> log_line_vec;
    void*                    right_surface_ptr = nullptr;

    {
        const std::unique_lock<Utils::Parallel::SrwMutex> lock = lock_state_for_call(in_api_func);

        if (lock.owns_lock() == false)
        {
            goto end;
        }

        /* A GetDC whose end found the lock taken leaves its beginning behind. */
        if (in_api_func == APIInterceptor::APIFUNCTION_USER32_GETDC)
        {
            m_live_state.call_analyzer.discard_unfinished_calls(in_api_func);
        }

        const auto api_group = Capture::APIDumpLoader::get_api_group(in_api_func);
        const bool is_d3d8   = (api_group == Capture::APIDumpLoader::APIGroup::D3D8);

        /* A followed call that is not Direct3D belongs to OpenGL. This includes the GDI32 SwapBuffers, which ends an OpenGL frame. */
        const bool is_gl     = (is_d3d8 == false                                      &&
                                api_group != Capture::APIDumpLoader::APIGroup::D3D7);

        /* The vertex calls that a block records are not analysed. The front end is given how many there were, before the call that ends the block is analysed. */
        if (in_api_func == APIInterceptor::APIFUNCTION_GL_GLEND)
        {
            const uint32_t n_vertices = m_live_state.gl_renderer_ptr->take_unanalyzed_vertex_count();

            if (n_vertices > 0)
            {
                m_live_state.call_analyzer.add_block_vertices(n_vertices);
            }
        }

        const bool is_draw   = m_live_state.call_analyzer.on_pre(in_api_func,
                                                                 in_n_arguments,
                                                                 in_arguments_ptr);

        if (in_api_func == APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_SETTRANSFORM)
        {
            /* The converter keeps the matrix. It puts it in the device before the draws that need it, for the eye that each draw is made for. */
            *out_should_pass_through_ptr = (on_set_transform(in_n_arguments,
                                                             in_arguments_ptr) == false);
        }

        if (is_d3d8)
        {
            m_live_state.scaler_ptr->on_pre(in_api_func,
                                            in_n_arguments,
                                            in_arguments_ptr);
        }

        if (is_gl)
        {
            Analysis::Recipe::DrawClass draw_class = Analysis::Recipe::DrawClass::UNAFFECTED;
            bool                        is_pushed  = false;

            /* Everything in this block counts as draw time if the call is a draw. Reading the clock twice for each of thousands of blocks a frame is a cost
             * of its own, so one draw in N_DRAWS_PER_TIMING is timed and counted that many times (a prime, like N_CALLS_PER_TIMING).
             */
            constexpr uint32_t N_DRAWS_PER_TIMING = 17;

            static thread_local uint32_t n_draws_seen = 0;

            bool is_timed_draw = false;

            if (is_draw)
            {
                is_timed_draw = (n_draws_seen % N_DRAWS_PER_TIMING == 0);

                n_draws_seen++;
            }

            ScopedTickAdder draw_timing(&m_live_state.n_draw_ticks,
                                        is_timed_draw,
                                        N_DRAWS_PER_TIMING);

            /* The draws of an OpenGL call are the ones that the front end derived from it (a display list makes several draws, or none). */
            const bool has_draws = (is_draw) ? on_gl_draws(&draw_class,
                                                           &is_pushed,
                                                           &log_line_vec)
                                             : false;

            if (in_api_func == APIInterceptor::APIFUNCTION_GDI32_SWAPBUFFERS)
            {
                count_frame(&log_line_vec);

                has_gl_images = m_live_state.gl_renderer_ptr->on_frame_ending(&gl_images);

                m_live_state.has_last_gl_images = has_gl_images;
                m_live_state.last_gl_images     = gl_images;

                /* The saved copy must not keep the consumer token: the reader of the frame would wait until the token is released. */
                m_live_state.last_gl_images.consumer_token.reset();
            }

            /* The renderer makes the draws and clears of the application for both eyes. If it returns false, the call of the application is not made. */
            if (m_live_state.gl_renderer_ptr->on_pre(in_api_func,
                                                     in_n_arguments,
                                                     in_arguments_ptr,
                                                     has_draws,
                                                     draw_class,
                                                     is_pushed) == false)
            {
                *out_should_pass_through_ptr = false;
            }

            for (const auto& note : m_live_state.gl_renderer_ptr->take_notes() )
            {
                log_line_vec.push_back(note);
            }
        }
        else
        if (is_draw == false)
        {
            if (is_d3d8)
            {
                m_live_state.d3d8_renderer_ptr->on_pre(in_api_func,
                                                       in_n_arguments,
                                                       in_arguments_ptr);
            }
            else
            {
                /* The windowed mode handles what a window cannot do, so the call of the application is not made. */
                if (m_live_state.d3d7_windowed_mode.on_pre(in_api_func,
                                                           in_n_arguments,
                                                           in_arguments_ptr) == false)
                {
                    *out_should_pass_through_ptr = false;
                }

                /* If the back buffer is made larger, the renderer handles the calls that work in pixels, so the call of the application is not made. */
                if (m_live_state.d3d7_renderer_ptr->on_pre(in_api_func,
                                                           in_n_arguments,
                                                           in_arguments_ptr) == false)
                {
                    *out_should_pass_through_ptr = false;
                }

                if (APIInterceptor::is_frame_boundary(in_api_func,
                                                      in_n_arguments,
                                                      in_arguments_ptr) )
                {
                    on_d3d7_frame_ending(in_api_func,
                                         in_arguments_ptr,
                                        &log_line_vec);
                }
            }
        }
        else
        {
            const auto draw_class = m_live_state.core_ptr->classify_draw(m_live_state.call_analyzer.get_last_draw_signature_key            (),
                                                                         m_live_state.call_analyzer.get_last_draw_cover_key                (),
                                                                         m_live_state.call_analyzer.get_last_draw_is_sampling_copied_color() );

            m_live_state.core_ptr->require_supported(m_live_state.core_ptr->get_is_last_draw_at_fixed_depth() == false,
                                                     "The recipe holds draws at a fixed depth (fixed_depth_draws), which the converter does only for OpenGL");

            /* The renderer makes a Direct3D 7 or 8 draw if it moves the vertices for the eye. */
            if (is_d3d8)
            {
                ScopedTickAdder draw_timing(&m_live_state.n_draw_ticks,
                                            true, /* in_is_enabled */
                                            1);   /* in_weight */

                *out_should_pass_through_ptr = m_live_state.d3d8_renderer_ptr->on_pre_draw(draw_class,
                                                                                           in_api_func,
                                                                                           m_live_state.call_analyzer.get_viewport().width,
                                                                                           in_arguments_ptr);
            }
            else
            {
                ScopedTickAdder draw_timing(&m_live_state.n_draw_ticks,
                                            true, /* in_is_enabled */
                                            1);   /* in_weight */

                const auto get_chunk_func = [this](const uint32_t& in_chunk_id,
                                                   const void**    out_data_ptr_ptr,
                                                   uint32_t*       out_n_bytes_ptr)
                {
                    return m_live_state.call_analyzer.get_last_call_chunk(in_chunk_id,
                                                                          out_data_ptr_ptr,
                                                                          out_n_bytes_ptr);
                };

                *out_should_pass_through_ptr = m_live_state.d3d7_renderer_ptr->on_pre_draw(in_api_func,
                                                                                           in_n_arguments,
                                                                                           in_arguments_ptr,
                                                                                           get_chunk_func,
                                                                                           m_live_state.call_analyzer.get_viewport().width);
            }

            count_draw(draw_class);
        }

        if (is_present)
        {
            on_present_starting(in_arguments_ptr,
                               &right_surface_ptr,
                               &log_line_vec);
        }
    }

    for (const auto& log_line : log_line_vec)
    {
        m_log.write(log_line);
    }

    if (has_gl_images)
    {
        pass_gl_frame(gl_images);
    }

    if (is_present)
    {
        m_paced_frame_publisher_ptr->on_present(const_cast<void*>(in_arguments_ptr[0].get_ptr() ),
                                                nullptr, /* in_left_surface_ptr */
                                                right_surface_ptr);
    }

end:
    return;
}

void Stereo::ConverterDLL::LiveStereoConverter::on_pre_callback(APIInterceptor::APIFunction                in_api_func,
                                                                uint32_t                                   in_n_arguments,
                                                                const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                                void*                                      in_user_arg_ptr,
                                                                bool*                                      out_should_pass_through_ptr)
{
    /* The log reports how much time the callbacks take. Reading the clock costs about as much as a call that is only noted, so only one call in N_CALLS_PER_TIMING
     * of a thread is timed, and the time is counted that many times. The number is prime so that it does not line up with a short cycle of calls that the application
     * repeats (otherwise the timed call would always be the same one).
     */
    constexpr uint32_t N_CALLS_PER_TIMING = 61;

    static thread_local uint32_t n_calls_seen = 0;

    if (OwnCallScope::is_active() == false)
    {
        LARGE_INTEGER end_qpc   = {};
        LARGE_INTEGER start_qpc = {};
        const bool    is_timed  = (n_calls_seen % N_CALLS_PER_TIMING == 0);

        n_calls_seen++;

        if (is_timed)
        {
            ::QueryPerformanceCounter(&start_qpc);
        }

        if (Capture::APIDumpLoader::get_api_group(in_api_func) == Capture::APIDumpLoader::APIGroup::D3D9)
        {
            static_cast<LiveStereoConverter*>(in_user_arg_ptr)->on_d3d9_pre(in_api_func,
                                                                            in_n_arguments,
                                                                            in_arguments_ptr,
                                                                            out_should_pass_through_ptr);
        }
        else
        {
            static_cast<LiveStereoConverter*>(in_user_arg_ptr)->on_pre(in_api_func,
                                                                       in_n_arguments,
                                                                       in_arguments_ptr,
                                                                       out_should_pass_through_ptr);
        }

        if (is_timed)
        {
            ::QueryPerformanceCounter(&end_qpc);

            static_cast<LiveStereoConverter*>(in_user_arg_ptr)->m_live_state.n_callback_ticks += (end_qpc.QuadPart - start_qpc.QuadPart) * N_CALLS_PER_TIMING;
        }
    }
    else
    {
        release_chunks(in_n_arguments,
                       in_arguments_ptr);
    }
}

void Stereo::ConverterDLL::LiveStereoConverter::on_present_starting(const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                                    void**                                     out_right_surface_ptr_ptr,
                                                                    std::vector<std::string>*                  out_log_line_vec_ptr)
{
    *out_right_surface_ptr_ptr = m_live_state.d3d8_renderer_ptr->get_back_buffer_twin_ptr(const_cast<void*>(in_arguments_ptr[0].get_ptr() ));

    /* The application renders to a window that cannot be seen. It may change the style of the window, so the converter makes it invisible again. */
    m_windowed_mode.keep_windows_invisible();

    count_frame(out_log_line_vec_ptr);
}

bool Stereo::ConverterDLL::LiveStereoConverter::on_set_transform(const uint32_t&                            in_n_arguments,
                                                                 const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    constexpr uint32_t MATRIX_ARGUMENT_INDEX = 2;
    constexpr uint32_t STATE_ARGUMENT_INDEX  = 1;

    const void*           matrix_data_ptr = nullptr;
    std::array<float, 16> matrix;
    uint32_t              n_matrix_bytes  = 0;
    bool                  result          = false;

    if (in_n_arguments                               >  MATRIX_ARGUMENT_INDEX                 &&
        in_arguments_ptr[MATRIX_ARGUMENT_INDEX].type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
    {
        const bool has_chunk = APIInterceptor::get_data_chunk(in_arguments_ptr[MATRIX_ARGUMENT_INDEX].get_data_chunk_id(),
                                                             &matrix_data_ptr,
                                                             &n_matrix_bytes);

        if (has_chunk)
        {
            if (n_matrix_bytes == sizeof(matrix) )
            {
                ::memcpy(matrix.data(),
                         matrix_data_ptr,
                         sizeof(matrix) );

                if (in_arguments_ptr[STATE_ARGUMENT_INDEX].get_u32() == Interception::Hooks::D3D8::D3DTS_VIEW)
                {
                    m_live_state.core_ptr->on_view_matrix_set(matrix);
                }

                result = m_live_state.core_ptr->on_matrix_call(APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_SETTRANSFORM,
                                                               std::vector<APIInterceptor::APIFunctionArgument>(in_arguments_ptr,
                                                                                                                in_arguments_ptr + in_n_arguments),
                                                               matrix);

                if (result)
                {
                    m_live_state.n_kept_matrices++;
                }
            }
        }
    }

    return result;
}

void Stereo::ConverterDLL::LiveStereoConverter::on_unconverted_d3d9_device_callback(APIInterceptor::APIFunction                in_api_func,
                                                                                    uint32_t                                   in_n_arguments,
                                                                                    const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                                                    void*                                      in_user_arg_ptr,
                                                                                    bool*                                      out_should_pass_through_ptr)
{
    (void) in_api_func;
    (void) out_should_pass_through_ptr;

    auto* const this_ptr = static_cast<LiveStereoConverter*>(in_user_arg_ptr);

    if (this_ptr->m_is_unconverted_d3d9_device_told.exchange(true) == false)
    {
        this_ptr->m_log.write_failure("The application makes a Direct3D 9 device, and what it draws with it stays flat: the recipe has no shader_edits section");
    }

    release_chunks(in_n_arguments,
                   in_arguments_ptr);
}

void Stereo::ConverterDLL::LiveStereoConverter::on_unused_post_callback(APIInterceptor::APIFunction                in_api_func,
                                                                        void*                                      in_user_arg_ptr,
                                                                        uint32_t                                   in_n_arguments_out,
                                                                        const APIInterceptor::APIFunctionArgument* in_arguments_out_ptr,
                                                                        const APIInterceptor::APIFunctionArgument* in_returned_value_ptr)
{
    (void) in_api_func;
    (void) in_user_arg_ptr;
    (void) in_returned_value_ptr;

    release_chunks(in_n_arguments_out,
                   in_arguments_out_ptr);
}

void Stereo::ConverterDLL::LiveStereoConverter::on_unused_pre_callback(APIInterceptor::APIFunction                in_api_func,
                                                                       uint32_t                                   in_n_arguments,
                                                                       const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                                       void*                                      in_user_arg_ptr,
                                                                       bool*                                      out_should_pass_through_ptr)
{
    (void) in_api_func;
    (void) in_user_arg_ptr;
    (void) out_should_pass_through_ptr;

    release_chunks(in_n_arguments,
                   in_arguments_ptr);
}

void Stereo::ConverterDLL::LiveStereoConverter::pass_d3d7_frame(void* in_primary_surface_ptr,
                                                                void* in_back_buffer_ptr)
{
    constexpr uint32_t BACK_BUFFER_CAPS = 0x00000004; /* DDSCAPS_BACKBUFFER */

    const OwnCallScope                              own_call_scope;
    Interception::Hooks::D3D7::IDirectDrawSurface7* back_buffer_ptr = static_cast<Interception::Hooks::D3D7::IDirectDrawSurface7*>( (in_back_buffer_ptr != nullptr) ? in_back_buffer_ptr
                                                                                                                                                                    : m_live_state.d3d7_windowed_mode.get_back_buffer_ptr() );
    bool                                            is_to_release   = false;

    /* If the application renders to the back buffer of its window, use that one. Otherwise the chain that the application flips has a back buffer. */
    if (back_buffer_ptr == nullptr)
    {
        Interception::Hooks::D3D7::DDSCAPS2 caps   = {};
        void** const                        vtable = APIInterceptor::get_vtable_ptr(in_primary_surface_ptr);

        caps.dwCaps = BACK_BUFFER_CAPS;

        is_to_release = SUCCEEDED(APIInterceptor::get_method_ptr<Interception::Hooks::D3D7::PFN_IDIRECTDRAWSURFACE7_GETATTACHEDSURFACE>(vtable,
                                                                                                                                       Interception::Hooks::D3D7::VTABLE_INDEX_IDIRECTDRAWSURFACE7_GETATTACHEDSURFACE)(static_cast<Interception::Hooks::D3D7::IDirectDrawSurface7*>(in_primary_surface_ptr),
                                                                                                                                                                                                                      &caps,
                                                                                                                                                                                                                      &back_buffer_ptr) );

        if (is_to_release == false)
        {
            back_buffer_ptr = nullptr;
        }
    }

    if (back_buffer_ptr != nullptr)
    {
        void* const back_buffer_twin_ptr = m_live_state.d3d7_renderer_ptr->get_twin_ptr(back_buffer_ptr);

        std::string dump_path;

        if (find_dump_path(&dump_path) )
        {
            const bool is_written = D3D7HostMemoryExporter::write_debug_image(back_buffer_ptr,
                                                                              back_buffer_twin_ptr,
                                                                              dump_path);

            m_log.write((is_written) ? "A frame is written to a file"
                                     : "A frame cannot be written to a file");
        }

        m_d3d7_paced_frame_publisher_ptr->on_present(nullptr, /* in_device_ptr */
                                                     back_buffer_ptr,
                                                     back_buffer_twin_ptr);

        if (is_to_release)
        {
            void** const back_buffer_vtable = APIInterceptor::get_vtable_ptr(back_buffer_ptr);

            APIInterceptor::get_method_ptr<Interception::Hooks::D3D7::PFN_IDIRECTDRAWSURFACE7_RELEASE>(back_buffer_vtable,
                                                                                                       Interception::Hooks::D3D7::VTABLE_INDEX_IDIRECTDRAWSURFACE7_RELEASE)(back_buffer_ptr);
        }
    }
}

void Stereo::ConverterDLL::LiveStereoConverter::pass_gl_frame(const GLFrameImages& in_images)
{
    std::string dump_path;

    if (find_dump_path(&dump_path) )
    {
        const bool is_written = GLFrameExporter::write_debug_image(in_images,
                                                                   dump_path);

        m_log.write((is_written) ? "A frame is written to a file"
                                 : "A frame cannot be written to a file");
    }

    m_gl_paced_frame_publisher_ptr->on_present(nullptr,
                                               const_cast<GLFrameImages*>(&in_images),
                                               const_cast<GLFrameImages*>(&in_images) );
}

void Stereo::ConverterDLL::LiveStereoConverter::read_channel_settings(std::vector<std::string>* out_log_line_vec_ptr)
{
    float convergence_distance = 0.0f;
    float depth_strength       = 0.0f;
    float eye_separation       = 0.0f;

    const bool has_eye_separation = m_channel_ptr->get_eye_separation(&eye_separation);

    if (has_eye_separation)
    {
        if (eye_separation != m_live_state.core_ptr->get_eye_separation() )
        {
            m_live_state.core_ptr->set_eye_separation(eye_separation);

            out_log_line_vec_ptr->push_back("The eye separation is now "   +
                                            std::to_string(eye_separation) );
        }
    }

    const bool has_depth_strength = m_channel_ptr->get_depth_strength(&depth_strength);

    if (has_depth_strength)
    {
        if (depth_strength != m_live_state.core_ptr->get_depth_strength() )
        {
            m_live_state.core_ptr->set_depth_strength(depth_strength);

            out_log_line_vec_ptr->push_back("The strength of the 3D is now " +
                                            std::to_string(depth_strength) );
        }
    }

    float ipd_scale = 1.0f;

    const bool has_ipd_scale = m_channel_ptr->get_ipd_scale(&ipd_scale);

    if (has_ipd_scale)
    {
        if (ipd_scale != m_live_state.core_ptr->get_ipd_scale() )
        {
            m_live_state.core_ptr->set_ipd_scale(ipd_scale);

            out_log_line_vec_ptr->push_back("The scale of the eyes of the person is now " +
                                            std::to_string(ipd_scale) );
        }
    }

    const bool is_overlay_pushed = m_channel_ptr->get_is_overlay_pushed();

    /* Until the person has said, the default of the recipe stands. */
    if (m_live_state.is_overlay_push_forced == false &&
        m_channel_ptr->get_has_overlay_push_setting() )
    {
        const bool was_overlay_pushed = m_live_state.core_ptr->get_is_overlay_pushed();

        if (is_overlay_pushed != was_overlay_pushed)
        {
            m_live_state.core_ptr->set_is_overlay_pushed(is_overlay_pushed);

            out_log_line_vec_ptr->push_back((is_overlay_pushed) ? "What the recipe leaves alone is now pushed toward the viewer"
                                                                : "What the recipe leaves alone is no longer pushed toward the viewer");
        }
    }

    const bool has_convergence_distance = m_channel_ptr->get_convergence_distance(&convergence_distance);

    if (has_convergence_distance)
    {
        if (convergence_distance != m_live_state.core_ptr->get_convergence_distance() )
        {
            m_live_state.core_ptr->set_convergence_distance(convergence_distance);

            out_log_line_vec_ptr->push_back("The convergence distance is now " +
                                            std::to_string(convergence_distance) );
        }
    }
}

void Stereo::ConverterDLL::LiveStereoConverter::release_chunks(const uint32_t&                            in_n_arguments,
                                                               const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    for (uint32_t n_argument = 0;
                  n_argument < in_n_arguments;
                ++n_argument)
    {
        if (in_arguments_ptr[n_argument].type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
        {
            APIInterceptor::release_data_chunk(in_arguments_ptr[n_argument].get_data_chunk_id() );
        }
    }
}

void Stereo::ConverterDLL::LiveStereoConverter::write_failure_and_exit(const std::string& in_message)
{
    m_log.write_failure("The application cannot be converted: " + in_message);

    ::TerminateProcess(::GetCurrentProcess(),
                       Stereo::Session::SessionEnvironment::get_converter_failed_exit_code() );
}
