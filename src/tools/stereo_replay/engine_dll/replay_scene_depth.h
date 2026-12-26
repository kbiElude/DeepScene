/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_REPLAY_SCENE_DEPTH_H
#define STEREO_REPLAY_ENGINEDLL_REPLAY_SCENE_DEPTH_H

#include "analysis/recipe/recipe_applier.h"
#include "stereo/core/pass_depth_measurer.h"
#include "stereo/core/scene_depth_tracker.h"
#include "types.h"
#include <memory>
#include <stddef.h>
#include <stdint.h>

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* Where live playback would have the eyes at each frame of a replay, for a depth strength: the live converter's own
             * SceneDepthTracker and PassDepthMeasurer, fed with the frames of the workload. As live, a measured depth belongs to the frame
             * before the one that ends, a frame is drawn with what the frames before it said, and the eyes ease by the time that the dumped
             * process took between its frames.
             *
             * Not thread-safe.
             */
            class ReplaySceneDepth
            {
            public:
                /* The applier must outlive the object. */
                explicit ReplaySceneDepth(const Analysis::Recipe::RecipeApplier& in_applier);

                /* See PassDepthMeasurer::add_result_now(). */
                void add_pass_depths(const float*  in_depth_ptr,
                                     const size_t& in_n_depths,
                                     const bool&   in_is_depth_unwritten);

                /* See PassDepthMeasurer::end_pass(). */
                bool end_pass();

                /* Where the eyes are for the draw last told with on_draw(). */
                DrawDepth get_draw_depth() const;

                /* See PassDepthMeasurer::needs_projection(). */
                bool needs_projection() const;

                /* See PassDepthMeasurer::on_affected_draw(). */
                void on_affected_draw(const std::array<float, 16>& in_projection_f32mat);

                /* Reports the signature of the draw that follows, whose convergence distance holds while no scene has one. */
                void on_draw(const uint64_t& in_signature_key);

                /* Reports a completed frame: its shape and the time stamp of the call that presented it, in ticks of in_qpc_frequency. */
                void on_frame_ended(const uint64_t& in_shape_key,
                                    const uint64_t& in_timestamp_qpc,
                                    const uint64_t& in_qpc_frequency);

                /* Forgets all frames, as at the start of a program. The depth strength stays. */
                void reset();

                void set_depth_strength(const float& in_depth_strength);

            private:
                const Analysis::Recipe::RecipeApplier&           m_applier;
                float                                            m_depth_strength;
                uint64_t                                         m_last_timestamp_qpc; /* of the frame before; 0: none */
                std::unique_ptr<Stereo::Core::PassDepthMeasurer> m_measurer_ptr;
                std::unique_ptr<Stereo::Core::SceneDepthTracker> m_tracker_ptr;
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_REPLAY_SCENE_DEPTH_H */
