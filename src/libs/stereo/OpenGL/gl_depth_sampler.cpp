/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/OpenGL/gl_depth_sampler.h"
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
    const auto sample_rect = get_sample_rect(in_picture);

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

Stereo::Core::PixelRect Stereo::OpenGL::GLDepthSampler::get_sample_rect(const Stereo::Core::PixelRect& in_picture)
{
    /* A copy of this width is enough to measure how deep a scene is. */
    constexpr uint32_t MAX_SAMPLE_WIDTH = 320;

    Stereo::Core::PixelRect result;

    if (in_picture.height > 0 &&
        in_picture.width  > 0)
    {
        result.width  = (in_picture.width < MAX_SAMPLE_WIDTH) ? in_picture.width
                                                              : MAX_SAMPLE_WIDTH;
        result.height = static_cast<uint32_t>(static_cast<uint64_t>(in_picture.height) * result.width / in_picture.width);

        if (result.height == 0)
        {
            result.height = 1;
        }
    }

    return result;
}
