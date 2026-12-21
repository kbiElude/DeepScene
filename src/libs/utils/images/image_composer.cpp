/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "utils/images/image_composer.h"
#include <algorithm>
#include <cstdlib>
#include <string.h>

/* The channels of a pixel are B, G, R, A. The gain of the difference of the eyes is the one of the shader of the player. */
static constexpr size_t   ALPHA_CHANNEL   = 3;
static constexpr size_t   BLUE_CHANNEL    = 0;
static constexpr uint32_t DIFFERENCE_GAIN = 4;
static constexpr size_t   GREEN_CHANNEL   = 1;
static constexpr uint8_t  OPAQUE_ALPHA    = 255;
static constexpr size_t   RED_CHANNEL     = 2;

const size_t Utils::Images::ImageComposer::N_BYTES_PER_PIXEL = 4; /* B, G, R, A */

bool Utils::Images::ImageComposer::make_anaglyph(const Image& in_left_image,
                                                 const Image& in_right_image,
                                                 Image*       out_image_ptr)
{
    const PixelFunc anaglyph_func = [](const uint8_t* in_left_ptr,
                                       const uint8_t* in_right_ptr,
                                       uint8_t*       out_pixel_ptr)
    {
        ::memcpy(out_pixel_ptr,
                 in_right_ptr,
                 N_BYTES_PER_PIXEL);

        out_pixel_ptr[RED_CHANNEL] = in_left_ptr[RED_CHANNEL];
    };

    return combine(in_left_image,
                   in_right_image,
                   anaglyph_func,
                   out_image_ptr);
}

bool Utils::Images::ImageComposer::make_anaglyph_gray(const Image& in_left_image,
                                                      const Image& in_right_image,
                                                      Image*       out_image_ptr)
{
    const PixelFunc anaglyph_gray_func = [](const uint8_t* in_left_ptr,
                                            const uint8_t* in_right_ptr,
                                            uint8_t*       out_pixel_ptr)
    {
        const uint8_t right_brightness = get_brightness(in_right_ptr);

        out_pixel_ptr[ALPHA_CHANNEL] = OPAQUE_ALPHA;
        out_pixel_ptr[BLUE_CHANNEL]  = right_brightness;
        out_pixel_ptr[GREEN_CHANNEL] = right_brightness;
        out_pixel_ptr[RED_CHANNEL]   = get_brightness(in_left_ptr);
    };

    return combine(in_left_image,
                   in_right_image,
                   anaglyph_gray_func,
                   out_image_ptr);
}

bool Utils::Images::ImageComposer::make_blend(const Image& in_left_image,
                                              const Image& in_right_image,
                                              Image*       out_image_ptr)
{
    const PixelFunc blend_func = [](const uint8_t* in_left_ptr,
                                    const uint8_t* in_right_ptr,
                                    uint8_t*       out_pixel_ptr)
    {
        for (const size_t channel : {BLUE_CHANNEL, GREEN_CHANNEL, RED_CHANNEL})
        {
            out_pixel_ptr[channel] = static_cast<uint8_t>((static_cast<uint32_t>(in_left_ptr [channel]) +
                                                           static_cast<uint32_t>(in_right_ptr[channel]) + 1) / 2);
        }

        out_pixel_ptr[ALPHA_CHANNEL] = OPAQUE_ALPHA;
    };

    return combine(in_left_image,
                   in_right_image,
                   blend_func,
                   out_image_ptr);
}

bool Utils::Images::ImageComposer::make_contact_sheet(const std::vector<Image>& in_image_vec,
                                                      const uint32_t&           in_n_columns,
                                                      Image*                    out_image_ptr)
{
    constexpr uint32_t GAP_N_PIXELS = 4;
    constexpr uint8_t  BACKGROUND   = 40;
    constexpr uint8_t  OPAQUE_ALPHA = 255;

    uint32_t cell_height = 0;
    uint32_t cell_width  = 0;
    uint32_t n_rows      = 0;
    bool     result      = false;

    *out_image_ptr = Image();

    if (in_image_vec.empty() ||
        in_n_columns == 0)
    {
        goto end;
    }

    for (const auto& image : in_image_vec)
    {
        if (is_usable(image) == false)
        {
            goto end;
        }

        cell_height = std::max(cell_height,
                               image.height);
        cell_width  = std::max(cell_width,
                               image.width);
    }

    n_rows = static_cast<uint32_t>((in_image_vec.size() + in_n_columns - 1) / in_n_columns);

    out_image_ptr->height = n_rows       * cell_height + (n_rows       - 1) * GAP_N_PIXELS;
    out_image_ptr->width  = in_n_columns * cell_width  + (in_n_columns - 1) * GAP_N_PIXELS;

    out_image_ptr->pixel_u8_vec.assign(static_cast<size_t>(out_image_ptr->width) * out_image_ptr->height * N_BYTES_PER_PIXEL,
                                       BACKGROUND);

    for (size_t n_pixel = 0;
                n_pixel < static_cast<size_t>(out_image_ptr->width) * out_image_ptr->height;
              ++n_pixel)
    {
        out_image_ptr->pixel_u8_vec.at(n_pixel * N_BYTES_PER_PIXEL + N_BYTES_PER_PIXEL - 1) = OPAQUE_ALPHA;
    }

    for (size_t n_image = 0;
                n_image < in_image_vec.size();
              ++n_image)
    {
        const Image&   image    = in_image_vec.at(n_image);
        const uint32_t origin_x = static_cast<uint32_t>(n_image % in_n_columns) * (cell_width  + GAP_N_PIXELS);
        const uint32_t origin_y = static_cast<uint32_t>(n_image / in_n_columns) * (cell_height + GAP_N_PIXELS);

        for (uint32_t n_y = 0;
                      n_y < image.height;
                    ++n_y)
        {
            ::memcpy(out_image_ptr->pixel_u8_vec.data() + (static_cast<size_t>(origin_y + n_y) * out_image_ptr->width + origin_x) * N_BYTES_PER_PIXEL,
                     image.pixel_u8_vec.data()          +  static_cast<size_t>(n_y)            * image.width                      * N_BYTES_PER_PIXEL,
                     static_cast<size_t>(image.width) * N_BYTES_PER_PIXEL);
        }
    }

    result = true;
end:
    return result;
}

bool Utils::Images::ImageComposer::make_eye_difference(const Image& in_left_image,
                                                       const Image& in_right_image,
                                                       Image*       out_image_ptr)
{
    const PixelFunc difference_func = [](const uint8_t* in_left_ptr,
                                         const uint8_t* in_right_ptr,
                                         uint8_t*       out_pixel_ptr)
    {
        uint32_t largest_difference = 0;

        for (const size_t channel : {BLUE_CHANNEL, GREEN_CHANNEL, RED_CHANNEL})
        {
            const int32_t difference = static_cast<int32_t>(in_left_ptr [channel]) -
                                       static_cast<int32_t>(in_right_ptr[channel]);

            largest_difference = std::max(largest_difference,
                                          static_cast<uint32_t>(std::abs(difference) ));
        }

        const uint8_t gray = static_cast<uint8_t>(std::min<uint32_t>(DIFFERENCE_GAIN * largest_difference,
                                                                     255) );

        out_pixel_ptr[ALPHA_CHANNEL] = OPAQUE_ALPHA;
        out_pixel_ptr[BLUE_CHANNEL]  = gray;
        out_pixel_ptr[GREEN_CHANNEL] = gray;
        out_pixel_ptr[RED_CHANNEL]   = gray;
    };

    return combine(in_left_image,
                   in_right_image,
                   difference_func,
                   out_image_ptr);
}

bool Utils::Images::ImageComposer::make_eye_view(const EyeView& in_view,
                                                 const Image&   in_left_image,
                                                 const Image&   in_right_image,
                                                 Image*         out_image_ptr)
{
    constexpr uint32_t N_COLUMNS_SIDE_BY_SIDE = 2;

    bool result = false;

    *out_image_ptr = Image();

    switch (in_view)
    {
        case EyeView::ANAGLYPH:
        {
            result = make_anaglyph(in_left_image,
                                   in_right_image,
                                   out_image_ptr);

            break;
        }

        case EyeView::ANAGLYPH_GRAY:
        {
            result = make_anaglyph_gray(in_left_image,
                                        in_right_image,
                                        out_image_ptr);

            break;
        }

        case EyeView::BLEND:
        {
            result = make_blend(in_left_image,
                                in_right_image,
                                out_image_ptr);

            break;
        }

        case EyeView::BOTH:
        {
            result = make_contact_sheet({in_left_image, in_right_image},
                                        N_COLUMNS_SIDE_BY_SIDE,
                                        out_image_ptr);

            break;
        }

        case EyeView::ABSOLUTE_DIFFERENCE:
        {
            result = make_eye_difference(in_left_image,
                                         in_right_image,
                                         out_image_ptr);

            break;
        }

        case EyeView::LEFT:
        {
            *out_image_ptr = in_left_image;
            result         = is_usable(in_left_image);

            break;
        }

        case EyeView::RIGHT:
        {
            *out_image_ptr = in_right_image;
            result         = is_usable(in_right_image);

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

bool Utils::Images::ImageComposer::combine(const Image&     in_left_image,
                                           const Image&     in_right_image,
                                           const PixelFunc& in_pixel_func,
                                           Image*           out_image_ptr)
{
    const bool is_left_usable  = is_usable(in_left_image);
    const bool is_right_usable = is_usable(in_right_image);
    size_t     n_pixels        = 0;
    bool       result          = false;

    *out_image_ptr = Image();

    if (is_left_usable       == false                ||
        is_right_usable      == false                ||
        in_left_image.width  != in_right_image.width ||
        in_left_image.height != in_right_image.height)
    {
        goto end;
    }

    n_pixels = static_cast<size_t>(in_left_image.width) * in_left_image.height;

    out_image_ptr->height = in_left_image.height;
    out_image_ptr->width  = in_left_image.width;

    out_image_ptr->pixel_u8_vec.resize(n_pixels * N_BYTES_PER_PIXEL);

    for (size_t n_pixel = 0;
                n_pixel < n_pixels;
              ++n_pixel)
    {
        const size_t offset = n_pixel * N_BYTES_PER_PIXEL;

        in_pixel_func(in_left_image.pixel_u8_vec.data()  + offset,
                      in_right_image.pixel_u8_vec.data() + offset,
                      out_image_ptr->pixel_u8_vec.data() + offset);
    }

    result = true;
end:
    return result;
}

uint8_t Utils::Images::ImageComposer::get_brightness(const uint8_t* in_pixel_ptr)
{
    /* The weights of Rec. 709, in ten-thousandths. This is the brightness that the player's shader computes; they must stay in step. */
    constexpr uint32_t BLUE_WEIGHT  = 722;
    constexpr uint32_t GREEN_WEIGHT = 7152;
    constexpr uint32_t HALF_WEIGHT  = 5000;
    constexpr uint32_t RED_WEIGHT   = 2126;
    constexpr uint32_t WEIGHT_TOTAL = 10000;

    const uint32_t weighted_sum = BLUE_WEIGHT  * in_pixel_ptr[BLUE_CHANNEL]  +
                                  GREEN_WEIGHT * in_pixel_ptr[GREEN_CHANNEL] +
                                  RED_WEIGHT   * in_pixel_ptr[RED_CHANNEL]   +
                                  HALF_WEIGHT;

    return static_cast<uint8_t>(weighted_sum / WEIGHT_TOTAL);
}

bool Utils::Images::ImageComposer::is_usable(const Image& in_image)
{
    return (in_image.width               != 0                                                                          &&
            in_image.height              != 0                                                                          &&
            in_image.pixel_u8_vec.size() >= static_cast<size_t>(in_image.width) * in_image.height * N_BYTES_PER_PIXEL);
}
