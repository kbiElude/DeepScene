/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_PICTURE_PLACEMENT_H
#define STEREO_CONVERTERDLL_PICTURE_PLACEMENT_H

#include "analysis/recipe/types.h"
#include "stereo/core/resolution_policy.h"
#include "stereo/core/types.h"
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Where the picture of an application is in the image of an eye, and how much larger than the application asks for. The API adapters share it: each
         * tells it the size that its application asks for, and turns the application's pixels into those of the eye image with it.
         *
         * The real size is that of the enlarged picture. The frame is the eye image: the picture, or the picture with bars around it (see RenderScalePlanner).
         */
        class PicturePlacement
        {
        public:
            /* Nothing is changed until plan() is called. */
            PicturePlacement();

            /* Returns false, with the reason in the error, if the images of both eyes are larger than what the channel can pass on. */
            bool check_can_be_passed_on(std::string* out_error_ptr) const;

            /* The size that the application asks for; 0 until plan() is called. */
            uint32_t get_asked_height() const;
            uint32_t get_asked_width () const;

            uint32_t get_frame_height() const;
            uint32_t get_frame_width () const;

            /* The enlarged picture in the frame. */
            const Stereo::Core::PixelRect& get_picture() const;

            const Stereo::Core::ResolutionPolicy& get_policy() const;

            /* Whether a pixel of the application is not the same pixel of the frame: the picture is enlarged, or has bars around it. */
            bool is_changed() const;

            /* Writes to the log how large what the application renders to is made, and where the picture is if there are bars around it. */
            void log_sizes(const std::string&           in_what,
                           const Stereo::Core::LogFunc& in_log_func) const;

            /* A part of the picture that the application draws to, or copies. One that does not follow the picture keeps its size, and its place from the corner of the picture. */
            Stereo::Core::PixelRect place_area(const Stereo::Core::PixelRect&          in_area,
                                               const Analysis::Recipe::ResolutionMode& in_mode) const;

            /* The pixel of the frame under the centre of a pixel of the application. A pixel outside of the picture gives the nearest one inside. */
            void place_pixel(const int64_t& in_x,
                             const int64_t& in_y,
                             uint32_t*      out_x_ptr,
                             uint32_t*      out_y_ptr) const;

            /* The corner and the size are enlarged each by itself, so that rectangles of the same size stay of the same size. The result can reach out of the picture,
             * as the rectangle of the application can, unless it is to be kept inside.
             */
            Stereo::Core::PixelRect place_rect(const Stereo::Core::PixelRect& in_rect,
                                               const bool&                    in_is_kept_inside) const;

            /* An edge of a rectangle. Rectangles that touch still do if their edges are placed. */
            uint32_t place_x(const uint32_t& in_x) const;
            uint32_t place_y(const uint32_t& in_y) const;

            /* Chooses the scale and the layout for an application that asks for images of a size, shown in a target of a size (0: nothing is enlarged). The largest
             * extent is that of a surface of the API (0: no limit). Returns whether the asked size or the scale is another than before.
             */
            bool plan(const uint32_t& in_asked_width,
                      const uint32_t& in_asked_height,
                      const uint32_t& in_target_width,
                      const uint32_t& in_target_height,
                      const uint32_t& in_max_surface_extent);

        private:
            uint32_t                       m_asked_height;
            uint32_t                       m_asked_width;
            uint32_t                       m_frame_height;
            uint32_t                       m_frame_width;
            Stereo::Core::PixelRect        m_picture; /* its size is the real size */
            Stereo::Core::ResolutionPolicy m_policy;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_PICTURE_PLACEMENT_H */
