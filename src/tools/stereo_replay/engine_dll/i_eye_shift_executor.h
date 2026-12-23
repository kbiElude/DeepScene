/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_I_EYE_SHIFT_EXECUTOR_H
#define STEREO_REPLAY_ENGINEDLL_I_EYE_SHIFT_EXECUTOR_H

#include "stereo/core/types.h"

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* An executor of the calls of one API whose vertex shaders move the draws for an eye. */
            class IEyeShiftExecutor
            {
            public:
                virtual ~IEyeShiftExecutor() = default;

                /* The shift of the draws that follow. None at first. */
                virtual void set_eye_shift(const Core::EyeShift& in_eye_shift) = 0;
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_I_EYE_SHIFT_EXECUTOR_H */
