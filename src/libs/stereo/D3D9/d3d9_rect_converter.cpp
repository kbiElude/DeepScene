/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_rect_converter.h"

#include <algorithm>

Stereo::Core::PixelRect Stereo::D3D9::D3D9RectConverter::get_pixel_rect(const RECT& in_rect)
{
    Core::PixelRect result;

    result.height = static_cast<uint32_t>(in_rect.bottom - in_rect.top);
    result.width  = static_cast<uint32_t>(in_rect.right  - in_rect.left);
    result.x      = static_cast<uint32_t>(in_rect.left);
    result.y      = static_cast<uint32_t>(in_rect.top);

    return result;
}

RECT Stereo::D3D9::D3D9RectConverter::get_rect(const Core::PixelRect& in_rect)
{
    return {static_cast<LONG>(in_rect.x),
            static_cast<LONG>(in_rect.y),
            static_cast<LONG>(in_rect.x + in_rect.width),
            static_cast<LONG>(in_rect.y + in_rect.height)};
}

RECT Stereo::D3D9::D3D9RectConverter::scale_edges(const RECT&                   in_rect,
                                                  const Core::ResolutionPolicy& in_policy)
{
    const auto scale_edge_func = [&](const LONG& in_edge)
    {
        const LONG edge = (std::max)(in_edge,
                                     static_cast<LONG>(0) );

        return static_cast<LONG>(in_policy.scale_extent(static_cast<uint32_t>(edge) ) );
    };

    return {scale_edge_func(in_rect.left),
            scale_edge_func(in_rect.top),
            scale_edge_func(in_rect.right),
            scale_edge_func(in_rect.bottom)};
}

RECT Stereo::D3D9::D3D9RectConverter::scale_rect(const RECT&                   in_rect,
                                                 const Core::ResolutionPolicy& in_policy)
{
    const Core::PixelRect rect        = get_pixel_rect(in_rect);
    const Core::PixelRect scaled_rect = in_policy.scale_rect(rect);

    return get_rect(scaled_rect);
}
