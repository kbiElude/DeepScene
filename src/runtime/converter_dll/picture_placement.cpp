/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "picture_placement.h"

#include "eye_image_limits.h"
#include "render_scale_planner.h"
#include "types.h"

Stereo::ConverterDLL::PicturePlacement::PicturePlacement()
    :m_asked_height(0),
     m_asked_width (0),
     m_frame_height(0),
     m_frame_width (0),
     m_picture     (),
     m_policy      (Stereo::Core::ResolutionPolicy::get_min_scale() )
{
    /* Stub */
}

bool Stereo::ConverterDLL::PicturePlacement::check_can_be_passed_on(std::string* out_error_ptr) const
{
    const bool result = EyeImageLimits::fits(m_frame_width,
                                             m_frame_height);

    if (result == false)
    {
        *out_error_ptr = RenderScalePlanner::describe_too_large(m_frame_width,
                                                                m_frame_height,
                                                                m_policy.get_scale() );
    }

    return result;
}

uint32_t Stereo::ConverterDLL::PicturePlacement::get_asked_height() const
{
    return m_asked_height;
}

uint32_t Stereo::ConverterDLL::PicturePlacement::get_asked_width() const
{
    return m_asked_width;
}

uint32_t Stereo::ConverterDLL::PicturePlacement::get_frame_height() const
{
    return m_frame_height;
}

uint32_t Stereo::ConverterDLL::PicturePlacement::get_frame_width() const
{
    return m_frame_width;
}

const Stereo::Core::PixelRect& Stereo::ConverterDLL::PicturePlacement::get_picture() const
{
    return m_picture;
}

const Stereo::Core::ResolutionPolicy& Stereo::ConverterDLL::PicturePlacement::get_policy() const
{
    return m_policy;
}

bool Stereo::ConverterDLL::PicturePlacement::is_changed() const
{
    return (m_policy.is_identity() == false            ||
            m_frame_height         != m_picture.height ||
            m_frame_width          != m_picture.width);
}

void Stereo::ConverterDLL::PicturePlacement::log_sizes(const std::string&           in_what,
                                                       const Stereo::Core::LogFunc& in_log_func) const
{
    const std::string size_text = RenderScalePlanner::describe_resize(in_what,
                                                                      m_asked_width,
                                                                      m_asked_height,
                                                                      m_picture.width,
                                                                      m_picture.height,
                                                                      m_policy.get_scale() );

    in_log_func(size_text);

    if (m_frame_height != m_picture.height ||
        m_frame_width  != m_picture.width)
    {
        in_log_func("The picture is placed in the eye image of " +
                    std::to_string(m_frame_width)                +
                    " x "                                        +
                    std::to_string(m_frame_height)               +
                    ", at "                                      +
                    std::to_string(m_picture.x)                  +
                    ", "                                         +
                    std::to_string(m_picture.y) );
    }
}

Stereo::Core::PixelRect Stereo::ConverterDLL::PicturePlacement::place_area(const Stereo::Core::PixelRect&          in_area,
                                                                           const Analysis::Recipe::ResolutionMode& in_mode) const
{
    Stereo::Core::PixelRect result = in_area;

    if (in_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE)
    {
        result = place_rect(in_area,
                            true); /* in_is_kept_inside */
    }
    else
    {
        result.x += m_picture.x;
        result.y += m_picture.y;
    }

    return result;
}

void Stereo::ConverterDLL::PicturePlacement::place_pixel(const int64_t& in_x,
                                                         const int64_t& in_y,
                                                         uint32_t*      out_x_ptr,
                                                         uint32_t*      out_y_ptr) const
{
    *out_x_ptr = m_picture.x + m_policy.scale_pixel_coordinate(in_x,
                                                               m_asked_width,
                                                               m_picture.width);
    *out_y_ptr = m_picture.y + m_policy.scale_pixel_coordinate(in_y,
                                                               m_asked_height,
                                                               m_picture.height);
}

Stereo::Core::PixelRect Stereo::ConverterDLL::PicturePlacement::place_rect(const Stereo::Core::PixelRect& in_rect,
                                                                           const bool&                    in_is_kept_inside) const
{
    Stereo::Core::PixelRect result = (in_is_kept_inside) ? m_policy.scale_rect(in_rect,
                                                                               m_picture.width,
                                                                               m_picture.height)
                                                         : m_policy.scale_rect(in_rect);

    result.x += m_picture.x;
    result.y += m_picture.y;

    return result;
}

uint32_t Stereo::ConverterDLL::PicturePlacement::place_x(const uint32_t& in_x) const
{
    return m_picture.x + m_policy.scale_extent(in_x);
}

uint32_t Stereo::ConverterDLL::PicturePlacement::place_y(const uint32_t& in_y) const
{
    return m_picture.y + m_policy.scale_extent(in_y);
}

bool Stereo::ConverterDLL::PicturePlacement::plan(const uint32_t& in_asked_width,
                                                  const uint32_t& in_asked_height,
                                                  const uint32_t& in_target_width,
                                                  const uint32_t& in_target_height,
                                                  const uint32_t& in_max_surface_extent)
{
    const float                          previous_scale = m_policy.get_scale();
    const float                          scale          = RenderScalePlanner::choose_scale(in_target_width,
                                                                                           in_target_height,
                                                                                           in_asked_width,
                                                                                           in_asked_height,
                                                                                           in_max_surface_extent);
    const Stereo::Core::ResolutionPolicy policy         = Stereo::Core::ResolutionPolicy(scale);

    const EyeLayout layout = RenderScalePlanner::choose_layout(in_target_width,
                                                               in_target_height,
                                                               policy.scale_extent(in_asked_width),
                                                               policy.scale_extent(in_asked_height),
                                                               in_max_surface_extent);

    const bool result = (policy.get_scale() != previous_scale ||
                         in_asked_height    != m_asked_height ||
                         in_asked_width     != m_asked_width);

    m_asked_height = in_asked_height;
    m_asked_width  = in_asked_width;
    m_frame_height = layout.frame_height;
    m_frame_width  = layout.frame_width;
    m_picture      = layout.picture;
    m_policy       = policy;

    return result;
}
