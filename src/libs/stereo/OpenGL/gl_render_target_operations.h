/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_OPENGL_GL_RENDER_TARGET_OPERATIONS_H
#define STEREO_OPENGL_GL_RENDER_TARGET_OPERATIONS_H

#include "stereo/core/types.h"
#include "stereo/OpenGL/types.h"
#include <stdint.h>

namespace Stereo
{
    namespace OpenGL
    {
        /* Makes, copies between, reads and releases render targets (see GLRenderTarget). Each call is made with the context current. None
         * puts back the framebuffer binding it changes: the caller binds what it needs next.
         */
        class GLRenderTargetOperations
        {
        public:
            /* Copies a rectangle of the source framebuffer (colors or depth per in_mask) to the whole of an area of the given size of the
             * destination, scaled, with nearest sampling. The scissor test is off for the copy and then as it was.
             */
            static void blit(const GLRenderTargetFunctions& in_functions,
                             const uint32_t&                in_source_framebuffer,
                             const Stereo::Core::PixelRect& in_source,
                             const uint32_t&                in_destination_framebuffer,
                             const uint32_t&                in_destination_width,
                             const uint32_t&                in_destination_height,
                             const GLbitfield&              in_mask);

            /* Fills out_target_ptr, which holds what could be made even on failure (see release_target()). Returns false if the framebuffer
             * is not complete. The new framebuffer is left bound.
             */
            static bool make_target(const GLRenderTargetFunctions& in_functions,
                                    const uint32_t&                in_color_internal_format,
                                    const uint32_t&                in_width,
                                    const uint32_t&                in_height,
                                    GLRenderTarget*                out_target_ptr);

            /* Reads depths (0 near, 1 far), rows bottom up, from the framebuffer bound for reading to out_depth_ptr (null: the start of the
             * bound pixel-pack buffer). The pack alignment is put back.
             */
            static void read_depth(const GLRenderTargetFunctions& in_functions,
                                   const uint32_t&                in_x,
                                   const uint32_t&                in_y,
                                   const uint32_t&                in_width,
                                   const uint32_t&                in_height,
                                   float*                         out_depth_ptr);

            static void release_target(const GLRenderTargetFunctions& in_functions,
                                       GLRenderTarget*                inout_target_ptr);
        };
    }
}

#endif /* STEREO_OPENGL_GL_RENDER_TARGET_OPERATIONS_H */
