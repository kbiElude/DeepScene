/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/OpenGL/gl_depth_sampler.h"

#include "stereo/core/depth_range_measurer.h"
#include "stereo/OpenGL/gl_render_target_operations.h"

Stereo::OpenGL::GLDepthSampler::GLDepthSampler()
    :m_is_ready   (false),
     m_sample_rect(),
     m_target     ()
{
    /* Stub */
}

bool Stereo::OpenGL::GLDepthSampler::ensure(const GLRenderTargetFunctions& in_functions,
                                            const uint32_t&                in_color_internal_format,
                                            const Stereo::Core::PixelRect& in_picture)
{
    const auto sample_rect = Stereo::Core::DepthRangeMeasurer::get_sample_rect(in_picture);

    if (m_is_ready             == true               &&
        m_sample_rect.height   == sample_rect.height &&
        m_sample_rect.width    == sample_rect.width)
    {
        goto end;
    }

    release(in_functions);

    if (in_functions.blit_framebuffer_func_ptr != nullptr &&
        sample_rect.width                      >  0)
    {
        m_is_ready = GLRenderTargetOperations::make_target(in_functions,
                                                           in_color_internal_format,
                                                           sample_rect.width,
                                                           sample_rect.height,
                                                          &m_target);

        if (m_is_ready)
        {
            m_sample_rect = sample_rect;
        }
        else
        {
            release(in_functions);
        }
    }

end:
    return m_is_ready;
}

uint32_t Stereo::OpenGL::GLDepthSampler::get_height() const
{
    return m_sample_rect.height;
}

uint32_t Stereo::OpenGL::GLDepthSampler::get_width() const
{
    return m_sample_rect.width;
}

bool Stereo::OpenGL::GLDepthSampler::is_ready() const
{
    return m_is_ready;
}

void Stereo::OpenGL::GLDepthSampler::read(const GLRenderTargetFunctions& in_functions,
                                          float*                         out_depth_ptr)
{
    constexpr GLenum FRAMEBUFFER = 0x8D40;

    in_functions.bind_framebuffer_func_ptr(FRAMEBUFFER,
                                           m_target.framebuffer);

    GLRenderTargetOperations::read_depth(in_functions,
                                         0, /* in_x */
                                         0, /* in_y */
                                         m_sample_rect.width,
                                         m_sample_rect.height,
                                         out_depth_ptr);
}

void Stereo::OpenGL::GLDepthSampler::release(const GLRenderTargetFunctions& in_functions)
{
    GLRenderTargetOperations::release_target(in_functions,
                                            &m_target);

    m_is_ready    = false;
    m_sample_rect = Stereo::Core::PixelRect();
}

void Stereo::OpenGL::GLDepthSampler::sample(const GLRenderTargetFunctions& in_functions,
                                            const uint32_t&                in_source_framebuffer,
                                            const Stereo::Core::PixelRect& in_picture)
{
    constexpr GLbitfield DEPTH_BUFFER_BIT = 0x00000100;

    GLRenderTargetOperations::blit(in_functions,
                                   in_source_framebuffer,
                                   in_picture,
                                   m_target.framebuffer,
                                   m_sample_rect.width,
                                   m_sample_rect.height,
                                   DEPTH_BUFFER_BIT);
}
