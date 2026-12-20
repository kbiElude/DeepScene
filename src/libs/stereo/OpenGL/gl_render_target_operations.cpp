/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/OpenGL/gl_render_target_operations.h"

void Stereo::OpenGL::GLRenderTargetOperations::blit(const GLRenderTargetFunctions& in_functions,
                                                    const uint32_t&                in_source_framebuffer,
                                                    const Stereo::Core::PixelRect& in_source,
                                                    const uint32_t&                in_destination_framebuffer,
                                                    const uint32_t&                in_destination_width,
                                                    const uint32_t&                in_destination_height,
                                                    const GLbitfield&              in_mask)
{
    constexpr GLenum DRAW_FRAMEBUFFER = 0x8CA9;
    constexpr GLenum READ_FRAMEBUFFER = 0x8CA8;
    constexpr GLenum SCISSOR_TEST     = 0x0C11;

    /* With the scissor test on, a blit is clipped to the scissor box, which the application has set for its own drawing. */
    const bool is_scissor_on = (in_functions.is_enabled_func_ptr(SCISSOR_TEST) != GL_FALSE);

    if (is_scissor_on)
    {
        in_functions.disable_func_ptr(SCISSOR_TEST);
    }

    in_functions.bind_framebuffer_func_ptr(READ_FRAMEBUFFER,
                                           in_source_framebuffer);
    in_functions.bind_framebuffer_func_ptr(DRAW_FRAMEBUFFER,
                                           in_destination_framebuffer);
    in_functions.blit_framebuffer_func_ptr(static_cast<GLint>(in_source.x),
                                           static_cast<GLint>(in_source.y),
                                           static_cast<GLint>(in_source.x + in_source.width),
                                           static_cast<GLint>(in_source.y + in_source.height),
                                           0,
                                           0,
                                           static_cast<GLint>(in_destination_width),
                                           static_cast<GLint>(in_destination_height),
                                           in_mask,
                                           GL_NEAREST);

    if (is_scissor_on)
    {
        in_functions.enable_func_ptr(SCISSOR_TEST);
    }
}

bool Stereo::OpenGL::GLRenderTargetOperations::make_target(const GLRenderTargetFunctions& in_functions,
                                                           const uint32_t&                in_color_internal_format,
                                                           const uint32_t&                in_width,
                                                           const uint32_t&                in_height,
                                                           GLRenderTarget*                out_target_ptr)
{
    constexpr GLenum COLOR_ATTACHMENT0        = 0x8CE0;
    constexpr GLenum DEPTH24_STENCIL8         = 0x88F0;
    constexpr GLenum DEPTH_STENCIL_ATTACHMENT = 0x821A;
    constexpr GLenum FRAMEBUFFER              = 0x8D40;
    constexpr GLenum FRAMEBUFFER_COMPLETE     = 0x8CD5;
    constexpr GLenum RENDERBUFFER             = 0x8D41;

    in_functions.gen_renderbuffers_func_ptr(1,
                                           &out_target_ptr->color_renderbuffer);
    in_functions.gen_renderbuffers_func_ptr(1,
                                           &out_target_ptr->depth_renderbuffer);
    in_functions.gen_framebuffers_func_ptr (1,
                                           &out_target_ptr->framebuffer);

    in_functions.bind_renderbuffer_func_ptr   (RENDERBUFFER,
                                               out_target_ptr->color_renderbuffer);
    in_functions.renderbuffer_storage_func_ptr(RENDERBUFFER,
                                               in_color_internal_format,
                                               static_cast<GLsizei>(in_width),
                                               static_cast<GLsizei>(in_height) );
    in_functions.bind_renderbuffer_func_ptr   (RENDERBUFFER,
                                               out_target_ptr->depth_renderbuffer);
    in_functions.renderbuffer_storage_func_ptr(RENDERBUFFER,
                                               DEPTH24_STENCIL8,
                                               static_cast<GLsizei>(in_width),
                                               static_cast<GLsizei>(in_height) );
    in_functions.bind_renderbuffer_func_ptr   (RENDERBUFFER,
                                               0);

    in_functions.bind_framebuffer_func_ptr        (FRAMEBUFFER,
                                                   out_target_ptr->framebuffer);
    in_functions.framebuffer_renderbuffer_func_ptr(FRAMEBUFFER,
                                                   COLOR_ATTACHMENT0,
                                                   RENDERBUFFER,
                                                   out_target_ptr->color_renderbuffer);
    in_functions.framebuffer_renderbuffer_func_ptr(FRAMEBUFFER,
                                                   DEPTH_STENCIL_ATTACHMENT,
                                                   RENDERBUFFER,
                                                   out_target_ptr->depth_renderbuffer);

    return (in_functions.check_framebuffer_status_func_ptr(FRAMEBUFFER) == FRAMEBUFFER_COMPLETE);
}

void Stereo::OpenGL::GLRenderTargetOperations::read_depth(const GLRenderTargetFunctions& in_functions,
                                                          const uint32_t&                in_x,
                                                          const uint32_t&                in_y,
                                                          const uint32_t&                in_width,
                                                          const uint32_t&                in_height,
                                                          float*                         out_depth_ptr)
{
    constexpr GLint  DEFAULT_PACK_ALIGNMENT = 4;
    constexpr GLenum PACK_ALIGNMENT         = 0x0D05;

    GLint saved_alignment = DEFAULT_PACK_ALIGNMENT;

    in_functions.get_integerv_func_ptr(PACK_ALIGNMENT,
                                      &saved_alignment);
    in_functions.pixel_storei_func_ptr(PACK_ALIGNMENT,
                                       1);

    in_functions.read_pixels_func_ptr(static_cast<GLint>(in_x),
                                      static_cast<GLint>(in_y),
                                      static_cast<GLsizei>(in_width),
                                      static_cast<GLsizei>(in_height),
                                      GL_DEPTH_COMPONENT,
                                      GL_FLOAT,
                                      out_depth_ptr);

    in_functions.pixel_storei_func_ptr(PACK_ALIGNMENT,
                                       saved_alignment);
}

void Stereo::OpenGL::GLRenderTargetOperations::release_target(const GLRenderTargetFunctions& in_functions,
                                                              GLRenderTarget*                inout_target_ptr)
{
    if (inout_target_ptr->framebuffer != 0)
    {
        in_functions.delete_framebuffers_func_ptr (1,
                                                  &inout_target_ptr->framebuffer);
    }

    if (inout_target_ptr->color_renderbuffer != 0)
    {
        in_functions.delete_renderbuffers_func_ptr(1,
                                                  &inout_target_ptr->color_renderbuffer);
    }

    if (inout_target_ptr->depth_renderbuffer != 0)
    {
        in_functions.delete_renderbuffers_func_ptr(1,
                                                  &inout_target_ptr->depth_renderbuffer);
    }

    *inout_target_ptr = GLRenderTarget();
}
