/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/draw_measurer.h"
#include "analysis/api_dump_analysis/frontends/analysis_session.h"
#include "analysis/api_dump_analysis/frontends/OpenGL/gl_matrix_math.h"
#include "analysis/recipe/shader_recipe_checker.h"
#include "capture/api_dump_loader/api_info.h"
#include "capture/api_dump_names/function_names.h"
#include "common/macros.h"
#include "stereo/core/depth_range_measurer.h"
#include "stereo/core/eye_shift_planner.h"
#include "stereo/core/push_shift_planner.h"
#include "stereo/core/screen_parallax_planner.h"
#include "D3D7/d3d7_draw_rewriter.h"
#include "frame_runner.h"
#include "i_depth_reader.h"
#include "i_eye_executor.h"
#include "interception/hooks/D3D9/types.h"
#include "stereo_frame_executor.h"
#include "stereo_gl_call_executor.h"
#include "common/argument_reader.h"
#include "stereo/core/call_draw_class_combiner.h"
#include "stereo/core/origin_depth_rules.h"
#include "stereo/OpenGL/gl_recorded_call_player.h"
#include <algorithm>

Stereo::Replay::EngineDLL::StereoFrameExecutor::StereoFrameExecutor()
    :m_block_projection_f32mat   (),
     m_both_eyes_executor_ptr    (nullptr),
     m_boundary_timestamp_qpc    (0),
     m_depth_strength            (0.0f),
     m_eye_separation            (0.0f),
     m_eye_shift_executor_ptr    (nullptr),
     m_frame_depth_strength      (0.0f),
     m_frame_eye_separation      (0.0f),
     m_frame_mode                (FrameExecution::DIRECT),
     m_gl_executor_ptr           (nullptr),
     m_has_block_projection      (false),
     m_host_ptr                  (nullptr),
     m_hurry_ptr                 (nullptr),
     m_image_sink_ptr            (nullptr),
     m_slice_skipper_ptr         (nullptr),
     m_truncate_after_call       (UINT64_MAX),
     m_variant_ptr               (nullptr),
     m_was_carried_frame_mono    (false)
{
    /* Stub */
}

Stereo::Replay::EngineDLL::StereoFrameExecutor::~StereoFrameExecutor()
{
    /* Stub */
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::analyze_call(const Capture::APIDumpLoader::DumpedAPICall& in_call)
{
    /* The analysis follows every call, whether or not the frame is rewritten, since what it tracks depends on all of them. */
    if (m_session_ptr != nullptr)
    {
        m_session_ptr->process_call(in_call,
                                    m_host_ptr->get_segment() );

    }

    const bool is_boundary = Capture::APIDumpLoader::is_frame_boundary(in_call);

    if (is_boundary)
    {
        m_boundary_timestamp_qpc = in_call.timestamp_qpc;
    }
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::begin_both_eyes_frame()
{
    std::string error;
    const bool  is_measured = (m_frame_depth_strength > 0.0f);
    bool        result      = true;

    /* All frames are of one scene (see on_frame_ended() ), and so are all draws. */
    constexpr uint64_t NO_KEY = 0;

    if (is_measured)
    {
        result = Analysis::Recipe::ShaderRecipeChecker::check_scenes(m_recipe_applier_ptr->get_comfort(),
                                                                    &error);

        m_scene_depth_ptr->on_draw(NO_KEY);
    }

    if (result)
    {
        const DrawDepth depth = get_draw_depth(NO_KEY);

        /* A flat picture would pass for the right one. */
        if (is_measured                == false &&
            depth.anchor_separation    >  0.0f &&
            depth.anchor_distance      == 0.0f)
        {
            error  = "The recipe has each draw made for both eyes at once (shader_edits.pixel_shaders), and has no distance at which the eyes converge. Use a depth strength, with which the "
                     "distance is measured, in place of an eye separation.";
            result = false;
        }
        else
        {
            m_both_eyes_executor_ptr->begin_frame(depth.anchor_separation,
                                                  depth.anchor_distance);
        }
    }

    if (result == false)
    {
        m_host_ptr->fail(error);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::begin_draw(const Capture::APIDumpLoader::DumpedAPICall&     in_call,
                                                                const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                const size_t&                                    in_n_last_draw,
                                                                const Analysis::Recipe::Eye&                     in_eye)
{
    constexpr size_t MATRIX_X_SCALE       = 0;
    constexpr size_t MATRIX_Z_TRANSLATION = 14;

    /* The last draw of the call speaks for it, as in live playback. */
    const auto&           draw              = in_frame.draw_instance_vec.at(in_n_last_draw);
    const auto            api_group         = Capture::APIDumpLoader::get_api_group(in_call.func);
    const size_t          n_first_draw      = find_call_begin(in_frame,
                                                              in_n_last_draw);
    auto                  decision          = m_call_decision_vec.at(n_first_draw);
    bool                  is_attached       = false;
    bool                  is_part           = false;
    std::array<float, 16> modelview_f32mat  = {};
    std::array<float, 16> projection_f32mat = {};
    bool                  result            = true;

    m_attached_draw_call_set.erase(draw.call_index);

    m_scene_depth_ptr->on_draw(draw.signature_key);

    const DrawDepth depth = get_draw_depth(in_frame.shape_key);

    /* Where the origin of a draw is says whether it is attached to the camera, and where a protruding part is to be seen (OpenGL). */
    if (api_group == Capture::APIDumpLoader::APIGroup::GL)
    {
        const bool is_part_cover = (decision.is_pushed                                    &&
                                    m_recipe_applier_ptr->is_part_cover(draw.cover_key));
        const bool is_of_scene   = (decision.draw_class == Analysis::Recipe::DrawClass::AFFECTED);

        if (is_part_cover ||
            is_of_scene)
        {
            const bool is_modelview_read = read_modelview(in_call.thread_id,
                                                          &modelview_f32mat);

            if (is_modelview_read)
            {
                is_part     = is_part_cover;
                is_attached = (is_of_scene &&
                               Stereo::Core::OriginDepthRules::is_attached_to_camera(modelview_f32mat.at(MATRIX_Z_TRANSLATION),
                                                                                     m_recipe_applier_ptr->get_comfort().camera_attached_depth,
                                                                                     depth.convergence_distance,
                                                                                     m_recipe_applier_ptr->is_eye_space_cover(draw.cover_key) ) );
            }
        }
    }

    if (is_attached)
    {
        m_attached_draw_call_set.insert(draw.call_index);

        decision.draw_class = Analysis::Recipe::DrawClass::UNAFFECTED;
    }

    if (decision.is_at_fixed_depth                      &&
        api_group != Capture::APIDumpLoader::APIGroup::GL)
    {
        m_host_ptr->fail("The recipe holds draws at a fixed depth (fixed_depth_draws), which the replay does only for OpenGL");

        result = false;
    }

    if (decision.is_pushed                                              &&
        decision.draw_class != Analysis::Recipe::DrawClass::SKIPPED     &&
        api_group           == Capture::APIDumpLoader::APIGroup::D3D9)
    {
        m_host_ptr->fail("The recipe pushes draws toward the viewer, which the replay does not do for Direct3D 9");

        result = false;
    }

    /* Direct3D 7 and 8 push a draw by its matrices or its vertices, when it is made (see execute_rewritten_call() ). */
    if (result                                                          &&
        decision.is_pushed                                              &&
        decision.draw_class != Analysis::Recipe::DrawClass::SKIPPED     &&
        api_group           == Capture::APIDumpLoader::APIGroup::GL)
    {
        const Analysis::APIDumpAnalysis::Viewport base_viewport = find_base_viewport(*get_pass_viewport_ptr(in_frame,
                                                                                                            draw) );
        float                                     shift_pixels  = get_push_shift_pixels(in_frame,
                                                                                        draw,
                                                                                        decision,
                                                                                        in_eye,
                                                                                        base_viewport.width);

        const bool has_projection = (is_part) ? read_projection(&projection_f32mat)
                                              : false;

        if (has_projection)
        {
            const float eye_parallax = Stereo::Core::OriginDepthRules::get_eye_parallax(modelview_f32mat.at (MATRIX_Z_TRANSLATION),
                                                                                        projection_f32mat.at(MATRIX_X_SCALE),
                                                                                        Analysis::APIDumpAnalysis::DrawMeasurer::is_perspective_projection(projection_f32mat),
                                                                                        depth.eye_separation,
                                                                                        depth.convergence_distance);

            shift_pixels = Stereo::Core::OriginDepthRules::plan_part_shift(*m_recipe_applier_ptr,
                                                                           in_frame.shape_key,
                                                                           in_eye,
                                                                           base_viewport.width,
                                                                           shift_pixels,
                                                                           eye_parallax);
        }

        if (shift_pixels != 0.0f)
        {
            /* A part is small and inside the picture: it is widened only if the recipe holds it at a fixed depth. */
            const bool is_widened = (decision.is_at_fixed_depth                                           ||
                                     (is_part == false && m_recipe_applier_ptr->is_side_reaching(draw.cover_key) ) );

            m_saved_viewport_by_draw_call_map[draw.call_index] = base_viewport;

            result = execute_viewport_call(in_call,
                                           base_viewport,
                                           shift_pixels,
                                           is_widened);
        }
    }

    /* A draw that is not to be moved by the eyes may share its camera with draws that are: the shift is taken off for it. */
    if (result &&
        (is_attached                 ||
         is_part                     ||
         decision.is_at_fixed_depth) )
    {
        result = remove_eye_shift(draw,
                                  in_eye);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::begin_frame_execution(const bool&     in_uses_history,
                                                                           const uint32_t& in_n_execution)
{
    constexpr uint32_t N_LEFT_EXECUTION  = 0;
    constexpr uint32_t N_RIGHT_EXECUTION = 1;

    bool result = true;

    /* The device is set back between the executions. */
    m_modelview_keeper.forget();

    /* Tell the executors which eye this execution is for, so that objects with a copy per eye resolve to the right copy. */
    {
        const Analysis::Recipe::Eye eye = (m_frame_mode == FrameExecution::TWICE) ? ((in_n_execution == N_LEFT_EXECUTION) ? Analysis::Recipe::Eye::LEFT
                                                                                                                         : Analysis::Recipe::Eye::RIGHT)
                                                                                  : m_frame_execution.eye;

        set_executors_eye(eye);
    }

    /* In the VARIANTS mode, each execution of the last frame leaves out what its variant says. */
    if (m_frame_mode == FrameExecution::VARIANTS &&
        m_session_ptr != nullptr                 &&
        in_n_execution < m_frame_execution.variant_vec.size() )
    {
        std::string error;

        if (prepare_variant(m_session_ptr->get_completed_frame(),
                           &m_frame_execution.variant_vec.at(in_n_execution),
                           &error) == false)
        {
            m_host_ptr->fail(error);

            result = false;
        }
    }

    if (in_uses_history == false)
    {
        /* The frame does not carry the back buffer over, so the history is stale. Discard it. */
        if (in_n_execution == N_LEFT_EXECUTION)
        {
            for (auto& snapshot : m_eye_history.snapshot_array)
            {
                snapshot.has_pixels = false;
            }
        }
    }
    else
    if (in_n_execution == N_LEFT_EXECUTION)
    {
        const auto& left_snapshot  = m_eye_history.snapshot_array.at(N_LEFT_EXECUTION);
        const auto& right_snapshot = m_eye_history.snapshot_array.at(N_RIGHT_EXECUTION);

        /* Keep the back buffer as it is before the first execution. The right eye starts from it until it has a history. The very first frame of a replay may
         * make the window itself: there is no back buffer to read before it, so the history starts with what a new back buffer has (an empty base picture, which
         * the executors put into the back buffer as that content). After any picture has been taken, a read that fails is a failure.
         */
        if (left_snapshot.has_pixels  == false ||
            right_snapshot.has_pixels == false)
        {
            const bool has_history_started = (left_snapshot.has_pixels                ||
                                              right_snapshot.has_pixels               ||
                                              m_eye_history.base_u8_vec.empty() == false);
            const bool is_read             = read_back_buffer(&m_eye_history.base_u8_vec,
                                                              nullptr);

            if (is_read == false)
            {
                m_eye_history.base_u8_vec.clear();
            }

            result = (is_read                ||
                      has_history_started == false);
        }

        if (result                  &&
            left_snapshot.has_pixels)
        {
            result = write_back_buffer(left_snapshot.pixel_u8_vec);
        }
    }
    else
    {
        const auto& right_snapshot = m_eye_history.snapshot_array.at(N_RIGHT_EXECUTION);

        result = write_back_buffer((right_snapshot.has_pixels) ? right_snapshot.pixel_u8_vec
                                                               : m_eye_history.base_u8_vec);
    }

    if (result == false)
    {
        m_host_ptr->fail("The back buffer cannot be kept apart for each eye.");
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::can_copy_textures_per_eye(const Capture::APIDumpLoader::APIGroup& in_group)
{
    bool result = false;

    switch (in_group)
    {
        /* The group is that of the call that presents the image, which GDI32 or WGL has for an OpenGL application. */
        case Capture::APIDumpLoader::APIGroup::D3D7:
        case Capture::APIDumpLoader::APIGroup::GDI32:
        case Capture::APIDumpLoader::APIGroup::GL:
        case Capture::APIDumpLoader::APIGroup::WGL:
        {
            result = true;

            break;
        }

        case Capture::APIDumpLoader::APIGroup::D3D8:
        case Capture::APIDumpLoader::APIGroup::D3D9:
        {
            break;
        }

        default:
        {
            AI_FAIL_UNSUPPORTED(in_group);

            break;
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::capture_execution(const uint32_t& in_n_frame,
                                                                       const uint32_t& in_n_execution,
                                                                       const bool&     in_uses_history)
{
    FrameImage            image;
    bool                  is_hurried  = false;
    bool                  is_ok       = true;
    std::vector<uint8_t>* pixel_ptr   = (in_uses_history) ? &m_eye_history.snapshot_array.at(in_n_execution).pixel_u8_vec
                                                          : nullptr;
    bool                  wants_image = false;

    if (m_hurry_ptr != nullptr)
    {
        is_hurried = m_hurry_ptr->is_hurrying(in_n_frame);
    }

    if (m_image_sink_ptr != nullptr                       &&
        is_hurried       == false                         &&
        in_n_frame       >= m_frame_execution.first_frame &&
        in_n_frame       <= m_frame_execution.last_frame)
    {
        wants_image = m_image_sink_ptr->wants_frame_image(in_n_frame,
                                                          in_n_execution);
    }

    /* Reading the back buffer waits for the device. Read it once for the image and the history together, and only if one of them
     * is needed.
     */
    if (wants_image     ||
        in_uses_history)
    {
        const bool is_read = read_back_buffer(pixel_ptr,
                                              (wants_image) ? &image
                                                            : nullptr);

        if (in_uses_history)
        {
            m_eye_history.snapshot_array.at(in_n_execution).has_pixels = is_read;

            if (is_read == false)
            {
                m_host_ptr->fail("The back buffer cannot be kept apart for each eye.");

                is_ok = false;
            }
        }

        if (is_read     &&
            wants_image)
        {
            m_image_sink_ptr->on_frame_image(in_n_frame,
                                             in_n_execution,
                                             image);
        }
    }

    return is_ok;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_both_eyes_call(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                            const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source)
{
    Stereo::Core::PixelRect                   picture;
    Analysis::APIDumpAnalysis::DrawProjection projection;
    bool                                      result = true;

    /* What the pass drew stays in the depth buffer until then. */
    if (is_depth_replaced(in_call) )
    {
        result = measure_pass_depth();
    }

    if (result)
    {
        result = m_host_ptr->execute_call(in_call,
                                          in_chunk_source);
    }

    if (result)
    {
        const bool is_of_scene = m_both_eyes_executor_ptr->take_scene_draw(&projection,
                                                                           &picture);

        if (is_of_scene                                  &&
            m_frame_depth_strength              >  0.0f  &&
            m_scene_depth_ptr->needs_projection() )
        {
            const auto projection_f32mat = Core::DepthRangeMeasurer::make_opengl_projection(projection.x_scale,
                                                                                            projection.z_scale,
                                                                                            projection.z_shift);

            m_pass_picture = picture;

            m_scene_depth_ptr->on_affected_draw(projection_f32mat);
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_both_eyes_frame(const uint32_t& in_n_frame,
                                                                             bool*           out_has_workload_ended_ptr)
{
    bool result = false;

    select_frame_mode(in_n_frame);

    if (m_frame_mode == FrameExecution::VARIANTS)
    {
        m_host_ptr->fail("The recipe has each draw made for both eyes at once (shader_edits.pixel_shaders), so that a frame cannot be played once for each of several variants.");
    }
    else
    {
        result = begin_both_eyes_frame();
    }

    if (result)
    {
        result = begin_frame_execution(false, /* in_uses_history */
                                       0);    /* in_n_execution  */
    }

    if (result)
    {
        const auto capture_func = [this, in_n_frame]()
        {
            const uint32_t n_images = (m_frame_mode == FrameExecution::TWICE) ? 2
                                                                              : 1;
            bool           is_ok    = measure_pass_depth();

            for (uint32_t n_image = 0;
                          n_image < n_images && is_ok;
                        ++n_image)
            {
                if (m_frame_mode == FrameExecution::TWICE)
                {
                    m_both_eyes_executor_ptr->set_shown_eye( (n_image == 0) ? Analysis::Recipe::Eye::LEFT
                                                                            : Analysis::Recipe::Eye::RIGHT);
                }

                is_ok = capture_execution(in_n_frame,
                                          n_image,
                                          false); /* in_uses_history */
            }

            return is_ok;
        };

        const auto execute_call_func = [this](const Capture::APIDumpLoader::DumpedAPICall& in_call)
        {
            return execute_both_eyes_call(in_call,
                                          m_host_ptr->get_chunk_source() );
        };

        result = execute_calls_as_read(execute_call_func,
                                       capture_func,
                                       out_has_workload_ended_ptr);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_buffered_frame(const uint32_t& in_n_frame,
                                                                            bool*           out_has_workload_ended_ptr)
{
    bool has_boundary = false;
    bool is_mono      = false; /* a texture that is carried over makes it so */
    bool is_rewritten = false;
    bool keeps_order  = false;
    bool result       = true;
    bool skips        = false;
    bool uses_history = false;

    select_frame_mode(in_n_frame);

    has_boundary                = read_frame();
    *out_has_workload_ended_ptr = (has_boundary == false);

    /* Classify the frame by the shape the analysis found. */
    if (has_boundary                     &&
        m_recipe_applier_ptr != nullptr  &&
        m_session_ptr        != nullptr)
    {
        const auto& frame = m_session_ptr->get_completed_frame();

        if (m_recipe_applier_ptr->is_frame_known(frame.shape_key) )
        {
            /* One eye alone is played as it is in the pair, so it asks too if the recipe can make the frame the same for both. */
            const bool has_many_images = (m_frame_mode == FrameExecution::TWICE   ||
                                          m_frame_mode == FrameExecution::VARIANTS);
            const auto policy          = m_recipe_applier_ptr->get_carried_texture_policy();

            is_rewritten = true;

            if (has_many_images                                                 ||
                policy          == Analysis::Recipe::CarriedTexturePolicy::MONO)
            {
                std::string error;
                const auto  group         = Capture::APIDumpLoader::get_api_group(m_frame_buffer.get_call_vec().back().func);
                bool        needs_history = false;

                result = get_eye_history_need(frame,
                                              group,
                                             &is_mono,
                                             &needs_history,
                                             &error);

                uses_history = (has_many_images &&
                                needs_history);

                if (result == false)
                {
                    m_host_ptr->fail(error);
                }
                else
                if (uses_history                           &&
                    m_frame_mode == FrameExecution::VARIANTS)
                {
                    /* Each variant would have to start from the back buffer that the previous frame left, but only one back buffer per eye is
                     * kept.
                     */
                    m_host_ptr->fail("Frame " + std::to_string(in_n_frame) + " carries the back buffer over from the frame before, so that it cannot be played once for each of several variants.");

                    result = false;
                }
            }
        }
        else
        {
            switch (m_recipe_applier_ptr->get_unknown_frame_policy() )
            {
                case Analysis::Recipe::UnknownFramePolicy::FAIL:
                {
                    char message_i8vec128[128];

                    ::snprintf(message_i8vec128,
                               sizeof(message_i8vec128),
                               "Frame %u is of a shape that the recipe does not know (0x%016llx).",
                               in_n_frame,
                               static_cast<unsigned long long>(frame.shape_key) );

                    m_host_ptr->fail(message_i8vec128);

                    result = false;

                    break;
                }

                case Analysis::Recipe::UnknownFramePolicy::SKIP:
                {
                    skips = true;

                    break;
                }

                case Analysis::Recipe::UnknownFramePolicy::MONO:
                {
                    break;
                }

                default:
                {
                    AI_FAIL_UNSUPPORTED(m_recipe_applier_ptr->get_unknown_frame_policy() );

                    break;
                }
            }
        }
    }

    /* Tell of the first frame of a run. */
    if (is_mono                           &&
        m_was_carried_frame_mono == false)
    {
        ::fprintf(stderr,
                  "Frame %u uses what an earlier frame left in a texture. This frame, and those after it that do, are played the same for both eyes, as the recipe says.\n",
                  in_n_frame);
    }

    m_was_carried_frame_mono = is_mono;

    /* A frame whose calls work only once is played as it is, for both eyes. */
    if (has_boundary &&
        result)
    {
        const auto& call_vec = m_frame_buffer.get_call_vec();
        const auto  group    = Capture::APIDumpLoader::get_api_group(call_vec.back().func);

        keeps_order = m_host_ptr->get_call_executor_ptr(group)->needs_recorded_order(call_vec);
    }

    /* So is a frame that starts from what the frame before left: a second execution would start from what the first one left. */
    keeps_order |= is_mono;

    if (keeps_order)
    {
        is_rewritten = false;

        if (m_frame_mode == FrameExecution::VARIANTS)
        {
            m_host_ptr->fail("Frame " + std::to_string(in_n_frame) + " resets the device, creates an object in place of another or uses what an earlier frame left in a texture, so that it cannot be played once for each of several variants.");

            result = false;
        }
    }

    m_skipped_call_range_vec.clear();

    m_truncate_after_call = UINT64_MAX;

    m_draw_start_list.clear();

    m_view_anchor_call_index_set.clear();

    if (is_rewritten)
    {
        m_unflattened_draw_call_set.clear();

        decide_calls            (m_session_ptr->get_completed_frame() );
        find_skipped_call_ranges(m_session_ptr->get_completed_frame() );
        find_draw_starts        (m_session_ptr->get_completed_frame() );
        plan_eye_shifts         (m_session_ptr->get_completed_frame() );

        if (m_frame_execution.truncates_after_draw &&
            in_n_frame == m_frame_execution.last_frame)
        {
            find_truncation_call(m_session_ptr->get_completed_frame(),
                                 m_frame_execution.truncate_pass_key,
                                 m_frame_execution.truncate_draw_key);
        }

        /* If a recipe with a view anchor shift cannot produce an eye for this frame, fail instead of playing the frame. The result
         * would silently be mono.
         */
        if (m_recipe_applier_ptr->has_view_anchor_shift() )
        {
            std::string error;

            if (find_view_anchor_calls(m_session_ptr->get_completed_frame(),
                                      &error) == false)
            {
                m_host_ptr->fail(error);

                result = false;
            }
        }
    }

    /* A frame that is not rewritten leaves the device in the state its own calls set, which can differ from what the binder
     * believes. Drop the calls the binder kept.
     */
    if (is_rewritten        == false &&
        m_matrix_binder_ptr != nullptr)
    {
        m_matrix_binder_ptr->forget();
    }

    bool has_buffered_calls = false;

    if (result)
    {
        const auto& item_vec = m_frame_buffer.get_item_vec();

        has_buffered_calls = (item_vec.empty() == false);
    }

    if (has_buffered_calls)
    {
        /* The frame is executed more than once only if it is complete and not skipped. FrameRunner::run() uses the same rule. */
        FrameExecutionOptions run_options = m_frame_execution;

        run_options.mode = m_frame_mode;

        uint32_t n_executions = 1;

        if (has_boundary         &&
            keeps_order == false &&
            skips       == false)
        {
            if (m_frame_mode == FrameExecution::TWICE)
            {
                n_executions = 2;
            }
            else
            if (m_frame_mode == FrameExecution::VARIANTS)
            {
                n_executions = std::max<uint32_t>(1,
                                                  static_cast<uint32_t>(run_options.variant_vec.size() ) );
            }
        }

        set_executors_n_executions(n_executions);

        const auto begin_execution_func = [this, uses_history](const uint32_t& in_n_execution)
        {
            return begin_frame_execution(uses_history,
                                         in_n_execution);
        };

        const auto get_call_executor_func = [this](const Capture::APIDumpLoader::DumpedAPICall& in_call)
        {
            return m_host_ptr->get_call_executor_ptr(Capture::APIDumpLoader::get_api_group(in_call.func) );
        };

        const auto execute_call_func = [this, is_rewritten](const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                            const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                            const size_t&                                  in_n_call,
                                                            const uint32_t&                                in_n_execution)
        {
            bool is_ok = false;

            if (is_rewritten)
            {
                is_ok = execute_rewritten_call(in_call,
                                               in_chunk_source,
                                               in_n_call,
                                               in_n_execution);
            }
            else
            {
                is_ok = m_host_ptr->execute_call(in_call,
                                                 in_chunk_source);
            }

            return is_ok;
        };

        const auto execute_span_func = [this, is_rewritten](const Stereo::OpenGL::RecordedCall* in_calls_ptr,
                                                            const size_t&                       in_n_calls,
                                                            const size_t&                       in_n_first_call,
                                                            const uint32_t&                     in_n_execution)
        {
            (void) in_n_execution;

            return execute_vertex_span(in_calls_ptr,
                                       in_n_calls,
                                       in_n_first_call,
                                       is_rewritten);
        };

        const auto capture_execution_func = [this, in_n_frame, is_rewritten, uses_history](const uint32_t& in_n_execution)
        {
            bool result = true;

            /* The depth of a frame is that of one of its executions, the first. */
            if (is_rewritten        &&
                in_n_execution == 0)
            {
                result = measure_pass_depth();
            }

            if (result)
            {
                result = capture_execution(in_n_frame,
                                           in_n_execution,
                                           uses_history);
            }

            return result;
        };

        const auto&            executor_ptr_vec = m_host_ptr->get_call_executor_ptr_vec();
        FrameRunner::Functions functions;

        functions.begin_func        = begin_execution_func;
        functions.capture_func      = capture_execution_func;
        functions.execute_func      = execute_call_func;
        functions.execute_span_func = execute_span_func;
        functions.get_executor_func = get_call_executor_func;

        result = FrameRunner::run(m_frame_buffer,
                                  has_boundary,
                                  keeps_order,
                                  skips,
                                  run_options,
                                  executor_ptr_vec,
                                  functions);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_calls_as_read(const ExecuteCallFunc& in_execute_call_func,
                                                                           const CaptureFunc&     in_capture_func,
                                                                           bool*                  out_has_workload_ended_ptr)
{
    bool has_boundary = false;
    bool result       = true;

    set_executors_n_executions(1);

    *out_has_workload_ended_ptr = false;

    while (has_boundary == false)
    {
        const Capture::APIDumpLoader::DumpedAPICall* call_ptr = nullptr;

        if (read_next_call(&call_ptr) == false)
        {
            *out_has_workload_ended_ptr = true;

            break;
        }

        has_boundary = Capture::APIDumpLoader::is_frame_boundary(*call_ptr);

        if (has_boundary)
        {
            result = in_capture_func();
        }

        if (result)
        {
            result = in_execute_call_func(*call_ptr);
        }

        if (result == false)
        {
            break;
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_direct_frame(const uint32_t& in_n_frame,
                                                                          bool*           out_has_workload_ended_ptr)
{
    const auto capture_func = [this, in_n_frame]()
    {
        return capture_execution(in_n_frame,
                                 0,      /* in_n_execution */
                                 false); /* in_uses_history */
    };

    const auto execute_call_func = [this](const Capture::APIDumpLoader::DumpedAPICall& in_call)
    {
        return m_host_ptr->execute_call(in_call,
                                        m_host_ptr->get_chunk_source() );
    };

    return execute_calls_as_read(execute_call_func,
                                 capture_func,
                                 out_has_workload_ended_ptr);
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_draw_call(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                       const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                       const bool&                                    in_is_affected,
                                                                       const bool&                                    in_is_presented,
                                                                       const bool&                                    in_is_pushed,
                                                                       const uint64_t&                                in_cover_key,
                                                                       const Analysis::Recipe::Eye&                   in_eye,
                                                                       const uint32_t&                                in_pass_structure_id)
{
    Stereo::Core::ScreenParallaxPlanner::Input input;
    bool                                       is_moved  = false;
    const uint64_t                             shape_key = m_session_ptr->get_completed_frame().shape_key;

    OverlayChunkSource overlay(in_chunk_source);

    const float                           picture_width = m_session_ptr->get_model().pass_structure_interner.get_structure(in_pass_structure_id).viewport.width;
    Stereo::Core::ScreenShiftPlan         plan;
    Capture::APIDumpLoader::DumpedAPICall rewritten;

    const DrawDepth depth = get_draw_depth(shape_key);

    input.convergence_distance = depth.convergence_distance;
    input.cover_key            = in_cover_key;
    input.eye                  = in_eye;
    input.eye_separation       = depth.eye_separation;
    input.has_extent           = Stereo::Replay::EngineDLL::D3D7DrawRewriter::find_extent(in_call,
                                                                                          in_chunk_source,
                                                                                          picture_width,
                                                                                         &input.reaches_both_sides);
    input.is_affected          = in_is_affected;
    input.is_overlay_pushed    = in_is_pushed;
    input.is_presented         = in_is_presented;
    input.picture_width        = picture_width;
    input.separation_limit     = depth.separation_limit;

    plan = Stereo::Core::ScreenParallaxPlanner::plan(*m_recipe_applier_ptr,
                                                     input);

    switch (plan.kind)
    {
        case Stereo::Core::ScreenShiftKind::NONE:
        {
            break;
        }

        case Stereo::Core::ScreenShiftKind::PER_VERTEX:
        {
            is_moved = D3D7DrawRewriter::rewrite(in_call,
                                                   in_chunk_source,
                                                   Stereo::Core::ScreenSpaceVertexShifter::make_parameters(plan),
                                                  &overlay,
                                                  &rewritten);

            break;
        }

        case Stereo::Core::ScreenShiftKind::UNIFORM:
        {
            is_moved = D3D7DrawRewriter::rewrite_by(in_call,
                                                      in_chunk_source,
                                                      plan.uniform_shift_pixels,
                                                     &overlay,
                                                     &rewritten);

            break;
        }

        default:
        {
            AI_FAIL_UNSUPPORTED(plan.kind);
        }
    }

    return (is_moved) ? m_host_ptr->execute_call(rewritten,
                                                 overlay)
                      : m_host_ptr->execute_call(in_call,
                                                 in_chunk_source);
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_frame(::Replay::ReplayEngineDLL::IFrameHost* in_host_ptr,
                                                                   bool*                                  out_has_workload_ended_ptr)
{
    bool           is_dead   = false;
    bool           is_direct = false;
    const uint32_t n_frame   = in_host_ptr->get_n_frames_presented();
    bool           result    = false;

    /* Nothing reads the content of a frame that a slice leaves out. Play such a frame as it is, which is quicker: the slice skipper
     * leaves out its content calls, so only the calls that set state run.
     */
    if (m_slice_skipper_ptr != nullptr)
    {
        is_dead = m_slice_skipper_ptr->is_dead_frame(n_frame);
    }

    is_direct = (m_frame_execution.mode == FrameExecution::DIRECT        ||
                 is_dead                                                 ||
                 n_frame                <  m_frame_execution.first_frame ||
                 n_frame                >  m_frame_execution.last_frame);

    m_host_ptr               = in_host_ptr;
    m_both_eyes_executor_ptr = find_both_eyes_executor_ptr();
    m_eye_shift_executor_ptr = find_executor_ptr<IEyeShiftExecutor>();

    if (m_both_eyes_executor_ptr != nullptr)
    {
        /* A frame that is executed as it is read is flat. */
        m_both_eyes_executor_ptr->begin_frame  (0.0f,  /* in_eye_separation       */
                                                0.0f); /* in_convergence_distance */
        m_both_eyes_executor_ptr->set_shown_eye(m_frame_execution.eye);
    }

    /* Only the affected draws of a frame that is rewritten are moved. */
    if (m_eye_shift_executor_ptr != nullptr)
    {
        m_eye_shift_executor_ptr->set_eye_shift(Core::EyeShift() );
    }

    /* Read the strength once per frame, as the separation is. */
    m_frame_depth_strength   = m_depth_strength;
    m_boundary_timestamp_qpc = 0;

    if (m_scene_depth_ptr != nullptr)
    {
        m_scene_depth_ptr->set_depth_strength(m_frame_depth_strength);
    }

    if (is_direct                == false   &&
        m_both_eyes_executor_ptr == nullptr)
    {
        result = execute_buffered_frame(n_frame,
                                        out_has_workload_ended_ptr);
    }
    else
    {
        /* A frame played as it is leaves the device in the state the application set, which the binder does not know. Drop the kept
         * calls.
         */
        if (m_matrix_binder_ptr != nullptr)
        {
            m_matrix_binder_ptr->forget();
        }

        result = (is_direct) ? execute_direct_frame   (n_frame,
                                                       out_has_workload_ended_ptr)
                             : execute_both_eyes_frame(n_frame,
                                                       out_has_workload_ended_ptr);
    }

    /* The scenes are followed through every frame, however it is played, so that the strength can be changed at any time. The eyes of this
     * frame are what the frames before it said, as in live playback.
     */
    if (result                              &&
        m_boundary_timestamp_qpc != 0       &&
        m_scene_depth_ptr        != nullptr)
    {
        /* Without the analysis, all frames are of one scene. */
        const uint64_t shape_key = (m_session_ptr != nullptr) ? m_session_ptr->get_completed_frame().shape_key
                                                              : 0;

        m_scene_depth_ptr->on_frame_ended(shape_key,
                                          m_boundary_timestamp_qpc,
                                          m_host_ptr->get_segment().qpc_frequency);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_rewritten_call(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                            const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                            const size_t&                                  in_n_call,
                                                                            const uint32_t&                                in_n_execution)
{
    const uint64_t              call_index = m_session_ptr->get_completed_frame().first_call_index + in_n_call;
    Analysis::Recipe::Eye       eye        = m_frame_execution.eye;
    const auto&                 frame      = m_session_ptr->get_completed_frame();
    uint32_t                    pass_index = 0;
    Analysis::Recipe::CallPlace place;
    bool                        result     = false;

    /* In the TWICE mode the first execution is for the left eye and the second for the right eye. */
    if (m_frame_execution.mode == FrameExecution::TWICE)
    {
        eye = (in_n_execution == 0) ? Analysis::Recipe::Eye::LEFT
                                    : Analysis::Recipe::Eye::RIGHT;
    }

    /* Depth is measured in the first execution of a frame. */
    const bool is_measuring = (in_n_execution         == 0    &&
                               m_frame_depth_strength >  0.0f &&
                               m_scene_depth_ptr      != nullptr);

    const bool is_pass_state_read = (is_measuring) ? read_pass_state(in_call)
                                                   : true;

    const auto is_draw_before_call_func = [](const Analysis::APIDumpAnalysis::DrawInstance& in_draw,
                                             const uint64_t&                                in_call_index)
    {
        return (in_draw.call_index < in_call_index);
    };

    /* The draws are sorted by call index, so a binary search finds the first draw at or after this call. */
    const auto draw_iterator = std::lower_bound(frame.draw_instance_vec.begin(),
                                                frame.draw_instance_vec.end  (),
                                                call_index,
                                                is_draw_before_call_func);

    /* What a draw needs before its first call (glBegin, for a block of vertices) is done there: nothing of it can be done inside the block. */
    bool       is_draw_ready   = true;
    size_t     n_starting_draw = 0;
    const bool is_draw_start   = m_draw_start_list.find(call_index,
                                                       &n_starting_draw);

    if (is_draw_start &&
        is_pass_state_read)
    {
        is_draw_ready = begin_draw(in_call,
                                   frame,
                                   n_starting_draw,
                                   eye);
    }

    if (is_draw_ready      == false ||
        is_pass_state_read == false)
    {
        result = false;
    }
    else
    if (is_call_skipped(call_index) )
    {
        /* A call that belongs to a draw that is left out and comes before the call of the draw. Skip it. */
        result = true;
    }
    else
    if (m_view_anchor_call_index_set.count(call_index) != 0)
    {
        /* The call that begins the camera of the affected draws. It loads the shift of the eye. */
        result = execute_view_anchor_call(in_call,
                                          in_chunk_source,
                                          eye);
    }
    else
    if (draw_iterator             != frame.draw_instance_vec.end() &&
        draw_iterator->call_index == call_index)
    {
        const size_t n_first_draw = static_cast<size_t>(draw_iterator - frame.draw_instance_vec.begin() );
        const size_t n_end_draw   = find_call_end(frame,
                                                  n_first_draw);
        const auto&  last_draw    = frame.draw_instance_vec.at(n_end_draw - 1);

        const auto& decision = m_call_decision_vec.at(n_first_draw);

        /* A skipped draw needs nothing on the device, so nothing is executed. */
        if (decision.draw_class == Analysis::Recipe::DrawClass::SKIPPED)
        {
            result = true;
        }
        else
        {
            const bool is_of_scene = (decision.draw_class == Analysis::Recipe::DrawClass::AFFECTED);

            m_scene_depth_ptr->on_draw(last_draw.signature_key);

            if (is_measuring &&
                is_of_scene)
            {
                report_affected_draw(in_call,
                                     frame,
                                     last_draw);
            }

            /* A draw attached to the camera is made the same for both eyes (see begin_draw()). */
            const bool is_affected = (is_of_scene                                                   &&
                                      m_attached_draw_call_set.count(last_draw.call_index) == 0);

            if (m_eye_shift_executor_ptr != nullptr)
            {
                const size_t n_eye = (eye == Analysis::Recipe::Eye::LEFT) ? 0
                                                                          : 1;

                m_eye_shift_executor_ptr->set_eye_shift( (is_affected) ? m_frame_eye_shift_array.at(n_eye)
                                                                       : Core::EyeShift() );
            }

            const DrawDepth depth        = get_draw_depth(frame.shape_key);
            const auto      api_group    = Capture::APIDumpLoader::get_api_group(in_call.func);
            const bool      is_covering  = m_recipe_applier_ptr->is_draw_covering(last_draw.cover_key);
            const bool      is_presented = (draw_iterator->pass_index < frame.pass_is_presented_vec.size() ) ? frame.pass_is_presented_vec.at(draw_iterator->pass_index)
                                                                                                             : false;

            /* As in live playback: a draw into a texture is not pushed, because the texture is used elsewhere, and neither is one that covers the view, which would
             * leave a strip bare. OpenGL pushes with the viewport (see begin_draw() ).
             */
            const bool is_pushed_by_matrix = (decision.is_pushed                                        &&
                                              is_covering  == false                                     &&
                                              is_presented                                              &&
                                              api_group    != Capture::APIDumpLoader::APIGroup::GL);

            /* Put the matrices the draw needs on the device first. */
            result = m_matrix_binder_ptr->before_draw(is_affected,
                                                      eye,
                                                      depth.eye_separation,
                                                      depth.convergence_distance,
                                                      is_pushed_by_matrix);

            if (result)
            {
                result = execute_draw_call(in_call,
                                           in_chunk_source,
                                           is_affected,
                                           is_presented,
                                           decision.is_pushed,
                                           last_draw.cover_key,
                                           eye,
                                           frame.pass_instance_vec.at(draw_iterator->pass_index).structure_id);
            }

            /* Restore the viewport that was moved before the first call of a draw that the recipe pushes. */
            if (result                                      &&
                m_saved_viewport_by_draw_call_map.empty() == false)
            {
                const auto saved_iterator = m_saved_viewport_by_draw_call_map.find(draw_iterator->call_index);

                if (saved_iterator != m_saved_viewport_by_draw_call_map.end() )
                {
                    result = execute_viewport_call(in_call,
                                                   saved_iterator->second,
                                                   0.0f,
                                                   false /* in_is_side_reaching */);

                    m_saved_viewport_by_draw_call_map.erase(saved_iterator);
                }
            }

            if (result)
            {
                result = restore_view_matrix(draw_iterator->call_index);
            }
        }
    }
    else
    if (m_recipe_applier_ptr->has_rule_for(in_call.func) == false)
    {
        /* Most calls do not involve a matrix. Play them as they are, without looking up their pass. */
        result = m_host_ptr->execute_call(in_call,
                                          in_chunk_source);
    }
    else
    {
        place.shape_key = frame.shape_key;

        if (Analysis::APIDumpAnalysis::ModelBuilder::find_pass_index(frame,
                                                                     call_index,
                                                                    &pass_index) )
        {
            place.has_pass = true;
            place.pass_key = frame.pass_key_vec.at(pass_index);
        }

        const DrawDepth depth = get_draw_depth(frame.shape_key);

        /* The binder keeps a call that sets a matrix the recipe changes and executes it before the draw that needs it. If the binder
         * does not take the call, execute it now.
         */
        result = true;

        if (m_matrix_binder_ptr->on_call(in_call,
                                         in_chunk_source,
                                         place,
                                         eye,
                                         depth.eye_separation,
                                         depth.convergence_distance) == false)
        {
            result = m_host_ptr->execute_call(in_call,
                                              in_chunk_source);
        }
    }

    m_modelview_keeper.on_call_made(in_call.func);

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_vertex_span(const Stereo::OpenGL::RecordedCall* in_calls_ptr,
                                                                         const size_t&                       in_n_calls,
                                                                         const size_t&                       in_n_first_call,
                                                                         const bool&                         in_is_rewritten)
{
    bool is_skipped = false;
    bool result     = true;

    if (in_is_rewritten)
    {
        const uint64_t first_call_index = m_session_ptr->get_completed_frame().first_call_index + in_n_first_call;
        const uint64_t last_call_index  = first_call_index + in_n_calls - 1;
        const bool     is_last_skipped  = is_call_skipped(last_call_index);

        is_skipped = is_call_skipped(first_call_index);

        /* What is left out starts with the first call of a draw or after its last one, and the calls of a span are neither. */
        AI_ASSERT_ALWAYS(is_skipped == is_last_skipped,
                         "A part of a vertex span belongs to a draw that is left out");
    }

    if (is_skipped == false)
    {
        std::string error;

        result = m_gl_executor_ptr->execute_vertex_span(in_calls_ptr,
                                                        in_n_calls,
                                                       &error);

        if (result)
        {
            m_host_ptr->on_calls_executed(static_cast<uint32_t>(in_n_calls) );
        }
        else
        {
            m_host_ptr->fail(error);
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_view_anchor_call(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                              const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                              const Analysis::Recipe::Eye&                   in_eye)
{
    constexpr size_t   MATRIX_N_ELEMENTS = 16;
    constexpr uint32_t SHIFT_CHUNK_ID    = 0xfffffff1; /* no chunk of a workload has an ID this big */

    const DrawDepth                                   depth  = get_draw_depth(m_session_ptr->get_completed_frame().shape_key);
    const auto                                        shift  = Analysis::Recipe::RecipeApplier::make_eye_shift_matrix(in_eye,
                                                                                                                        depth.anchor_separation,
                                                                                                                        depth.anchor_distance);
    Analysis::APIDumpAnalysis::Frontends::GLMatrix    loaded = shift;
    Capture::APIDumpLoader::DumpedAPICall             rewritten;
    bool                                              result = false;

    OverlayChunkSource overlay(in_chunk_source);

    /* Kept for the draws that have the shift taken off again. */
    m_current_anchor_depth = depth;

    /* The eye shift is applied as the left factor of the camera base: alone after glLoadIdentity, multiplied with the loaded matrix
     * after glLoadMatrixf/d. The rewritten call is always a glLoadMatrixf.
     */
    switch (in_call.func)
    {
        case APIInterceptor::APIFUNCTION_GL_GLLOADIDENTITY:
        {
            result = true;

            break;
        }

        case APIInterceptor::APIFUNCTION_GL_GLLOADMATRIXD:
        case APIInterceptor::APIFUNCTION_GL_GLLOADMATRIXF:
        {
            const bool                               is_double = (in_call.func == APIInterceptor::APIFUNCTION_GL_GLLOADMATRIXD);
            const Capture::APIDumpLoader::DataChunk* chunk_ptr = nullptr;

            if (in_call.arg_in_vec.empty()                                                  == false &&
                in_call.arg_in_vec.at(0).type                                               == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
            {
                chunk_ptr = in_chunk_source.get_data_chunk_ptr(in_call.arg_in_vec.at(0).get_data_chunk_id() );
            }

            if (chunk_ptr != nullptr                                                                           &&
                chunk_ptr->size() == MATRIX_N_ELEMENTS * ((is_double) ? sizeof(double)
                                                                      : sizeof(float) ) )
            {
                Analysis::APIDumpAnalysis::Frontends::GLMatrix program_matrix = {};

                for (size_t n_element = 0;
                            n_element < MATRIX_N_ELEMENTS;
                          ++n_element)
                {
                    if (is_double)
                    {
                        double element = 0.0;

                        ::memcpy(&element,
                                 chunk_ptr->data() + n_element * sizeof(double),
                                 sizeof(double) );

                        program_matrix.at(n_element) = static_cast<float>(element);
                    }
                    else
                    {
                        ::memcpy(&program_matrix.at(n_element),
                                 chunk_ptr->data() + n_element * sizeof(float),
                                 sizeof(float) );
                    }
                }

                loaded = Analysis::APIDumpAnalysis::Frontends::GLMatrixMath::multiply(shift,
                                                                                      program_matrix);
                result = true;
            }
            else
            {
                m_host_ptr->fail("The matrix that begins the camera of a draw that the recipe affects cannot be read from the call.");
            }

            break;
        }

        default:
        {
            m_host_ptr->fail(std::string("The camera of a draw that the recipe affects begins with ")        +
                             Capture::APIDumpNames::get_function_name(in_call.func)                          +
                             ", which cannot take the shift of an eye: only a glLoadIdentity, a glLoadMatrixf or a glLoadMatrixd can.");

            break;
        }
    }

    if (result)
    {
        Capture::APIDumpLoader::DataChunk shift_chunk(sizeof(loaded));

        ::memcpy(shift_chunk.data(),
                 loaded.data(),
                 sizeof(loaded) );

        overlay.set_chunk(SHIFT_CHUNK_ID,
                          shift_chunk);

        rewritten      = FrameBuffer::copy_call(in_call);
        rewritten.func = APIInterceptor::APIFUNCTION_GL_GLLOADMATRIXF;

        rewritten.arg_in_vec.assign(1,
                                    APIInterceptor::APIFunctionArgument::create_data_chunk_id(SHIFT_CHUNK_ID) );

        result = m_host_ptr->execute_call(rewritten,
                                          overlay);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::execute_viewport_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                           const Analysis::APIDumpAnalysis::Viewport&   in_viewport,
                                                                           const float&                                 in_shift_pixels,
                                                                           const bool&                                  in_is_side_reaching)
{
    const auto pushed_viewport = Stereo::Core::PushShiftPlanner::make_viewport(static_cast<int32_t>(::lroundf(in_viewport.x) ),
                                                                               static_cast<int32_t>(::lroundf(in_viewport.width) ),
                                                                               in_shift_pixels,
                                                                               in_is_side_reaching);

    Capture::APIDumpLoader::DumpedAPICall rewritten = FrameBuffer::copy_call(in_call);

    rewritten.func = APIInterceptor::APIFUNCTION_GL_GLVIEWPORT;

    rewritten.arg_in_vec.clear ();
    rewritten.arg_out_vec.clear();
    rewritten.returned_value_ptr.reset();

    rewritten.arg_in_vec.push_back(APIInterceptor::APIFunctionArgument::create_i32(pushed_viewport.x) );
    rewritten.arg_in_vec.push_back(APIInterceptor::APIFunctionArgument::create_i32(static_cast<int32_t>(::lroundf(in_viewport.y) ) ) );
    rewritten.arg_in_vec.push_back(APIInterceptor::APIFunctionArgument::create_i32(pushed_viewport.width) );
    rewritten.arg_in_vec.push_back(APIInterceptor::APIFunctionArgument::create_i32(static_cast<int32_t>(::lroundf(in_viewport.height) ) ) );

    return m_host_ptr->execute_call(rewritten,
                                    m_host_ptr->get_chunk_source() );
}

Analysis::APIDumpAnalysis::Viewport Stereo::Replay::EngineDLL::StereoFrameExecutor::find_base_viewport(const Analysis::APIDumpAnalysis::Viewport& in_pass_viewport) const
{
    Analysis::APIDumpAnalysis::Viewport result = in_pass_viewport;

    for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
    {
        IEyeExecutor* const                 eye_executor_ptr = dynamic_cast<IEyeExecutor*>(executor_ptr);
        Analysis::APIDumpAnalysis::Viewport device_viewport  = in_pass_viewport;

        if (eye_executor_ptr != nullptr)
        {
            if (eye_executor_ptr->read_viewport(&device_viewport) )
            {
                result = device_viewport;

                break;
            }
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::find_draw_projection(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                          const uint64_t&                                  in_call_index,
                                                                          std::array<float, 16>*                           out_projection_f32mat_ptr)
{
    const auto is_before_call_func = [](const Analysis::APIDumpAnalysis::DrawProjection& in_projection,
                                        const uint64_t&                                  in_searched_call_index)
    {
        return (in_projection.call_index < in_searched_call_index);
    };

    const auto projection_iterator = std::lower_bound(in_frame.draw_projection_vec.begin(),
                                                      in_frame.draw_projection_vec.end  (),
                                                      in_call_index,
                                                      is_before_call_func);
    const bool result              = (projection_iterator             != in_frame.draw_projection_vec.end() &&
                                      projection_iterator->call_index == in_call_index);

    if (result)
    {
        /* The x scale is that of the camera, as for the shift of the eyes: the one of a draw can have the scale of its model in it. */
        *out_projection_f32mat_ptr = Core::DepthRangeMeasurer::make_opengl_projection(in_frame.projection_scale_x,
                                                                                      projection_iterator->z_scale,
                                                                                      projection_iterator->z_shift);
    }

    return result;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::find_draw_starts(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame)
{
    size_t n_end_draw = 0;

    m_attached_draw_call_set.clear();
    m_draw_start_list.clear();
    m_saved_view_matrix_by_draw_call_map.clear();
    m_saved_viewport_by_draw_call_map.clear();

    for (size_t n_first_draw = 0;
                n_first_draw < in_frame.draw_instance_vec.size();
                n_first_draw = n_end_draw)
    {
        n_end_draw = find_call_end(in_frame,
                                   n_first_draw);

        const auto& decision = m_call_decision_vec.at(n_first_draw);

        if (decision.draw_class != Analysis::Recipe::DrawClass::SKIPPED)
        {
            const auto& first_draw = in_frame.draw_instance_vec.at(n_first_draw);

            /* The calls of a draw start with its own call, unless the front end reports an earlier first call. */
            const uint64_t first_call = (first_draw.first_call_index < first_draw.call_index) ? first_draw.first_call_index
                                                                                              : first_draw.call_index;

            m_draw_start_list.add(first_call,
                                  n_end_draw - 1);
        }
    }
}

Stereo::Replay::EngineDLL::IBothEyesExecutor* Stereo::Replay::EngineDLL::StereoFrameExecutor::find_both_eyes_executor_ptr() const
{
    IBothEyesExecutor* result_ptr = find_executor_ptr<IBothEyesExecutor>();

    if (result_ptr != nullptr)
    {
        if (result_ptr->makes_both_eyes() == false)
        {
            result_ptr = nullptr;
        }
    }

    return result_ptr;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::find_skipped_call_ranges(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame)
{
    size_t n_end_draw = 0;

    m_skipped_call_range_vec.clear();

    for (size_t n_first_draw = 0;
                n_first_draw < in_frame.draw_instance_vec.size();
                n_first_draw = n_end_draw)
    {
        n_end_draw = find_call_end(in_frame,
                                   n_first_draw);

        const auto& first_draw = in_frame.draw_instance_vec.at(n_first_draw);
        const bool  is_skipped = (m_call_decision_vec.at(n_first_draw).draw_class == Analysis::Recipe::DrawClass::SKIPPED);

        if (first_draw.first_call_index < first_draw.call_index &&
            is_skipped)
        {
            m_skipped_call_range_vec.push_back({first_draw.first_call_index,
                                                first_draw.call_index - 1});
        }
    }
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::find_truncation_call(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                          const uint64_t&                                  in_truncate_pass_key,
                                                                          const uint64_t&                                  in_truncate_draw_key)
{
    for (const auto& draw : in_frame.draw_instance_vec)
    {
        const uint64_t pass_key = in_frame.pass_key_vec.at(draw.pass_index);

        if (pass_key             == in_truncate_pass_key &&
            draw.structure_key   == in_truncate_draw_key)
        {
            /* Keep the last match: the draws are in call order, so the last match has the highest call index. */
            m_truncate_after_call = draw.call_index;
        }
    }
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::find_view_anchor_calls(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                            std::string*                                     out_error_ptr)
{
    std::set<uint64_t>                          affected_anchor_set;
    std::set<std::pair<uint64_t, uint64_t> >    anchorless_draw_set; /* the pass key and the draw key */
    std::set<uint64_t>                          unaffected_anchor_set;
    bool                                        result = true;

    m_view_anchor_call_index_set.clear();

    /* The eye shift is applied where a camera begins, so every draw sharing it is shifted: a draw held flat only by its cover key
     * push keeps the rules when it shares an affected draw's camera (the live converter has no such limit). A baked flat layer is never released.
     */
    {
        std::set<uint64_t> shared_anchor_set;

        size_t n_end_draw = 0;

        for (size_t n_first_draw = 0;
                    n_first_draw < in_frame.draw_instance_vec.size();
                    n_first_draw = n_end_draw)
        {
            n_end_draw = find_call_end(in_frame,
                                       n_first_draw);

            const auto& decision = m_call_decision_vec.at(n_first_draw);

            if (decision.draw_class == Analysis::Recipe::DrawClass::AFFECTED)
            {
                for (size_t n_draw = n_first_draw;
                            n_draw < n_end_draw;
                          ++n_draw)
                {
                    const uint64_t anchor = in_frame.draw_instance_vec.at(n_draw).view_anchor_call_index;

                    if (anchor != UINT64_MAX)
                    {
                        shared_anchor_set.insert(anchor);
                    }
                }
            }
        }

        for (const auto& draw : in_frame.draw_instance_vec)
        {
            const bool is_anchor_shared = (shared_anchor_set.count(draw.view_anchor_call_index) != 0);
            const bool is_cover_pushed  = (m_recipe_applier_ptr->is_cover_pushed(draw.cover_key) &&
                                           m_recipe_applier_ptr->is_part_cover  (draw.cover_key) == false);

            if (is_anchor_shared &&
                is_cover_pushed)
            {
                m_unflattened_draw_call_set.insert(draw.call_index);
            }
        }
    }

    /* The decisions made so far do not know of these draws. */
    if (m_unflattened_draw_call_set.empty() == false)
    {
        decide_calls(in_frame);
    }

    {
        size_t n_end_draw = 0;

        for (size_t n_first_draw = 0;
                    n_first_draw < in_frame.draw_instance_vec.size();
                    n_first_draw = n_end_draw)
        {
            n_end_draw = find_call_end(in_frame,
                                       n_first_draw);

            const auto& decision = m_call_decision_vec.at(n_first_draw);

            /* A call that is left out needs no camera. */
            if (decision.draw_class == Analysis::Recipe::DrawClass::SKIPPED)
            {
                continue;
            }

            /* A draw held at a fixed depth, like a protruding part, does not mind whether its camera is shifted: the shift is taken off for it
             * (see remove_eye_shift()).
             */
            const bool is_part = (decision.is_pushed &&
                                  m_recipe_applier_ptr->is_part_cover(in_frame.draw_instance_vec.at(n_end_draw - 1).cover_key) );

            if (decision.is_at_fixed_depth ||
                is_part)
            {
                continue;
            }

            const bool is_affected = (decision.draw_class == Analysis::Recipe::DrawClass::AFFECTED);

            for (size_t n_draw = n_first_draw;
                        n_draw < n_end_draw;
                      ++n_draw)
            {
                const auto&    draw     = in_frame.draw_instance_vec.at(n_draw);
                const uint64_t pass_key = in_frame.pass_key_vec.at(draw.pass_index);

                if (draw.view_anchor_call_index != UINT64_MAX)
                {
                    if (is_affected)
                    {
                        affected_anchor_set.insert(draw.view_anchor_call_index);
                    }
                    else
                    {
                        unaffected_anchor_set.insert(draw.view_anchor_call_index);
                    }
                }
                else
                if (is_affected                                                                      &&
                    m_recipe_applier_ptr->get_view_anchor_shift().leaves_draws_without_anchor == false)
                {
                    anchorless_draw_set.insert({pass_key,
                                                draw.structure_key});
                }
            }
        }
    }

    /* Report every kind of draw that has no camera anchor, so that one recipe change can mark all of them as unaffected. */
    if (anchorless_draw_set.empty() == false)
    {
        char key_i8vec64[64];

        *out_error_ptr = "Frame "                                                                                                            +
                         std::to_string(in_frame.frame_index)                                                                                +
                         ": draws that the recipe affects have a camera that does not begin at a glLoadIdentity at the bottom of the "       +
                         "model-view stack, so that nothing can give them the shift of an eye; the recipe has to leave them alone (unaffected):";

        for (const auto& anchorless_draw : anchorless_draw_set)
        {
            ::snprintf(key_i8vec64,
                       sizeof(key_i8vec64),
                       " pass 0x%016llx draw 0x%016llx;",
                       static_cast<unsigned long long>(anchorless_draw.first),
                       static_cast<unsigned long long>(anchorless_draw.second) );

            *out_error_ptr += key_i8vec64;
        }

        result = false;
    }

    for (const uint64_t anchor : affected_anchor_set)
    {
        if (result == false)
        {
            break;
        }

        if (unaffected_anchor_set.count(anchor) != 0)
        {
            *out_error_ptr = "Frame "                                                                                                +
                             std::to_string(in_frame.frame_index)                                                                    +
                             ": the camera of draws that are affected by the recipe, and of draws that are not, begins with the same " +
                             "call (" + std::to_string(anchor) + "), which can give it the shift of an eye or not, and not both.";

            result = false;
        }
    }

    if (result)
    {
        m_view_anchor_call_index_set = affected_anchor_set;
    }

    return result;
}


bool Stereo::Replay::EngineDLL::StereoFrameExecutor::get_eye_history_need(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                          const Capture::APIDumpLoader::APIGroup&          in_group,
                                                                          bool*                                            out_is_mono_ptr,
                                                                          bool*                                            out_needs_history_ptr,
                                                                          std::string*                                     out_error_ptr) const
{
    const bool  can_copy = can_copy_textures_per_eye(in_group);
    const auto& model    = m_session_ptr->get_model();
    const auto  policy   = m_recipe_applier_ptr->get_carried_texture_policy();
    bool        result   = true;

    *out_is_mono_ptr       = false;
    *out_needs_history_ptr = false;

    for (const auto& id : in_frame.loop_carried_resource_id_vec)
    {
        const auto& resource = model.resource_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(id) - 1);

        const bool is_swap_chain_image = (resource.description.kind == Analysis::APIDumpAnalysis::ResourceKind::SWAP_CHAIN_IMAGE);

        if (is_swap_chain_image)
        {
            /* The player keeps a separate picture for each eye. */
            *out_needs_history_ptr = true;
        }
        else
        {
            Analysis::APIDumpAnalysis::ResourceIdentity identity;
            bool                                        is_per_eye = false;

            /* A texture that the recipe lists as per-eye has a copy for each eye, so nothing is carried over from one eye to the other. */
            if (Analysis::APIDumpAnalysis::ResourceIdentities::find(model.resource_vec,
                                                                    id,
                                                                   &identity) )
            {
                is_per_eye = m_recipe_applier_ptr->is_per_eye_texture(identity);
            }

            if (is_per_eye &&
                can_copy)
            {
                /* Nothing to do. */
            }
            else
            if (is_per_eye)
            {
                const char* group_name_ptr = Capture::APIDumpLoader::get_api_group_name(in_group);

                *out_error_ptr = "Frame "                                                                        +
                                 std::to_string(in_frame.frame_index)                                            +
                                 " carries "                                                                     +
                                 resource.debug_name                                                             +
                                 " over from the previous frame. The recipe says that each eye has a copy of it " +
                                 "(per_eye_textures), which the replay cannot make for "                         +
                                 group_name_ptr                                                                  +
                                 ".";

                result = false;

                break;
            }
            else
            if (policy == Analysis::Recipe::CarriedTexturePolicy::MONO)
            {
                *out_is_mono_ptr = true;
            }
            else
            {
                *out_error_ptr = "Frame "                                                                                                                        +
                                 std::to_string(in_frame.frame_index)                                                                                            +
                                 " carries "                                                                                                                     +
                                 resource.debug_name                                                                                                             +
                                 " over from the previous frame, which cannot be rendered for two eyes: the recipe does not say that each eye has a copy of it.";

                result = false;

                break;
            }
        }
    }

    return result;
}

float Stereo::Replay::EngineDLL::StereoFrameExecutor::get_depth_strength() const
{
    return m_depth_strength;
}

Stereo::Replay::EngineDLL::DrawDepth Stereo::Replay::EngineDLL::StereoFrameExecutor::get_draw_depth(const uint64_t& in_shape_key) const
{
    DrawDepth result;

    if (m_frame_depth_strength > 0.0f)
    {
        result = m_scene_depth_ptr->get_draw_depth();
    }
    else
    {
        /* The separation is that of the frame; the scene (the kind of frame, identified by its shape key) provides the rest. */
        const auto anchor = m_recipe_applier_ptr->get_view_anchor_depth(m_frame_eye_separation,
                                                                        in_shape_key);

        result.anchor_distance      = anchor.convergence_distance;
        result.anchor_separation    = anchor.eye_separation;
        result.convergence_distance = m_recipe_applier_ptr->get_scene_convergence_distance(in_shape_key);
        result.eye_separation       = m_frame_eye_separation;
        result.separation_limit     = m_recipe_applier_ptr->get_scene_max_separation(in_shape_key);
    }

    return result;
}

float Stereo::Replay::EngineDLL::StereoFrameExecutor::get_eye_separation() const
{
    return m_eye_separation;
}

const Analysis::APIDumpAnalysis::Viewport* Stereo::Replay::EngineDLL::StereoFrameExecutor::get_pass_viewport_ptr(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                                                                 const Analysis::APIDumpAnalysis::DrawInstance&   in_draw) const
{
    const uint32_t pass_structure_id = in_frame.pass_instance_vec.at(in_draw.pass_index).structure_id;

    return &m_session_ptr->get_model().pass_structure_interner.get_structure(pass_structure_id).viewport;
}

float Stereo::Replay::EngineDLL::StereoFrameExecutor::get_push_shift_pixels(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                            const Analysis::APIDumpAnalysis::DrawInstance&   in_draw,
                                                                            const Analysis::Recipe::DrawDecision&            in_decision,
                                                                            const Analysis::Recipe::Eye&                     in_eye,
                                                                            const float&                                     in_viewport_width) const
{
    const DrawDepth depth  = get_draw_depth(in_frame.shape_key);
    float           result = 0.0f;

    if (in_decision.is_at_fixed_depth)
    {
        result = Stereo::Core::PushShiftPlanner::plan_fixed_depth(*m_recipe_applier_ptr,
                                                                  in_eye,
                                                                  in_decision.fixed_parallax,
                                                                  in_viewport_width,
                                                                  depth.eye_separation);
    }
    else
    if (in_decision.is_pushed)
    {
        const float cover_parallax = m_recipe_applier_ptr->get_cover_push_parallax(in_draw.cover_key);
        const bool  is_affected    = (in_decision.draw_class == Analysis::Recipe::DrawClass::AFFECTED);

        result = Stereo::Core::PushShiftPlanner::plan(*m_recipe_applier_ptr,
                                                      in_eye,
                                                      cover_parallax,
                                                      is_affected,
                                                      in_viewport_width,
                                                      depth.eye_separation,
                                                      depth.separation_limit);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::is_call_skipped(const uint64_t& in_call_index) const
{
    /* The ranges do not overlap, and are in the order of the calls. */
    const auto is_before_range_func = [](const uint64_t&                          in_index,
                                         const std::pair<uint64_t, uint64_t>&     in_range)
    {
        return (in_index < in_range.first);
    };

    const auto range_iterator = std::upper_bound(m_skipped_call_range_vec.begin(),
                                                 m_skipped_call_range_vec.end  (),
                                                 in_call_index,
                                                 is_before_range_func);
    bool       result         = false;

    if (range_iterator != m_skipped_call_range_vec.begin() )
    {
        const auto& range = *(range_iterator - 1);

        result = (in_call_index <= range.second);
    }

    /* Calls after the cut point are skipped. */
    if (m_truncate_after_call != UINT64_MAX &&
        in_call_index          > m_truncate_after_call)
    {
        result = true;
    }

    return result;
}

Analysis::Recipe::DrawDecision Stereo::Replay::EngineDLL::StereoFrameExecutor::decide_call_here(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                                                const size_t&                                    in_n_first_draw,
                                                                                                const size_t&                                    in_n_end_draw) const
{
    Stereo::Core::CallDrawClassCombiner combiner;
    Analysis::Recipe::DrawDecision      result;

    for (size_t n_draw = in_n_first_draw;
                n_draw < in_n_end_draw;
              ++n_draw)
    {
        const auto& draw = in_frame.draw_instance_vec.at(n_draw);

        /* The rest of the decision is that of the last draw, as in live playback. */
        result = decide_draw_here(in_frame.pass_key_vec.at(draw.pass_index),
                                  draw);

        combiner.add(result.draw_class,
                     result.is_pushed);
    }

    result.draw_class        = combiner.get_draw_class();
    result.is_pushed         = combiner.is_pushed     ();
    result.is_at_fixed_depth = (result.is_at_fixed_depth &&
                                result.is_pushed);

    return result;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::decide_calls(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame)
{
    size_t n_end_draw = 0;

    m_call_decision_vec.assign(in_frame.draw_instance_vec.size(),
                               Analysis::Recipe::DrawDecision() );

    for (size_t n_first_draw = 0;
                n_first_draw < in_frame.draw_instance_vec.size();
                n_first_draw = n_end_draw)
    {
        n_end_draw = find_call_end(in_frame,
                                   n_first_draw);

        m_call_decision_vec.at(n_first_draw) = decide_call_here(in_frame,
                                                                n_first_draw,
                                                                n_end_draw);
    }
}

Analysis::Recipe::DrawDecision Stereo::Replay::EngineDLL::StereoFrameExecutor::decide_draw_here(const uint64_t&                                in_pass_key,
                                                                                                const Analysis::APIDumpAnalysis::DrawInstance& in_draw) const
{
    Analysis::Recipe::DrawQuery query;

    query.cover_key                = in_draw.cover_key;
    query.draw_key                 = in_draw.structure_key;
    query.has_pass                 = true;
    query.is_cover_hold_waived     = (m_unflattened_draw_call_set.count(in_draw.call_index) != 0);
    query.is_sampling_copied_color = in_draw.is_sampling_copied_color;
    query.pass_key                 = in_pass_key;
    query.shape_key                = m_session_ptr->get_completed_frame().shape_key;
    query.signature_key            = in_draw.signature_key;

    Analysis::Recipe::DrawDecision result = m_recipe_applier_ptr->decide_draw(query);

    /* Draws that the variant leaves out are skipped as well. */
    if (result.draw_class != Analysis::Recipe::DrawClass::SKIPPED)
    {
        const bool is_variant_skip = is_skipped_by_variant(in_pass_key,
                                                          in_draw.structure_key);

        if (is_variant_skip)
        {
            result.draw_class = Analysis::Recipe::DrawClass::SKIPPED;
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::is_depth_replaced(const Capture::APIDumpLoader::DumpedAPICall& in_call)
{
    uint32_t depth_flag       = 0;
    size_t   n_flags_argument = 0;
    bool     result           = false;

    switch (in_call.func)
    {
        /* Clear(self, Count, pRects, Flags, Color, Z, Stencil) */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR:
        {
            depth_flag       = Interception::Hooks::D3D9::D3DCLEAR_ZBUFFER;
            n_flags_argument = 3;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE:
        {
            result = true;

            break;
        }

        /* glClear(mask) */
        case APIInterceptor::APIFUNCTION_GL_GLCLEAR:
        {
            constexpr uint32_t DEPTH_BUFFER_BIT = 0x00000100;

            depth_flag = DEPTH_BUFFER_BIT;

            break;
        }

        default:
        {
            break;
        }
    }

    if (depth_flag                != 0                &&
        in_call.arg_in_vec.size() >  n_flags_argument)
    {
        uint32_t flags = 0;

        const bool is_read = APIInterceptor::read_number(in_call.arg_in_vec.at(n_flags_argument),
                                                        &flags);

        result = (is_read                    &&
                  (flags & depth_flag) != 0);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::is_skipped_by_variant(const uint64_t& in_pass_key,
                                                                           const uint64_t& in_draw_key) const
{
    bool result = false;

    if (m_variant_ptr != nullptr)
    {
        result = (std::find(m_variant_ptr->skipped_pass_key_vec.begin(),
                            m_variant_ptr->skipped_pass_key_vec.end  (),
                            in_pass_key) != m_variant_ptr->skipped_pass_key_vec.end() );

        for (size_t n_pass_draw = 0;
                    n_pass_draw < m_variant_ptr->skipped_pass_draw_vec.size() && result == false;
                  ++n_pass_draw)
        {
            const auto& pass_draw = m_variant_ptr->skipped_pass_draw_vec.at(n_pass_draw);

            result = (pass_draw.pass_key == in_pass_key &&
                      pass_draw.draw_key == in_draw_key);
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::is_per_eye_texture(const Capture::APIDumpLoader::APIGroup& in_group,
                                                                        const uint64_t&                         in_address) const
{
    Analysis::APIDumpAnalysis::ResourceIdentity identity;
    Analysis::APIDumpAnalysis::ResourceView     view;
    bool                                        result   = false;

    /* The analysis has already processed the call that created the object when the object is asked about, because calls are read
     * before they are played.
     */
    if (m_recipe_applier_ptr != nullptr &&
        m_session_ptr        != nullptr)
    {
        if (m_session_ptr->find_resource_view(in_group,
                                              in_address,
                                             &view) )
        {
            if (Analysis::APIDumpAnalysis::ResourceIdentities::find(m_session_ptr->get_model().resource_vec,
                                                                    view.resource_id,
                                                                   &identity) )
            {
                result = m_recipe_applier_ptr->is_per_eye_texture(identity);
            }
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::measure_pass_depth()
{
    std::string error;
    bool        result = true;

    if (m_frame_depth_strength > 0.0f    &&
        m_scene_depth_ptr      != nullptr)
    {
        const bool is_to_be_read = m_scene_depth_ptr->end_pass();

        if (is_to_be_read)
        {
            for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
            {
                IDepthReader* const reader_ptr = dynamic_cast<IDepthReader*>(executor_ptr);

                if (reader_ptr != nullptr)
                {
                    const bool is_read = reader_ptr->read_depth(m_pass_picture,
                                                               &m_depth_f32_vec,
                                                               &error);

                    if (is_read)
                    {
                        m_scene_depth_ptr->add_pass_depths(m_depth_f32_vec.data(),
                                                           m_depth_f32_vec.size() );
                    }

                    if (is_read                ||
                        error.empty() == false)
                    {
                        break;
                    }
                }
            }
        }
    }

    if (error.empty() == false)
    {
        m_host_ptr->fail(error);

        result = false;
    }

    return result;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::on_frame_presented()
{
    /* Frames that are not rendered for two eyes use the left eye, so go back to it after each presented frame. */
    set_executors_eye(Analysis::Recipe::Eye::LEFT);
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::on_rewind()
{
    if (m_recipe_applier_ptr != nullptr)
    {
        m_matrix_binder_ptr->forget();

        reset_session();

        m_scene_depth_ptr->reset();
    }

    m_eye_history = EyeHistory();
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::plan_eye_shifts(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame)
{
    const DrawDepth depth = get_draw_depth(in_frame.shape_key);

    m_frame_eye_shift_array = Stereo::Core::EyeShiftPlanner::plan_eyes(depth.anchor_separation,
                                                                       depth.anchor_distance,
                                                                       in_frame.projection_scale_x);
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::prepare_variant(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                     const FrameVariant*                              in_variant_ptr,
                                                                     std::string*                                     out_error_ptr)
{
    bool result = true;

    m_variant_ptr = in_variant_ptr;

    m_unflattened_draw_call_set.clear();

    decide_calls            (in_frame);
    find_skipped_call_ranges(in_frame);
    find_draw_starts        (in_frame);

    /* Cut the frame where the variant says. If the variant does not cut, use the cut from the frame options, if they have one. */
    m_truncate_after_call = UINT64_MAX;

    if (in_variant_ptr != nullptr &&
        in_variant_ptr->truncates_after_draw)
    {
        find_truncation_call(in_frame,
                             in_variant_ptr->truncate_pass_key,
                             in_variant_ptr->truncate_draw_key);
    }
    else
    if (m_frame_execution.truncates_after_draw)
    {
        find_truncation_call(in_frame,
                             m_frame_execution.truncate_pass_key,
                             m_frame_execution.truncate_draw_key);
    }

    /* A draw that is left out needs no camera, so the calls that begin the cameras are those of the draws that are played. */
    if (m_recipe_applier_ptr->has_view_anchor_shift() )
    {
        result = find_view_anchor_calls(in_frame,
                                        out_error_ptr);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::read_back_buffer(std::vector<uint8_t>* out_pixel_u8_vec_ptr,
                                                                      FrameImage*           out_image_ptr)
{
    bool result = false;

    for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
    {
        if (executor_ptr->read_back_buffer(out_pixel_u8_vec_ptr,
                                           out_image_ptr) )
        {
            result = true;

            break;
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::read_modelview(const uint32_t&        in_thread_id,
                                                                    std::array<float, 16>* out_modelview_f32mat_ptr)
{
    bool result = m_modelview_keeper.get(in_thread_id,
                                         out_modelview_f32mat_ptr);

    for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
    {
        if (result)
        {
            break;
        }

        IEyeExecutor* const eye_executor_ptr = dynamic_cast<IEyeExecutor*>(executor_ptr);

        if (eye_executor_ptr != nullptr)
        {
            result = eye_executor_ptr->read_modelview(out_modelview_f32mat_ptr);

            if (result)
            {
                m_modelview_keeper.keep(in_thread_id,
                                       *out_modelview_f32mat_ptr);
            }
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::read_frame()
{
    bool has_boundary = false;
    bool has_ended    = false;

    m_gl_executor_ptr = nullptr;

    if (m_session_ptr                         != nullptr &&
        m_host_ptr->are_vertex_calls_needed() == false)
    {
        m_gl_executor_ptr = dynamic_cast<StereoGLCallExecutor*>(m_host_ptr->get_call_executor_ptr(Capture::APIDumpLoader::APIGroup::GL) );
    }

    m_frame_buffer.clear      ();
    m_vertex_span_reader.close();

    while (has_boundary == false &&
           has_ended    == false)
    {
        const Capture::APIDumpLoader::DumpedAPICall* call_ptr = nullptr;

        if (m_host_ptr->read_next_call(&call_ptr) == false)
        {
            has_ended = true;
        }
        else
        {
            const auto&                  chunk_source = m_host_ptr->get_chunk_source();
            const auto&                  call         = *call_ptr;
            Stereo::OpenGL::RecordedCall vertex_call;

            /* The reader opens no block unless spans are read. */
            const bool is_in_span = m_vertex_span_reader.read(call,
                                                              chunk_source,
                                                             &vertex_call);

            if (is_in_span)
            {
                const bool is_vertex = Stereo::OpenGL::GLRecordedCallPlayer::is_vertex(vertex_call.kind);

                m_session_ptr->process_block_call(call.thread_id,
                                                  is_vertex,
                                                  call.timestamp_qpc);
                m_frame_buffer.add_vertex_call   (vertex_call);
            }
            else
            {
                bool opens_block = false;

                analyze_call(call);

                m_frame_buffer.add_call(call,
                                        chunk_source);

                if (m_gl_executor_ptr != nullptr                               &&
                    call.func         == APIInterceptor::APIFUNCTION_GL_GLBEGIN)
                {
                    opens_block = m_session_ptr->can_count_block_vertices(call.thread_id);
                }

                m_vertex_span_reader.on_call(call,
                                             opens_block);

                has_boundary = Capture::APIDumpLoader::is_frame_boundary(call);
            }
        }
    }

    return has_boundary;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::read_next_call(const Capture::APIDumpLoader::DumpedAPICall** out_call_ptr_ptr)
{
    const bool result = m_host_ptr->read_next_call(out_call_ptr_ptr);

    if (result)
    {
        analyze_call(**out_call_ptr_ptr);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::read_pass_state(const Capture::APIDumpLoader::DumpedAPICall& in_call)
{
    bool result = true;

    if (in_call.func == APIInterceptor::APIFUNCTION_GL_GLBEGIN)
    {
        /* The device cannot be asked for a matrix inside the block, so the projection of its draw is read here. */
        const bool needs_projection = m_scene_depth_ptr->needs_projection();

        m_has_block_projection = false;

        if (needs_projection)
        {
            m_has_block_projection = read_projection(&m_block_projection_f32mat);
        }
    }
    else
    if (is_depth_replaced(in_call) )
    {
        /* What the pass drew stays in the depth buffer until then. */
        result = measure_pass_depth();
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::read_projection(std::array<float, 16>* out_projection_f32mat_ptr) const
{
    bool result = false;

    for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
    {
        IEyeExecutor* const eye_executor_ptr = dynamic_cast<IEyeExecutor*>(executor_ptr);

        if (eye_executor_ptr != nullptr)
        {
            if (eye_executor_ptr->read_projection(out_projection_f32mat_ptr) )
            {
                result = true;

                break;
            }
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::remove_eye_shift(const Analysis::APIDumpAnalysis::DrawInstance& in_draw,
                                                                      const Analysis::Recipe::Eye&                   in_eye)
{
    bool result = (m_view_anchor_call_index_set.count(in_draw.view_anchor_call_index) == 0);

    if (result == false)
    {
        /* The shifts of the two eyes undo each other, so the shift of the other eye in front of the view matrix takes this one off. */
        const auto other_eye = (in_eye == Analysis::Recipe::Eye::LEFT) ? Analysis::Recipe::Eye::RIGHT
                                                                       : Analysis::Recipe::Eye::LEFT;
        const DrawDepth depth     = m_current_anchor_depth;
        const auto      unshift   = Analysis::Recipe::RecipeApplier::make_eye_shift_matrix(other_eye,
                                                                                           depth.anchor_separation,
                                                                                           depth.anchor_distance);

        std::array<float, 16> previous_matrix = {};

        m_modelview_keeper.forget();

        for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
        {
            IEyeExecutor* const eye_executor_ptr = dynamic_cast<IEyeExecutor*>(executor_ptr);

            if (eye_executor_ptr != nullptr)
            {
                if (eye_executor_ptr->premultiply_view_matrix(unshift,
                                                             &previous_matrix) )
                {
                    m_saved_view_matrix_by_draw_call_map[in_draw.call_index] = previous_matrix;
                    result                                                   = true;

                    break;
                }
            }
        }

        if (result == false)
        {
            m_host_ptr->fail("The shift of the eye cannot be taken off a draw that the recipe holds at a fixed depth");
        }
    }

    return result;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::report_affected_draw(const Capture::APIDumpLoader::DumpedAPICall&     in_call,
                                                                          const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                          const Analysis::APIDumpAnalysis::DrawInstance&   in_draw)
{
    const bool needs_projection = m_scene_depth_ptr->needs_projection();

    if (needs_projection)
    {
        const auto            api_group         = Capture::APIDumpLoader::get_api_group(in_call.func);
        bool                  is_known          = false;
        std::array<float, 16> projection_f32mat = m_block_projection_f32mat;

        if (api_group == Capture::APIDumpLoader::APIGroup::D3D9)
        {
            /* The shaders have the projection, so it comes from the analysis. */
            is_known = find_draw_projection(in_frame,
                                            in_draw.call_index,
                                           &projection_f32mat);
        }
        else
        if (in_call.func == APIInterceptor::APIFUNCTION_GL_GLEND)
        {
            is_known = m_has_block_projection;
        }
        else
        {
            is_known = read_projection(&projection_f32mat);
        }

        if (is_known)
        {
            const auto* const viewport_ptr = get_pass_viewport_ptr(in_frame,
                                                                   in_draw);

            m_pass_picture.height = static_cast<uint32_t>( (std::max)(viewport_ptr->height,
                                                                         0.0f) );
            m_pass_picture.width  = static_cast<uint32_t>( (std::max)(viewport_ptr->width,
                                                                         0.0f) );
            m_pass_picture.x      = static_cast<uint32_t>( (std::max)(viewport_ptr->x,
                                                                         0.0f) );
            m_pass_picture.y      = static_cast<uint32_t>( (std::max)(viewport_ptr->y,
                                                                         0.0f) );

            m_scene_depth_ptr->on_affected_draw(projection_f32mat);
        }
    }
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::reset_session()
{
    const auto& edit_set = m_recipe_applier_ptr->get_shader_edit_set();

    m_session_ptr.reset();

    /* A recipe that lists the pixel shaders says with them how each draw is made, in any frame. */
    if (edit_set.pixel_shader_vec.empty() )
    {
        m_session_ptr.reset(new Analysis::APIDumpAnalysis::Frontends::AnalysisSession(false /* in_keeps_history */) );

        m_session_ptr->set_shader_position_matrices(edit_set.position_matrix_map);
    }
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::restore_view_matrix(const uint64_t& in_draw_call_index)
{
    const auto saved_iterator = m_saved_view_matrix_by_draw_call_map.find(in_draw_call_index);
    bool       result         = (saved_iterator == m_saved_view_matrix_by_draw_call_map.end() );

    if (result == false)
    {
        m_modelview_keeper.forget();

        for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
        {
            IEyeExecutor* const eye_executor_ptr = dynamic_cast<IEyeExecutor*>(executor_ptr);

            if (eye_executor_ptr != nullptr)
            {
                if (eye_executor_ptr->set_view_matrix(saved_iterator->second) )
                {
                    result = true;

                    break;
                }
            }
        }

        m_saved_view_matrix_by_draw_call_map.erase(saved_iterator);
    }

    return result;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::select_frame_mode(const uint32_t& in_n_frame)
{
    /* In the VARIANTS mode, the frames before the last one are played as in the TWICE mode, so that the back buffers the eyes carry
     * over are correct.
     */
    const bool is_variants_frame = (m_frame_execution.mode == FrameExecution::VARIANTS &&
                                    in_n_frame             == m_frame_execution.last_frame);

    m_frame_mode = (is_variants_frame) ? FrameExecution::VARIANTS
                                       : ( (m_frame_execution.mode == FrameExecution::VARIANTS) ? FrameExecution::TWICE
                                                                                                : m_frame_execution.mode);
    m_variant_ptr = nullptr;

    /* Read the separation once per frame, so that both eyes of a frame use the same distance. A change takes effect from the next
     * frame.
     */
    m_frame_eye_separation = m_eye_separation;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::set_executors_eye(const Analysis::Recipe::Eye& in_eye)
{
    for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
    {
        IEyeExecutor* const eye_executor_ptr = dynamic_cast<IEyeExecutor*>(executor_ptr);

        if (eye_executor_ptr != nullptr)
        {
            eye_executor_ptr->set_eye(in_eye);
        }
    }
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::set_executors_n_executions(const uint32_t& in_n_executions)
{
    for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
    {
        IEyeExecutor* const eye_executor_ptr = dynamic_cast<IEyeExecutor*>(executor_ptr);

        if (eye_executor_ptr != nullptr)
        {
            eye_executor_ptr->set_n_executions(in_n_executions);
        }
    }
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::set_depth_strength(const float& in_depth_strength)
{
    m_depth_strength = in_depth_strength;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::set_eye_separation(const float& in_eye_separation)
{
    m_eye_separation = in_eye_separation;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::set_frame_execution(const FrameExecutionOptions& in_options)
{
    m_frame_execution = in_options;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::set_hurry(const HurriedFrameSelector* in_hurry_ptr)
{
    m_hurry_ptr = in_hurry_ptr;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::set_image_sink(IFrameImageSink* in_sink_ptr)
{
    m_image_sink_ptr = in_sink_ptr;
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::set_recipe(const Analysis::Recipe::Recipe& in_recipe)
{
    m_recipe_applier_ptr.reset(new Analysis::Recipe::RecipeApplier(in_recipe) );
    m_rewriter_ptr.reset      (new FrameRewriter                  (*m_recipe_applier_ptr) );

    const auto execute_call_func = [this](const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                          const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source)
    {
        return m_host_ptr->execute_call(in_call,
                                        in_chunk_source);
    };

    m_matrix_binder_ptr.reset (new EyeMatrixBinder (*m_rewriter_ptr,
                                                    execute_call_func) );
    m_scene_depth_ptr.reset   (new ReplaySceneDepth(*m_recipe_applier_ptr) );

    reset_session();
}

void Stereo::Replay::EngineDLL::StereoFrameExecutor::set_slice_skipper(const SliceSkipper* in_slice_skipper_ptr)
{
    m_slice_skipper_ptr = in_slice_skipper_ptr;
}

bool Stereo::Replay::EngineDLL::StereoFrameExecutor::write_back_buffer(const std::vector<uint8_t>& in_pixel_u8_vec)
{
    bool result = false;

    for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
    {
        if (executor_ptr->write_back_buffer(in_pixel_u8_vec) )
        {
            result = true;

            break;
        }
    }

    return result;
}

size_t Stereo::Replay::EngineDLL::StereoFrameExecutor::find_call_begin(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                       const size_t&                                    in_n_draw)
{
    const uint64_t call_index = in_frame.draw_instance_vec.at(in_n_draw).call_index;
    size_t         result     = in_n_draw;

    while (result                                                   >  0 &&
           in_frame.draw_instance_vec.at(result - 1).call_index == call_index)
    {
        result--;
    }

    return result;
}

size_t Stereo::Replay::EngineDLL::StereoFrameExecutor::find_call_end(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                     const size_t&                                    in_n_first_draw)
{
    const uint64_t call_index = in_frame.draw_instance_vec.at(in_n_first_draw).call_index;
    size_t         result     = in_n_first_draw + 1;

    while (result                                           <  in_frame.draw_instance_vec.size() &&
           in_frame.draw_instance_vec.at(result).call_index == call_index)
    {
        result++;
    }

    return result;
}
