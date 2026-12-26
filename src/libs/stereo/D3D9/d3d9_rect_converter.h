/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_RECT_CONVERTER_H
#define STEREO_D3D9_D3D9_RECT_CONVERTER_H

#include "interception/hooks/D3D9/types.h"
#include "stereo/core/resolution_policy.h"

namespace Stereo
{
    namespace D3D9
    {
        /* Turns the rectangles of Direct3D 9 into those of the converter and back, and into those of a larger picture. */
        class D3D9RectConverter
        {
        public:
            static Core::PixelRect get_pixel_rect(const RECT&            in_rect);
            static RECT            get_rect      (const Core::PixelRect& in_rect);

            /* Each edge by itself, so that rectangles which touch still do. */
            static RECT scale_edges(const RECT&                   in_rect,
                                    const Core::ResolutionPolicy& in_policy);

            /* The corner and the size, so that rectangles of the same size stay of the same size. */
            static RECT scale_rect(const RECT&                   in_rect,
                                   const Core::ResolutionPolicy& in_policy);
        };
    }
}

#endif /* STEREO_D3D9_D3D9_RECT_CONVERTER_H */
