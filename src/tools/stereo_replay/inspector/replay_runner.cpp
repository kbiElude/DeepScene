/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "replay_runner.h"
#include "crash_breadcrumb.h"
#include "last_frame_pauser.h"
#include "tools/stereo_replay/engine_dll/entrypoints.h"
#include <chrono>
#include <stdio.h>
#include <thread>

const Stereo::Replay::Inspector::ReplayWay Stereo::Replay::Inspector::REPLAY_WAY_ARRAY[] =
{
    {Stereo::Replay::EngineDLL::FrameExecution::DIRECT, "as they are",                       false, false},
    {Stereo::Replay::EngineDLL::FrameExecution::DIRECT, "as they are, again",                false, false},
    {Stereo::Replay::EngineDLL::FrameExecution::TWICE,  "twice",                             false, false},
    {Stereo::Replay::EngineDLL::FrameExecution::TWICE,  "twice, the state put back between", true,  false},
    {Stereo::Replay::EngineDLL::FrameExecution::TWICE,  "twice, for the eyes of the recipe", true,  true},
    {Stereo::Replay::EngineDLL::FrameExecution::VARIANTS, "the last frame once for each variant", true, true}
};

/* Returns the way of replaying that the name stands for (see print_usage), or nullptr. */
const Stereo::Replay::Inspector::ReplayWay* Stereo::Replay::Inspector::get_replay_way_ptr(const std::string& in_way_name)
{
    const ReplayWay* result_ptr = nullptr;

    if (in_way_name == "again")
    {
        result_ptr = &REPLAY_WAY_ARRAY[1];
    }
    else
    if (in_way_name == "twice")
    {
        result_ptr = &REPLAY_WAY_ARRAY[2];
    }
    else
    if (in_way_name == "restore")
    {
        result_ptr = &REPLAY_WAY_ARRAY[3];
    }
    else
    if (in_way_name == "recipe")
    {
        result_ptr = &REPLAY_WAY_ARRAY[4];
    }

    return result_ptr;
}

/* Replays the frames of the options one way, and keeps what the sink is given. */
bool Stereo::Replay::Inspector::replay_to_frame(const Stereo::Replay::Inspector::Options& in_options,
                                                const uint32_t&                                    in_frame_index,
                                                Stereo::Replay::Inspector::FrameHashSink* out_sink_ptr,
                                                std::string*                                       out_error_ptr)
{
    const bool                                  has_deps_file = (in_options.deps_filename.empty  () == false);
    const bool                                  uses_recipe   = (in_options.recipe_filename.empty() == false);
    Stereo::Replay::Inspector::Options options                = in_options;

    options.first_frame = in_frame_index;
    options.last_frame  = in_frame_index;

    /* With history, every frame before the requested one is replayed with the recipe, without taking images. This is what makes what the eyes
     * carry over from frame to frame correct. The dependencies let the replay skip what nothing later reads, which makes it fast.
     */
    /* Where a depth strength puts the eyes depends on every frame before, too. */
    if (in_options.has_history           ||
        in_options.depth_strength > 0.0f ||
        has_deps_file)
    {
        options.first_frame = 0;

        out_sink_ptr->set_frames_to_keep({in_frame_index});
    }

    return run_variant(options,
                       REPLAY_WAY_ARRAY[(uses_recipe) ? 4 : 0],
                       out_sink_ptr,
                       out_error_ptr);
}

bool Stereo::Replay::Inspector::replay_to_frames(const Stereo::Replay::Inspector::Options& in_options,
                                                 const std::vector<uint32_t>&              in_frame_vec,
                                                 Stereo::Replay::Inspector::FrameHashSink* out_sink_ptr,
                                                 std::string*                              out_error_ptr)
{
    const bool                         uses_recipe = (in_options.recipe_filename.empty() == false);
    Stereo::Replay::Inspector::Options options     = in_options;

    options.first_frame = 0;
    options.last_frame  = in_frame_vec.back();

    out_sink_ptr->set_frames_to_keep(std::set<uint32_t>(in_frame_vec.begin(),
                                                        in_frame_vec.end  () ) );

    return run_variant(options,
                       REPLAY_WAY_ARRAY[(uses_recipe) ? 4 : 0],
                       out_sink_ptr,
                       out_error_ptr);
}

bool Stereo::Replay::Inspector::replay_variants_to_frame(const Stereo::Replay::Inspector::Options&                                in_options,
                                                         const uint32_t&                                                in_frame_index,
                                                         const std::vector<Stereo::Replay::EngineDLL::FrameVariant>&    in_variant_vec,
                                                         std::vector<Utils::Images::Image>*                             out_image_vec_ptr,
                                                         std::string*                                                   out_error_ptr)
{
    Stereo::Replay::Inspector::Options                options = in_options;
    bool                                              result  = false;
    Stereo::Replay::Inspector::FrameHashSink sink(true); /* in_keeps_images */

    /* The frames before the requested one are replayed with the recipe, and the dependencies let the replay skip what nothing later reads, as
     * replay_to_frame() does when it has them. Only the last frame is played as variants.
     */
    options.first_frame       = 0;
    options.frame_variant_vec = in_variant_vec;
    options.last_frame        = in_frame_index;

    sink.set_frames_to_keep({in_frame_index});

    if (run_variant(options,
                    REPLAY_WAY_ARRAY[5],
                   &sink,
                    out_error_ptr) )
    {
        out_image_vec_ptr->clear();

        for (uint32_t n_variant = 0;
                      n_variant < in_variant_vec.size();
                    ++n_variant)
        {
            out_image_vec_ptr->push_back(sink.get_image({in_frame_index,
                                                         n_variant}) );
        }

        result = true;
    }

    return result;
}

bool Stereo::Replay::Inspector::run_variant(const Stereo::Replay::Inspector::Options& in_options,
                                            const ReplayWay&                                   in_replay_way,
                                            Stereo::Replay::Inspector::FrameHashSink* out_sink_ptr,
                                            std::string*                                       out_error_ptr,
                                            ::Replay::ReplayEngineDLL::ICallInterceptor*       in_interceptor_ptr)
{
    constexpr auto POLL_INTERVAL = std::chrono::milliseconds(2);

    Stereo::Replay::EngineDLL::FrameExecutionOptions execution_options;
    bool                                             result            = false;

    auto* const engine_ptr = Stereo::Replay::EngineDLL::aiCreateReplayEngine();

    execution_options.first_frame    = in_options.first_frame;
    execution_options.last_frame     = in_options.last_frame;
    execution_options.mode           = in_replay_way.mode;
    execution_options.restores_state = in_replay_way.restores_state;

    execution_options.truncate_draw_key    = in_options.truncate_draw_key;
    execution_options.truncate_pass_key    = in_options.truncate_pass_key;
    execution_options.truncates_after_draw = in_options.has_truncation;
    execution_options.variant_vec          = in_options.frame_variant_vec;

    {
        auto* const                                      controller_ptr = engine_ptr->get_playback_controller_ptr();
        Stereo::Replay::Inspector::LastFramePauser observer             (controller_ptr,
                                                                   in_options.last_frame);
        Stereo::Replay::Inspector::CrashBreadcrumb breadcrumb(in_options.breadcrumb_filename);

        engine_ptr->add_replay_observer (&observer);

        /* If the options ask for it, the call that is being made is written to a file, so that after a crash the file shows the last call. */
        if (breadcrumb.is_open() )
        {
            engine_ptr->add_call_interceptor(&breadcrumb);
        }

        if (in_interceptor_ptr != nullptr)
        {
            engine_ptr->add_call_interceptor(in_interceptor_ptr);
        }

        engine_ptr->set_frame_execution (execution_options);
        engine_ptr->set_frame_image_sink(out_sink_ptr);

        if (in_replay_way.uses_recipe)
        {
            engine_ptr->set_picture_scale                                (in_options.picture_scale);
            engine_ptr->set_recipe                                       (in_options.recipe);
            engine_ptr->get_playback_controller_ptr()->set_depth_strength(in_options.depth_strength);
            engine_ptr->get_playback_controller_ptr()->set_eye_separation(in_options.eye_separation);
        }

        if (engine_ptr->load(in_options.workload_filename.c_str(),
                             out_error_ptr)                         == false)
        {
            goto end;
        }

        const bool has_deps_file = (in_options.deps_filename.empty() == false);

        if (has_deps_file)
        {
            const bool is_deps_set = engine_ptr->set_dependencies_file(in_options.deps_filename.c_str(),
                                                                       out_error_ptr);

            if (is_deps_set == false)
            {
                goto end;
            }
        }

        controller_ptr->set_speed(0.0);

        /* Going straight to the last frame is a seek. A seek skips what the dependencies say nothing after it reads. */
        if (has_deps_file          == false &&
            in_options.has_history == false)
        {
            controller_ptr->play();
        }
        else
        {
            controller_ptr->play_to_frame(in_options.last_frame);
        }

        while (true)
        {
            const auto status = controller_ptr->get_status();

            if (status.state == Stereo::Replay::EngineDLL::PlaybackState::FAILED)
            {
                *out_error_ptr = status.error_message;

                break;
            }

            if (status.state == Stereo::Replay::EngineDLL::PlaybackState::FINISHED ||
                status.state == Stereo::Replay::EngineDLL::PlaybackState::PAUSED)
            {
                result = true;

                break;
            }

            std::this_thread::sleep_for(POLL_INTERVAL);
        }

        if (in_interceptor_ptr != nullptr)
        {
            engine_ptr->remove_call_interceptor(in_interceptor_ptr);
        }

        if (breadcrumb.is_open() )
        {
            engine_ptr->remove_call_interceptor(&breadcrumb);
        }

        engine_ptr->remove_replay_observer(&observer);
    }

end:
    Stereo::Replay::EngineDLL::aiDestroyReplayEngine(engine_ptr);

    return result;
}

bool Stereo::Replay::Inspector::run_variants(const Stereo::Replay::Inspector::Options&                                       in_options,
                                             const std::vector<const Stereo::Replay::Inspector::ReplayWay*>& in_replay_way_ptr_vec,
                                             std::vector<Stereo::Replay::Inspector::FrameHashSink>*                 out_sink_vec_ptr,
                                             std::string*                                                           out_error_ptr)
{
    struct Run
    {
        std::string error;
        bool        is_ok   = false;
        double      seconds = 0.0;
    };

    const size_t     n_variants = in_replay_way_ptr_vec.size();
    std::vector<Run> run_vec(n_variants);
    bool             result     = true;

    out_sink_vec_ptr->clear();
    out_sink_vec_ptr->reserve(in_replay_way_ptr_vec.size() );

    for (size_t n_variant = 0;
                n_variant < in_replay_way_ptr_vec.size();
              ++n_variant)
    {
        out_sink_vec_ptr->emplace_back(false); /* in_keeps_images */
    }

    const auto run_func = [&](const size_t& in_n_variant)
    {
        const auto start_time = std::chrono::steady_clock::now();
        Run&       run        = run_vec.at                    (in_n_variant);

        run.is_ok   = run_variant                  (in_options,
                                                    *in_replay_way_ptr_vec.at(in_n_variant),
                                                    &out_sink_vec_ptr->at (in_n_variant),
                                                    &run.error);
        run.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time).count();
    };
    const auto print_func = [&](const size_t& in_n_variant)
    {
        fprintf(stdout,
                "%-34s %zu images in %.1f s\n",
                in_replay_way_ptr_vec.at(in_n_variant)->name_ptr,
                out_sink_vec_ptr->at (in_n_variant).get_hash_map().size(),
                run_vec.at           (in_n_variant).seconds);
        fflush(stdout);
    };

    if (in_options.is_parallel)
    {
        std::vector<std::thread> thread_vec;

        for (size_t n_variant = 0;
                    n_variant < in_replay_way_ptr_vec.size();
                  ++n_variant)
        {
            thread_vec.emplace_back(run_func,
                                    n_variant);
        }

        for (auto& thread : thread_vec)
        {
            thread.join();
        }
    }

    for (size_t n_variant = 0;
                n_variant < n_variants && result;
              ++n_variant)
    {
        if (in_options.is_parallel == false)
        {
            run_func(n_variant);
        }

        if (run_vec.at(n_variant).is_ok == false)
        {
            *out_error_ptr = std::string("Replaying the frames ")       +
                             in_replay_way_ptr_vec.at(n_variant)->name_ptr +
                             " failed: "                                +
                             run_vec.at(n_variant).error;

            result = false;
        }
        else
        {
            print_func(n_variant);
        }
    }

    return result;
}
