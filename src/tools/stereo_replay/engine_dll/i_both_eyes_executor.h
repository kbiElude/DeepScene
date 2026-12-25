/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_I_BOTH_EYES_EXECUTOR_H
#define STEREO_REPLAY_ENGINEDLL_I_BOTH_EYES_EXECUTOR_H

#include "analysis/recipe/types.h"
#include "stereo/core/types.h"
#include <array>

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

                /* The shifts of the draws that follow, for the left and the right eye. None at first. */
                virtual void set_eye_shifts(const std::array<Core::EyeShift, 2>& in_eye_shift_array) = 0;

                /* The eye whose picture read_back_buffer() gives. The left one at first. */
                virtual void set_shown_eye(const Analysis::Recipe::Eye& in_eye) = 0;
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_I_BOTH_EYES_EXECUTOR_H */
