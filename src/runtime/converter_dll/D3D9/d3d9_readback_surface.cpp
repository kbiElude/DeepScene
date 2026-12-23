/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_readback_surface.h"

#include "common/vtable.h"

Stereo::ConverterDLL::D3D9ReadbackSurface::D3D9ReadbackSurface()
    :m_description(),
     m_is_locked  (false),
     m_surface_ptr(nullptr)
{
    /* Stub */
}

Stereo::ConverterDLL::D3D9ReadbackSurface::~D3D9ReadbackSurface()
{
    release();
}

const Interception::Hooks::D3D9::D3DSURFACE_DESC& Stereo::ConverterDLL::D3D9ReadbackSurface::get_description() const
{
    return m_description;
}

bool Stereo::ConverterDLL::D3D9ReadbackSurface::lock(const uint8_t** out_pixel_ptr_ptr,
                                                     uint32_t*       out_pitch_ptr)
{
    const auto                                lock_rect_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_LOCKRECT>(m_surface_ptr,
                                                                                                                                                             Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_LOCKRECT);
    Interception::Hooks::D3D9::D3DLOCKED_RECT locked_rect        = {};

    const HRESULT hresult = lock_rect_func_ptr(m_surface_ptr,
                                              &locked_rect,
                                               nullptr, /* pRect */
                                               Interception::Hooks::D3D9::D3DLOCK_READONLY);

    if (SUCCEEDED(hresult) )
    {
        *out_pitch_ptr     = static_cast<uint32_t>(locked_rect.Pitch);
        *out_pixel_ptr_ptr = static_cast<const uint8_t*>(locked_rect.pBits);
        m_is_locked        = true;
    }

    return m_is_locked;
}

void Stereo::ConverterDLL::D3D9ReadbackSurface::release()
{
    unlock();

    if (m_surface_ptr != nullptr)
    {
        APIInterceptor::release_object(m_surface_ptr);

        m_surface_ptr = nullptr;
    }
}

bool Stereo::ConverterDLL::D3D9ReadbackSurface::request_copy(const D3D9DriverFunctions&                    in_functions,
                                                             Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                                                             Interception::Hooks::D3D9::IDirect3DSurface9* in_render_target_ptr)
{
    Interception::Hooks::D3D9::D3DSURFACE_DESC description         = {};
    const auto                                 get_desc_func_ptr   = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETDESC>(in_render_target_ptr,
                                                                                                                                                              Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC);
    bool                                       is_surface_reusable = false;

    HRESULT hresult = get_desc_func_ptr(in_render_target_ptr,
                                       &description);

    if (FAILED(hresult) )
    {
        goto end;
    }

    is_surface_reusable = (m_surface_ptr        != nullptr            &&
                           m_description.Format == description.Format &&
                           m_description.Height == description.Height &&
                           m_description.Width  == description.Width);

    if (is_surface_reusable == false)
    {
        release();

        hresult = in_functions.create_offscreen_plain_surface_func_ptr(in_device_ptr,
                                                                       description.Width,
                                                                       description.Height,
                                                                       description.Format,
                                                                       Interception::Hooks::D3D9::D3DPOOL_SYSTEMMEM,
                                                                      &m_surface_ptr,
                                                                       nullptr); /* pSharedHandle */

        if (FAILED(hresult) )
        {
            m_surface_ptr = nullptr;

            goto end;
        }

        m_description = description;
    }

    hresult = in_functions.get_render_target_data_func_ptr(in_device_ptr,
                                                           in_render_target_ptr,
                                                           m_surface_ptr);

end:
    return SUCCEEDED(hresult);
}

void Stereo::ConverterDLL::D3D9ReadbackSurface::unlock()
{
    if (m_is_locked)
    {
        const auto unlock_rect_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_UNLOCKRECT>(m_surface_ptr,
                                                                                                                                      Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_UNLOCKRECT);

        unlock_rect_func_ptr(m_surface_ptr);

        m_is_locked = false;
    }
}
