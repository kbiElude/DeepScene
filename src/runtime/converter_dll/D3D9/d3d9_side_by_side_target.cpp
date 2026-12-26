/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_side_by_side_target.h"

#include "common/vtable.h"
#include "D3D9/d3d9_readback_surface.h"
#include "pixel_row_writer.h"
#include "stereo/D3D9/d3d9_readable_depth_binder.h"
#include "stereo/D3D9/d3d9_rect_converter.h"
#include <algorithm>

Stereo::ConverterDLL::D3D9SideBySideTarget::D3D9SideBySideTarget()
    :m_back_buffer_height(0),
     m_back_buffer_ptr   (nullptr),
     m_back_buffer_width (0),
     m_color_surface_ptr (nullptr),
     m_device_ptr        (nullptr),
     m_eye_height        (0),
     m_eye_width         (0),
     m_format            (Interception::Hooks::D3D9::D3DFMT_UNKNOWN)
{
    /* Stub */
}

Stereo::ConverterDLL::D3D9SideBySideTarget::~D3D9SideBySideTarget()
{
    /* The device may be gone by now, and its objects with it: release() is for the owner to call. */
}

bool Stereo::ConverterDLL::D3D9SideBySideTarget::copy_eyes(Interception::Hooks::D3D9::IDirect3DSurface9* in_left_surface_ptr,
                                                           Interception::Hooks::D3D9::IDirect3DSurface9* in_right_surface_ptr,
                                                           const Stereo::Core::PixelRect&                in_picture,
                                                           const bool&                                   in_is_stretched,
                                                           std::string*                                  out_error_ptr) const
{
    const auto    filter        = (in_is_stretched) ? Interception::Hooks::D3D9::D3DTEXF_LINEAR
                                                    : Interception::Hooks::D3D9::D3DTEXF_NONE;
    const RECT    left_rect     = Stereo::D3D9::D3D9RectConverter::get_rect(in_picture);
    const LONG    right_offset  = static_cast<LONG>(m_eye_width);
    const RECT    right_rect    = {left_rect.left  + right_offset,
                                   left_rect.top,
                                   left_rect.right + right_offset,
                                   left_rect.bottom};
    const HRESULT left_hresult  = m_functions.stretch_rect_func_ptr(m_device_ptr,
                                                                    in_left_surface_ptr,
                                                                    nullptr, /* pSourceRect */
                                                                    m_color_surface_ptr,
                                                                   &left_rect,
                                                                    filter);
    const HRESULT right_hresult = m_functions.stretch_rect_func_ptr(m_device_ptr,
                                                                    in_right_surface_ptr,
                                                                    nullptr, /* pSourceRect */
                                                                    m_color_surface_ptr,
                                                                   &right_rect,
                                                                    filter);
    const bool    result        = (SUCCEEDED(left_hresult)  &&
                                   SUCCEEDED(right_hresult) );

    if (result == false)
    {
        *out_error_ptr = "The device cannot copy the pictures of the eyes next to each other";
    }

    return result;
}

bool Stereo::ConverterDLL::D3D9SideBySideTarget::copy_to_back_buffer(const Stereo::Core::PixelRect& in_picture) const
{
    const bool    is_same_size = (in_picture.height == m_back_buffer_height &&
                                  in_picture.width  == m_back_buffer_width);
    const auto    filter       = (is_same_size) ? Interception::Hooks::D3D9::D3DTEXF_NONE
                                                : Interception::Hooks::D3D9::D3DTEXF_LINEAR;
    const RECT    left_rect    = Stereo::D3D9::D3D9RectConverter::get_rect(in_picture);
    const HRESULT hresult      = m_functions.stretch_rect_func_ptr(m_device_ptr,
                                                                   m_color_surface_ptr,
                                                                  &left_rect,
                                                                   m_back_buffer_ptr,
                                                                   nullptr, /* pDestRect */
                                                                   filter);

    return SUCCEEDED(hresult);
}

bool Stereo::ConverterDLL::D3D9SideBySideTarget::create(const uint32_t& in_eye_width,
                                                        const uint32_t& in_eye_height,
                                                        std::string*    out_error_ptr)
{
    const uint32_t width   = in_eye_width * 2;
    const HRESULT  hresult = m_functions.create_render_target_func_ptr(m_device_ptr,
                                                                       width,
                                                                       in_eye_height,
                                                                       m_format,
                                                                       Interception::Hooks::D3D9::D3DMULTISAMPLE_NONE,
                                                                       0,     /* MultisampleQuality */
                                                                       FALSE, /* Lockable           */
                                                                      &m_color_surface_ptr,
                                                                       nullptr); /* pSharedHandle */
    const bool     result  = SUCCEEDED(hresult);

    m_eye_height = in_eye_height;
    m_eye_width  = in_eye_width;

    if (result == false)
    {
        m_color_surface_ptr = nullptr;
        *out_error_ptr      = "The device cannot make a render target of "  +
                              std::to_string(width)                         +
                              " x "                                         +
                              std::to_string(in_eye_height)                 +
                              " pixels, which the images of both eyes need";
    }

    return result;
}

bool Stereo::ConverterDLL::D3D9SideBySideTarget::find_back_buffer(const D3D9DriverFunctions&                   in_functions,
                                                                  Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                                  std::string*                                 out_error_ptr)
{
    Interception::Hooks::D3D9::D3DSURFACE_DESC description = {};
    HRESULT                                    hresult     = 0;
    bool                                       result      = false;

    release();

    m_device_ptr = in_device_ptr;
    m_functions  = in_functions;

    hresult = m_functions.get_back_buffer_func_ptr(m_device_ptr,
                                                   0, /* iSwapChain  */
                                                   0, /* iBackBuffer */
                                                   Interception::Hooks::D3D9::D3DBACKBUFFER_TYPE_MONO,
                                                  &m_back_buffer_ptr);

    if (FAILED(hresult) )
    {
        *out_error_ptr = "The device does not hand out its back buffer";

        goto end;
    }

    /* The device keeps its back buffer. */
    APIInterceptor::release_object(m_back_buffer_ptr);

    APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETDESC>(m_back_buffer_ptr,
                                                                                             Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)(m_back_buffer_ptr,
                                                                                                                                                               &description);

    if (description.MultiSampleType != Interception::Hooks::D3D9::D3DMULTISAMPLE_NONE)
    {
        *out_error_ptr = "The back buffer is multisampled, which the converter does not support for Direct3D 9";

        goto end;
    }

    m_back_buffer_height = description.Height;
    m_back_buffer_width  = description.Width;
    m_format             = description.Format;
    result               = true;

end:
    return result;
}

Interception::Hooks::D3D9::IDirect3DTexture9* Stereo::ConverterDLL::D3D9SideBySideTarget::find_depth_texture_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_depth_surface_ptr,
                                                                                                                 uint32_t*                                     out_width_ptr,
                                                                                                                 uint32_t*                                     out_height_ptr) const
{
    Interception::Hooks::D3D9::IDirect3DTexture9* result_ptr    = nullptr;
    const auto                                    twin_iterator = m_depth_twin_map.find(in_depth_surface_ptr);

    if (twin_iterator != m_depth_twin_map.end() )
    {
        *out_height_ptr = twin_iterator->second.height;
        *out_width_ptr  = twin_iterator->second.width;
        result_ptr      = twin_iterator->second.texture_ptr;
    }

    return result_ptr;
}

uint32_t Stereo::ConverterDLL::D3D9SideBySideTarget::get_back_buffer_height() const
{
    return m_back_buffer_height;
}

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::ConverterDLL::D3D9SideBySideTarget::get_back_buffer_ptr() const
{
    return m_back_buffer_ptr;
}

uint32_t Stereo::ConverterDLL::D3D9SideBySideTarget::get_back_buffer_width() const
{
    return m_back_buffer_width;
}

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::ConverterDLL::D3D9SideBySideTarget::get_color_surface_ptr() const
{
    return m_color_surface_ptr;
}

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::ConverterDLL::D3D9SideBySideTarget::get_depth_surface_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_depth_surface_ptr,
                                                                                                                std::string*                                  out_error_ptr)
{
    DepthTwin& twin = m_depth_twin_map[in_depth_surface_ptr];

    if (twin.surface_ptr == nullptr)
    {
        Interception::Hooks::D3D9::D3DSURFACE_DESC description = {};

        APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETDESC>(in_depth_surface_ptr,
                                                                                                 Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)(in_depth_surface_ptr,
                                                                                                                                                                   &description);

        /* A depth buffer must not be smaller than the render target. */
        const uint32_t eye_height = (std::max)(m_eye_height,
                                               description.Height);
        const uint32_t eye_width  = (std::max)(m_eye_width,
                                               description.Width);
        const uint32_t width      = eye_width * 2;

        if (Stereo::D3D9::D3D9ReadableDepthBinder::create_readable_depth_buffer(m_device_ptr,
                                                                                width,
                                                                                eye_height,
                                                                               &twin.surface_ptr,
                                                                               &twin.texture_ptr,
                                                                                out_error_ptr) )
        {
            twin.height       = eye_height;
            twin.original_ptr = in_depth_surface_ptr;
            twin.width        = width;

            APIInterceptor::add_object_reference(in_depth_surface_ptr);
        }
    }

    return twin.surface_ptr;
}

uint32_t Stereo::ConverterDLL::D3D9SideBySideTarget::get_eye_height() const
{
    return m_eye_height;
}

uint32_t Stereo::ConverterDLL::D3D9SideBySideTarget::get_eye_width() const
{
    return m_eye_width;
}

bool Stereo::ConverterDLL::D3D9SideBySideTarget::is_back_buffer(const void* in_surface_ptr) const
{
    return (in_surface_ptr != nullptr &&
            in_surface_ptr == m_back_buffer_ptr);
}

bool Stereo::ConverterDLL::D3D9SideBySideTarget::read_pixels(std::vector<uint8_t>* out_pixel_u8_vec_ptr) const
{
    const uint32_t       format           = static_cast<uint32_t>(m_format); /* a format that a back buffer can have is the same in Direct3D 8 */
    bool                 is_locked        = false;
    uint32_t             pitch            = 0;
    const uint8_t*       pixel_ptr        = nullptr;
    D3D9ReadbackSurface  readback_surface;
    bool                 result           = false;
    std::vector<uint8_t> scratch_u8_vec;
    const uint32_t       width            = m_eye_width * 2;

    const bool is_requested = readback_surface.request_copy(m_functions,
                                                            m_device_ptr,
                                                            m_color_surface_ptr);

    if (is_requested)
    {
        is_locked = readback_surface.lock(&pixel_ptr,
                                          &pitch);
    }

    if (is_locked)
    {
        const uint32_t output_pitch = width * static_cast<uint32_t>(sizeof(uint32_t) );

        out_pixel_u8_vec_ptr->resize(static_cast<size_t>(output_pitch) * m_eye_height);

        result = PixelRowWriter::write_eye(format,
                                           width,
                                           m_eye_height,
                                           pixel_ptr,
                                           pitch,
                                           0, /* in_eye */
                                           out_pixel_u8_vec_ptr->data(),
                                           output_pitch,
                                          &scratch_u8_vec);
    }

    return result;
}

void Stereo::ConverterDLL::D3D9SideBySideTarget::release()
{
    for (auto& twin_pair : m_depth_twin_map)
    {
        for (void* const object_ptr : {static_cast<void*>(twin_pair.second.original_ptr), static_cast<void*>(twin_pair.second.surface_ptr), static_cast<void*>(twin_pair.second.texture_ptr)})
        {
            if (object_ptr != nullptr)
            {
                APIInterceptor::release_object(object_ptr);
            }
        }
    }

    if (m_color_surface_ptr != nullptr)
    {
        APIInterceptor::release_object(m_color_surface_ptr);
    }

    m_back_buffer_ptr   = nullptr;
    m_color_surface_ptr = nullptr;

    m_depth_twin_map.clear();
}
