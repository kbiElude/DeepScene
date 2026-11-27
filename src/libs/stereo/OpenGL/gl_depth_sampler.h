/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_OPENGL_GL_DEPTH_SAMPLER_H
#define STEREO_OPENGL_GL_DEPTH_SAMPLER_H

#include "stereo/core/types.h"
#include "stereo/OpenGL/types.h"
#include <stdint.h>

namespace Stereo
{
    namespace OpenGL
    {
        /* Holds a small copy of a depth buffer, made on the graphics card, for measuring how deep a scene is. The live converter and the
         * replay use it, so that both measure the same pixels. Calls are made with the context of the target current, and leave the
         * framebuffer binding changed (see GLRenderTargetOperations).
         */
        class GLDepthSampler
        {
        public:
            GLDepthSampler();

            /* Makes the small target for a picture of the size of in_picture, with a color buffer of in_color_internal_format. Returns false
             * if it cannot be made, among other reasons because there is no blit function.
             */
            bool ensure(const GLRenderTargetFunctions& in_functions,
                        const uint32_t&                in_color_internal_format,
                        const Stereo::Core::PixelRect& in_picture);

            /* The size of the small copy; 0 if there is none. */
            uint32_t get_height() const;
            uint32_t get_width () const;

            /* The size of the small copy of a picture: at most 320 pixels wide, and as many rows as keep the shape (at least one). */
            static Stereo::Core::PixelRect get_sample_rect(const Stereo::Core::PixelRect& in_picture);

            bool is_ready() const;

            /* Reads the copy made by sample() (see GLRenderTargetOperations::read_depth()). */
            void read(const GLRenderTargetFunctions& in_functions,
                      float*                         out_depth_ptr);

            void release(const GLRenderTargetFunctions& in_functions);

            /* Copies the depth of the picture, a rectangle of the source framebuffer, to the small copy. */
            void sample(const GLRenderTargetFunctions& in_functions,
                        const uint32_t&                in_source_framebuffer,
                        const Stereo::Core::PixelRect& in_picture);

        private:
            bool                    m_is_ready;
            Stereo::Core::PixelRect m_sample_rect;
            GLRenderTarget          m_target;
        };
    }
}

#endif /* STEREO_OPENGL_GL_DEPTH_SAMPLER_H */
