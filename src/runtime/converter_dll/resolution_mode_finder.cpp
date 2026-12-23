/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "resolution_mode_finder.h"

Stereo::ConverterDLL::ResolutionModeFinder::ResolutionModeFinder(const Analysis::Recipe::PictureResolution& in_resolution)
    :m_asked_height(in_resolution.asked_height),
     m_asked_width (in_resolution.asked_width),
     m_resolution  (in_resolution)
{
    /* Stub */
}

uint32_t Stereo::ConverterDLL::ResolutionModeFinder::convert_extent(const uint32_t&                         in_extent,
                                                                    const Analysis::Recipe::ResolutionMode& in_mode,
                                                                    const uint32_t&                         in_asked_extent,
                                                                    const uint32_t&                         in_listed_asked_extent)
{
    uint32_t result = in_extent;

    if (in_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE)
    {
        const uint64_t scaled_extent = static_cast<uint64_t>(in_extent) * in_asked_extent;

        /* Rounded to the nearest. */
        result = static_cast<uint32_t>( (scaled_extent + in_listed_asked_extent / 2) / in_listed_asked_extent);
    }

    return result;
}

bool Stereo::ConverterDLL::ResolutionModeFinder::decide_mode(const bool&                       in_is_fixed,
                                                             const bool&                       in_is_following,
                                                             const std::string&                in_what,
                                                             Analysis::Recipe::ResolutionMode* out_mode_ptr,
                                                             std::string*                      out_error_ptr)
{
    const bool result = (in_is_fixed != in_is_following);

    *out_mode_ptr = (in_is_fixed) ? Analysis::Recipe::ResolutionMode::FIXED
                                  : Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;

    if (result == false)
    {
        *out_error_ptr = "The application uses " +
                         in_what                 +
                         ", and the resolution section of the recipe ";

        *out_error_ptr += (in_is_fixed) ? "has both a fixed one and one that follows the picture at this size."
                                        : "does not say whether it gets larger with the picture.";
    }

    return result;
}

bool Stereo::ConverterDLL::ResolutionModeFinder::find_area_mode(const Stereo::Core::PixelRect&    in_area,
                                                                Analysis::Recipe::ResolutionMode* out_mode_ptr,
                                                                std::string*                      out_error_ptr) const
{
    bool is_fixed     = false;
    bool is_following = false;

    for (const auto& area : m_resolution.area_vec)
    {
        const uint32_t height = convert_extent(area.height,
                                               area.mode,
                                               m_asked_height,
                                               m_resolution.asked_height);
        const uint32_t width  = convert_extent(area.width,
                                               area.mode,
                                               m_asked_width,
                                               m_resolution.asked_width);
        const uint32_t x      = convert_extent(area.x,
                                               area.mode,
                                               m_asked_width,
                                               m_resolution.asked_width);
        const uint32_t y      = convert_extent(area.y,
                                               area.mode,
                                               m_asked_height,
                                               m_resolution.asked_height);

        if (in_area.height == height &&
            in_area.width  == width  &&
            in_area.x      == x      &&
            in_area.y      == y)
        {
            is_fixed     |= (area.mode == Analysis::Recipe::ResolutionMode::FIXED);
            is_following |= (area.mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
        }
    }

    const std::string what = "the part of "                 +
                             std::to_string(in_area.width)  +
                             " x "                          +
                             std::to_string(in_area.height) +
                             " pixels at "                  +
                             std::to_string(in_area.x)      +
                             ", "                           +
                             std::to_string(in_area.y)      +
                             " of its picture";

    return decide_mode(is_fixed,
                       is_following,
                       what,
                       out_mode_ptr,
                       out_error_ptr);
}

bool Stereo::ConverterDLL::ResolutionModeFinder::find_texture_mode(const uint32_t&                   in_format,
                                                                   const uint32_t&                   in_width,
                                                                   const uint32_t&                   in_height,
                                                                   Analysis::Recipe::ResolutionMode* out_mode_ptr,
                                                                   std::string*                      out_error_ptr) const
{
    bool is_fixed     = false;
    bool is_following = false;

    for (const auto& texture : m_resolution.render_texture_vec)
    {
        const uint32_t height = convert_extent(texture.height,
                                               texture.mode,
                                               m_asked_height,
                                               m_resolution.asked_height);
        const uint32_t width  = convert_extent(texture.width,
                                               texture.mode,
                                               m_asked_width,
                                               m_resolution.asked_width);

        if (in_format == texture.format &&
            in_height == height         &&
            in_width  == width)
        {
            is_fixed     |= (texture.mode == Analysis::Recipe::ResolutionMode::FIXED);
            is_following |= (texture.mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
        }
    }

    const std::string what = "a render texture of "    +
                             std::to_string(in_width)  +
                             " x "                     +
                             std::to_string(in_height) +
                             " pixels in the format "  +
                             std::to_string(in_format);

    return decide_mode(is_fixed,
                       is_following,
                       what,
                       out_mode_ptr,
                       out_error_ptr);
}

bool Stereo::ConverterDLL::ResolutionModeFinder::is_enabled() const
{
    return m_resolution.is_enabled;
}

void Stereo::ConverterDLL::ResolutionModeFinder::set_asked_size(const uint32_t& in_width,
                                                                const uint32_t& in_height)
{
    m_asked_height = in_height;
    m_asked_width  = in_width;
}
