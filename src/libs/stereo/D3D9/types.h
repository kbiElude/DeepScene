/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_TYPES_H
#define STEREO_D3D9_TYPES_H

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
    }
}

#endif /* STEREO_D3D9_TYPES_H */
