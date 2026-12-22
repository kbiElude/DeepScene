/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_OPENGL_GL_RECORDED_CALL_PLAYER_H
#define STEREO_OPENGL_GL_RECORDED_CALL_PLAYER_H

#include "common/types.h"
#include "stereo/OpenGL/types.h"
#include <stddef.h>

namespace Stereo
{
    namespace OpenGL
    {
        /* Says which calls between glBegin and glEnd can be kept as a RecordedCall, and makes the kept calls again. The live converter and the replay
         * use it, each with its own functions.
         */
        class GLRecordedCallPlayer
        {
        public:
            /* Says what a call sets, if it is a call that can be kept. */
            static bool find_layout(const APIInterceptor::APIFunction& in_function,
                                    RecordedCallLayout*                out_layout_ptr);

            /* Whether the kind of call gives a vertex (the others set an attribute of the vertices that follow). */
            static bool is_vertex(const RecordedCallKind& in_kind);

            /* Makes the calls in their order. A context must be current, and every function must be set. */
            static void play(const GLVertexFunctions& in_functions,
                             const RecordedCall*      in_calls_ptr,
                             const size_t&            in_n_calls);
        };
    }
}

#endif /* STEREO_OPENGL_GL_RECORDED_CALL_PLAYER_H */
