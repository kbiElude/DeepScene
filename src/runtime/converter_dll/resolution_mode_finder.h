/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_RESOLUTION_MODE_FINDER_H
#define STEREO_CONVERTERDLL_RESOLUTION_MODE_FINDER_H

#include "analysis/recipe/types.h"
#include "stereo/core/types.h"
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Finds what the recipe says about the things that an application gives in pixels (see Analysis::Recipe::PictureResolution): whether they get larger with the picture. The API adapters
         * share it.
         *
         * The lists of the recipe were made at one size of the picture. At another one that the application asks for, what follows the picture is looked for at its size there, and the
         * rest at the size of the list.
         */
        class ResolutionModeFinder
        {
        public:
            explicit ResolutionModeFinder(const Analysis::Recipe::PictureResolution& in_resolution);

            /* The mode of a part of the picture that the application draws to, or copies. Returns false, with the reason in the error, if the recipe does not say. */
            bool find_area_mode(const Stereo::Core::PixelRect&    in_area,
                                Analysis::Recipe::ResolutionMode* out_mode_ptr,
                                std::string*                      out_error_ptr) const;

            /* The mode of a texture that the application draws to, or copies its picture to. The format is the number that the API has for it. Returns false, with the reason in the error, if
             * the recipe does not say.
             */
            bool find_texture_mode(const uint32_t&                   in_format,
                                   const uint32_t&                   in_width,
                                   const uint32_t&                   in_height,
                                   Analysis::Recipe::ResolutionMode* out_mode_ptr,
                                   std::string*                      out_error_ptr) const;

            /* Whether the recipe has the lists. Without them nothing can be enlarged. */
            bool is_enabled() const;

            /* The size of the picture that the application asks for. */
            void set_asked_size(const uint32_t& in_width,
                                const uint32_t& in_height);

        private:
            /* A number of the recipe, at the size that the application asks for. */
            static uint32_t convert_extent(const uint32_t&                         in_extent,
                                           const Analysis::Recipe::ResolutionMode& in_mode,
                                           const uint32_t&                         in_asked_extent,
                                           const uint32_t&                         in_listed_asked_extent);

            /* Turns the entries that match into the answer: there must be one, and all must say the same. */
            static bool decide_mode(const bool&                       in_is_fixed,
                                    const bool&                       in_is_following,
                                    const std::string&                in_what,
                                    Analysis::Recipe::ResolutionMode* out_mode_ptr,
                                    std::string*                      out_error_ptr);

            uint32_t                                  m_asked_height;
            uint32_t                                  m_asked_width;
            const Analysis::Recipe::PictureResolution m_resolution;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_RESOLUTION_MODE_FINDER_H */
