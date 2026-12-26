/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_TYPES_H
#define STEREO_D3D9_TYPES_H

#include "analysis/recipe/types.h"

namespace Stereo
{
    namespace D3D9
    {
        /* What D3D9EyeCallDispatcher does about a call of an application. */
        enum class EyeCallKind
        {
            CREATION,  /* follow_call(), after the call was made                       */
            PREPARED,  /* prepare_call(), before the call is made                      */
            REPEATED,  /* repeat_call(), in place of the call                          */
            SETTING,   /* follow_call(); a device does not refuse such a call          */
            UNRELATED  /* nothing: the call has nothing to do with the eyes            */
        };

        /* Names one of the copies that a render target or depth buffer of an application can have: one for each eye, at the size that the application gave it and at that of the enlarged
         * picture. The one that a new object names is the application's own.
         */
        struct TargetCopyId
        {
            Analysis::Recipe::Eye            eye             = Analysis::Recipe::Eye::LEFT;
            Analysis::Recipe::ResolutionMode resolution_mode = Analysis::Recipe::ResolutionMode::FIXED; /* FOLLOWS_PICTURE: the larger one */

            bool is_of_application() const
            {
                return (eye             == Analysis::Recipe::Eye::LEFT              &&
                        resolution_mode == Analysis::Recipe::ResolutionMode::FIXED);
            }

            bool operator==(const TargetCopyId& in_other) const
            {
                return (eye             == in_other.eye              &&
                        resolution_mode == in_other.resolution_mode);
            }
        };
    }
}

#endif /* STEREO_D3D9_TYPES_H */
