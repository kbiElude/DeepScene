/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_OPENGL_TYPES_H
#define STEREO_OPENGL_TYPES_H

#include <array>
#include <Windows.h>
#include <GL/gl.h>
#include <stdint.h>

namespace Stereo
{
    namespace OpenGL
    {
        /* The OpenGL functions that the render target code calls. The caller says which they are: the converter gives those of the driver,
         * past its own hooks, and the replay gives its own.
         */
        struct GLRenderTargetFunctions
        {
            typedef void      (APIENTRY* BindFramebufferFunc)        (GLenum in_target, GLuint in_framebuffer);
            typedef void      (APIENTRY* BindRenderbufferFunc)       (GLenum in_target, GLuint in_renderbuffer);
            typedef void      (APIENTRY* BlitFramebufferFunc)        (GLint in_source_x0, GLint in_source_y0, GLint in_source_x1, GLint in_source_y1,
                                                                      GLint in_destination_x0, GLint in_destination_y0, GLint in_destination_x1,
                                                                      GLint in_destination_y1, GLbitfield in_mask, GLenum in_filter);
            typedef GLenum    (APIENTRY* CheckFramebufferStatusFunc) (GLenum in_target);
            typedef void      (APIENTRY* DeleteFramebuffersFunc)     (GLsizei in_n, const GLuint* in_framebuffer_ptr);
            typedef void      (APIENTRY* DeleteRenderbuffersFunc)    (GLsizei in_n, const GLuint* in_renderbuffer_ptr);
            typedef void      (APIENTRY* DisableFunc)                (GLenum in_capability);
            typedef void      (APIENTRY* EnableFunc)                 (GLenum in_capability);
            typedef void      (APIENTRY* FramebufferRenderbufferFunc)(GLenum in_target, GLenum in_attachment, GLenum in_renderbuffer_target,
                                                                      GLuint in_renderbuffer);
            typedef void      (APIENTRY* GenFramebuffersFunc)        (GLsizei in_n, GLuint* out_framebuffer_ptr);
            typedef void      (APIENTRY* GenRenderbuffersFunc)       (GLsizei in_n, GLuint* out_renderbuffer_ptr);
            typedef void      (APIENTRY* GetIntegervFunc)            (GLenum in_name, GLint* out_value_ptr);
            typedef GLboolean (APIENTRY* IsEnabledFunc)              (GLenum in_capability);
            typedef void      (APIENTRY* PixelStoreiFunc)            (GLenum in_name, GLint in_value);
            typedef void      (APIENTRY* ReadPixelsFunc)             (GLint in_x, GLint in_y, GLsizei in_width, GLsizei in_height, GLenum in_format,
                                                                      GLenum in_type, void* out_pixels_ptr);
            typedef void      (APIENTRY* RenderbufferStorageFunc)    (GLenum in_target, GLenum in_internal_format, GLsizei in_width, GLsizei in_height);

            BindFramebufferFunc         bind_framebuffer_func_ptr         = nullptr;
            BindRenderbufferFunc        bind_renderbuffer_func_ptr        = nullptr;
            BlitFramebufferFunc         blit_framebuffer_func_ptr         = nullptr; /* optional: without it there is no small copy of the depth */
            CheckFramebufferStatusFunc  check_framebuffer_status_func_ptr = nullptr;
            DeleteFramebuffersFunc      delete_framebuffers_func_ptr      = nullptr;
            DeleteRenderbuffersFunc     delete_renderbuffers_func_ptr     = nullptr;
            DisableFunc                 disable_func_ptr                  = nullptr;
            EnableFunc                  enable_func_ptr                   = nullptr;
            FramebufferRenderbufferFunc framebuffer_renderbuffer_func_ptr = nullptr;
            GenFramebuffersFunc         gen_framebuffers_func_ptr         = nullptr;
            GenRenderbuffersFunc        gen_renderbuffers_func_ptr        = nullptr;
            GetIntegervFunc             get_integerv_func_ptr             = nullptr;
            IsEnabledFunc               is_enabled_func_ptr               = nullptr;
            PixelStoreiFunc             pixel_storei_func_ptr             = nullptr;
            ReadPixelsFunc              read_pixels_func_ptr              = nullptr;
            RenderbufferStorageFunc     renderbuffer_storage_func_ptr     = nullptr;
        };

        /* A framebuffer with a color and a depth-stencil renderbuffer of its own; 0: not made. */
        struct GLRenderTarget
        {
            uint32_t color_renderbuffer = 0;
            uint32_t depth_renderbuffer = 0;
            uint32_t framebuffer        = 0;
        };

        /* The OpenGL functions that make a RecordedCall again. The caller says which they are, as for GLRenderTargetFunctions. */
        struct GLVertexFunctions
        {
            typedef void (APIENTRY* Color3fFunc)   (GLfloat in_red, GLfloat in_green, GLfloat in_blue);
            typedef void (APIENTRY* Color4fFunc)   (GLfloat in_red, GLfloat in_green, GLfloat in_blue, GLfloat in_alpha);
            typedef void (APIENTRY* Normal3fFunc)  (GLfloat in_x, GLfloat in_y, GLfloat in_z);
            typedef void (APIENTRY* TexCoord2fFunc)(GLfloat in_s, GLfloat in_t);
            typedef void (APIENTRY* Vertex2fFunc)  (GLfloat in_x, GLfloat in_y);
            typedef void (APIENTRY* Vertex3fFunc)  (GLfloat in_x, GLfloat in_y, GLfloat in_z);

            Color3fFunc    color3f_func_ptr     = nullptr;
            Color4fFunc    color4f_func_ptr     = nullptr;
            Normal3fFunc   normal3f_func_ptr    = nullptr;
            TexCoord2fFunc tex_coord2f_func_ptr = nullptr;
            Vertex2fFunc   vertex2f_func_ptr    = nullptr;
            Vertex3fFunc   vertex3f_func_ptr    = nullptr;
        };

        /* What a call that is recorded sets for the vertices of a block (see GLRecordedCallPlayer). */
        enum class RecordedCallKind
        {
            COLOR3,
            COLOR4,
            NORMAL3,
            TEXCOORD2,
            VERTEX2,
            VERTEX3
        };

        /* A call between glBegin and glEnd, kept to be made again for each eye. */
        struct RecordedCall
        {
            RecordedCallKind     kind           = RecordedCallKind::COLOR3;
            std::array<float, 4> value_fp32vec4 = {};
        };

        /* What a function that can be recorded sets: the kind, how many numbers, and whether it gives them in memory (the functions that end in v). */
        struct RecordedCallLayout
        {
            bool             is_vector = false;
            RecordedCallKind kind      = RecordedCallKind::COLOR3;
            uint32_t         n_values  = 0;
        };
    }
}

#endif /* STEREO_OPENGL_TYPES_H */
