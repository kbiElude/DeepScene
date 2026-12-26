/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CORE_DEPTH_RANGE_MEASURER_H
#define STEREO_CORE_DEPTH_RANGE_MEASURER_H

#include "stereo/core/types.h"
#include <array>
#include <stddef.h>

namespace Stereo
{
    namespace Core
    {
        /* How deep the scene drawn by a frame (or by one pass of it) is. The values are distances from the application's camera, in its units,
         * taken from the visible surfaces in the depth buffer. An application can draw a whole scene without writing depth. Draws that the recipe
         * names are then measured in a depth buffer of the converter's own (is_depth_unwritten). What lies behind them is not known, so
         * the farthest depth is infinite.
         */
        struct DepthRange
        {
            float far_depth          = 0.0f;
            bool  has_depth          = false; /* false if too little was drawn, or far_depth is not above near_depth */
            bool  is_depth_unwritten = false;
            float median_depth       = 0.0f;
            float near_depth         = 0.0f;
        };

        /* Measures how deep a scene is from the depth buffer of a frame. */
        class DepthRangeMeasurer
        {
        public:
            /* The distance from the camera of a depth buffer value, for the given projection (the same two values that measure() takes).
             * Returns 0 if the projection gives no valid distance.
             */
            static float get_distance(const float& in_depth,
                                      const float& in_projection_z_scale,
                                      const float& in_projection_z_shift);

            /* The size of the small copy of a picture that is enough to measure how deep a scene is, for any API: at most 320 pixels wide, and as many rows as
             * keep the shape (at least one).
             */
            static PixelRect get_sample_rect(const PixelRect& in_picture);

            /* Decides what measure() looks for among the pixels that were drawn to. in_n_looked_at pixels were examined, in_n_drawn of them
             * were drawn to and in_n_sky were not. The nearest and the farthest in_fraction of the drawn pixels are the edges of the scene.
             * The result has is_enough set to false if too little was drawn to measure anything. That is so for a few pixels, and,
             * unless in_is_small_share_enough is true, for less than a hundredth of the examined ones: a small thing says little about a scene.
             */
            static DepthSelection get_selection(const size_t& in_n_drawn,
                                                const size_t& in_n_looked_at,
                                                const size_t& in_n_sky,
                                                const float&  in_projection_z_scale,
                                                const float&  in_projection_z_shift,
                                                const float&  in_fraction,
                                                const bool&   in_is_small_share_enough);

            /* The OpenGL projection with which measure() reads a depth buffer that Direct3D made. in_z_scale and in_z_shift are elements 10 and 14 of the Direct3D
             * projection matrix; the x scale is the same in both.
             */
            static std::array<float, 16> make_opengl_projection(const float& in_x_scale,
                                                                const float& in_z_scale,
                                                                const float& in_z_shift);

            /* The depths are OpenGL depth buffer values (0 at the near plane, 1 at the far plane) of a perspective projection. The projection
             * enters through its z scale and z shift, which are elements 10 and 14 of an OpenGL projection matrix. A pixel at the far end of the
             * buffer was not drawn to. It is sky, and it counts as being at the far plane if the sky covers at least in_fraction of the examined
             * pixels. The nearest surfaces are the first in_fraction of the drawn pixels, and the farthest surfaces are the last in_fraction
             * (0.001 means a thousandth). The median is the median of the drawn pixels. Only every in_step-th depth is examined.
             * For in_is_small_share_enough, see get_selection().
             */
            static DepthRange measure(const float*  in_depth_ptr,
                                      const size_t& in_n_depths,
                                      const size_t& in_step,
                                      const float&  in_projection_z_scale,
                                      const float&  in_projection_z_shift,
                                      const float&  in_fraction,
                                      const bool&   in_is_small_share_enough);

            /* A depth at or above this value was not drawn to (the buffer is cleared to 1). */
            static const float NOT_DRAWN_DEPTH;
        };
    }
}

#endif /* STEREO_CORE_DEPTH_RANGE_MEASURER_H */
