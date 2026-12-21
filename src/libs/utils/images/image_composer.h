/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Puts images together: the two eyes of a frame as an anaglyph, a blend or a difference, and many images in a grid.
 */
#ifndef UTILS_IMAGES_IMAGE_COMPOSER_H
#define UTILS_IMAGES_IMAGE_COMPOSER_H

#include "utils/images/types.h"
#include <functional>
#include <stdint.h>
#include <vector>

namespace Utils
{
    namespace Images
    {
        class ImageComposer
        {
        public:
            /* Builds a red-cyan anaglyph: red from the left image, green and blue from the right image. Returns false and an empty image if the sizes differ. */
            static bool make_anaglyph(const Image& in_left_image,
                                      const Image& in_right_image,
                                      Image*       out_image_ptr);

            /* Builds a red-cyan anaglyph from the brightness of the eyes: red is the brightness of the left image, green and blue that of the right
             * image. Where the eyes agree, a pixel is grey; an offset shows as a red fringe on one side of an edge and a cyan one on the other, and
             * the order of the fringes says whether the surface is in front of the point where the eyes converge or behind it. The colours of the
             * frame do not mix with that. Returns false and an empty image if the sizes differ.
             */
            static bool make_anaglyph_gray(const Image& in_left_image,
                                           const Image& in_right_image,
                                           Image*       out_image_ptr);

            /* Builds the average of the two images, which shows an offset as a double edge. Returns false and an empty image if the sizes differ. */
            static bool make_blend(const Image& in_left_image,
                                   const Image& in_right_image,
                                   Image*       out_image_ptr);

            /* Arranges the images in a grid with in_n_columns columns, filled left to right, with a gap between cells, on a dark gray background. Each cell
             * is as large as the largest image, and an image sits at the top left of its cell. Returns false and an empty image if there are no images,
             * no columns, or an image is empty.
             */
            static bool make_contact_sheet(const std::vector<Image>& in_image_vec,
                                           const uint32_t&           in_n_columns,
                                           Image*                    out_image_ptr);

            /* Builds a grey image of how much the eyes differ: the largest difference of a channel, four times as large (a difference of a quarter of the
             * range or more is white). Black where the eyes agree, so a flat scene is dark and a deep one has bright edges. The difference has no sign.
             * Returns false and an empty image if the sizes differ.
             */
            static bool make_eye_difference(const Image& in_left_image,
                                            const Image& in_right_image,
                                            Image*       out_image_ptr);

            /* Builds the image the view asks for: one eye, both eyes side by side, or both eyes as an anaglyph, a blend or a difference. Returns false
             * and an empty image if the images cannot be combined.
             */
            static bool make_eye_view(const EyeView& in_view,
                                      const Image&   in_left_image,
                                      const Image&   in_right_image,
                                      Image*         out_image_ptr);

        private:
            /* Sets a pixel of the result from the pixels of the two images at the same place; each is B, G, R and A. */
            typedef std::function<void(const uint8_t* in_left_ptr,
                                       const uint8_t* in_right_ptr,
                                       uint8_t*       out_pixel_ptr)> PixelFunc;

            static const size_t N_BYTES_PER_PIXEL;

            /* Makes an image of the size of the two, whose pixels are set by the function. Returns false and an empty image if an image is empty or
             * the sizes differ.
             */
            static bool combine(const Image&     in_left_image,
                                const Image&     in_right_image,
                                const PixelFunc& in_pixel_func,
                                Image*           out_image_ptr);

            /* The brightness of a pixel (B, G, R, A), from 0 to 255. */
            static uint8_t get_brightness(const uint8_t* in_pixel_ptr);

            /* True if the image is not empty and contains as many pixels as its size says. */
            static bool is_usable(const Image& in_image);
        };
    }
}

#endif /* UTILS_IMAGES_IMAGE_COMPOSER_H */
