/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_I_BOTH_EYES_EXECUTOR_H
#define STEREO_REPLAY_ENGINEDLL_I_BOTH_EYES_EXECUTOR_H

#include "analysis/recipe/types.h"
#include "stereo/core/types.h"

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* An executor of the calls of one API that can make the pictures of both eyes in one execution of a frame, by making each draw for both. The frames of the
             * other executors are executed once for each eye.
             */
            class IBothEyesExecutor
            {
            public:
                virtual ~IBothEyesExecutor() = default;

                /* Whether it does so with the recipe that is used. The other functions have an effect only then. */
                virtual bool makes_both_eyes() const = 0;

                /* Whether the depth of the pass being made is that of draws that write none (see Core::DepthRange::is_depth_unwritten). */
                virtual bool is_measured_depth_unwritten() const = 0;

                /* To be called before the calls of each frame. Where the eyes are, in the units of the camera of the application; a separation of 0: both in one place. */
                virtual void begin_frame(const float& in_eye_separation,
                                         const float& in_convergence_distance) = 0;

                /* The eye whose picture read_back_buffer() gives. The left one at first. */
                virtual void set_shown_eye(const Analysis::Recipe::Eye& in_eye) = 0;

                /* Whether a draw of the scene was made since the function was called last. If so, gives the projection of the last one and the part of its targets that it was made
                 * in, for measuring the depth.
                 */
                virtual bool take_scene_draw(Analysis::APIDumpAnalysis::DrawProjection* out_projection_ptr,
                                             Core::PixelRect*                           out_picture_ptr) = 0;
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_I_BOTH_EYES_EXECUTOR_H */
