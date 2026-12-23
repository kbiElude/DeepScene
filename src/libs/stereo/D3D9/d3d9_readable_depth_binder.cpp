/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_readable_depth_binder.h"

#include "common/vtable.h"

Stereo::D3D9::D3D9ReadableDepthBinder::D3D9ReadableDepthBinder()
{
    /* Stub */
}

Stereo::D3D9::D3D9ReadableDepthBinder::~D3D9ReadableDepthBinder()
{
    release();
}

bool Stereo::D3D9::D3D9ReadableDepthBinder::bind(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                 std::string*                                 out_error_ptr)
{
    Interception::Hooks::D3D9::D3DSURFACE_DESC           description = {};
    bool                                                 result      = true;
    Interception::Hooks::D3D9::IDirect3DSurface9* const  surface_ptr = get_bound_surface_ptr(in_device_ptr);

    if (surface_ptr != nullptr)
    {
        const auto get_description_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETDESC>(surface_ptr,
                                                                                                                                       Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC);

        get_description_func_ptr(surface_ptr,
                                &description);

        bool is_twin = false;

        for (const auto& twin_pair : m_twin_map)
        {
            is_twin |= (twin_pair.second.surface_ptr == surface_ptr);
        }

        if (is_twin == false)
        {
            Twin& twin = m_twin_map[surface_ptr];

            /* A new surface can be at the address of one that is gone. */
            const bool is_usable = (twin.surface_ptr != nullptr                 &&
                                    is_same_kind(twin.original_description,
                                                 description) );

            if (is_usable == false)
            {
                release_twin(&twin);

                result = create_twin(in_device_ptr,
                                     description,
                                    &twin,
                                     out_error_ptr);
            }

            if (result)
            {
                const auto set_surface_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE>(in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE);

                const HRESULT hresult = set_surface_func_ptr(in_device_ptr,
                                                             twin.surface_ptr);

                result = (hresult >= 0);

                if (result == false)
                {
                    *out_error_ptr = "The device does not take a depth buffer that can be read.";
                }
            }

            if (result == false)
            {
                release_twin(&twin);

                m_twin_map.erase(surface_ptr);
            }
        }

        APIInterceptor::release_object(surface_ptr);
    }

    return result;
}

bool Stereo::D3D9::D3D9ReadableDepthBinder::create_readable_depth_buffer(Interception::Hooks::D3D9::IDirect3DDevice9*   in_device_ptr,
                                                                         const uint32_t&                                in_width,
                                                                         const uint32_t&                                in_height,
                                                                         Interception::Hooks::D3D9::IDirect3DSurface9** out_surface_ptr_ptr,
                                                                         Interception::Hooks::D3D9::IDirect3DTexture9** out_texture_ptr_ptr,
                                                                         std::string*                                   out_error_ptr)
{
    /* The format INTZ, which the drivers of all vendors have beside those of Direct3D: 24 bits of depth and 8 of stencil, in a texture. */
    constexpr uint32_t READABLE_DEPTH_FORMAT = MAKEFOURCC('I', 'N', 'T', 'Z');

    const auto create_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATETEXTURE>(in_device_ptr,
                                                                                                                               Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATETEXTURE);
    HRESULT    hresult         = create_func_ptr(in_device_ptr,
                                                 in_width,
                                                 in_height,
                                                 1, /* Levels */
                                                 Interception::Hooks::D3D9::D3DUSAGE_DEPTHSTENCIL,
                                                 static_cast<Interception::Hooks::D3D9::D3DFORMAT>(READABLE_DEPTH_FORMAT),
                                                 Interception::Hooks::D3D9::D3DPOOL_DEFAULT,
                                                 out_texture_ptr_ptr,
                                                 nullptr); /* pSharedHandle */

    if (hresult >= 0)
    {
        const auto get_surface_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETSURFACELEVEL>(*out_texture_ptr_ptr,
                                                                                                                                           Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL);

        hresult = get_surface_func_ptr(*out_texture_ptr_ptr,
                                       0, /* Level */
                                       out_surface_ptr_ptr);
    }

    if (hresult < 0)
    {
        *out_error_ptr = "The graphics card cannot make a depth buffer that can be read (the format INTZ), so the depth cannot be measured.";
    }

    return (hresult >= 0);
}

bool Stereo::D3D9::D3D9ReadableDepthBinder::create_twin(Interception::Hooks::D3D9::IDirect3DDevice9*      in_device_ptr,
                                                        const Interception::Hooks::D3D9::D3DSURFACE_DESC& in_description,
                                                        Twin*                                             out_twin_ptr,
                                                        std::string*                                      out_error_ptr) const
{
    bool result = false;

    if (in_description.MultiSampleType != Interception::Hooks::D3D9::D3DMULTISAMPLE_NONE)
    {
        *out_error_ptr = "The depth buffer of the application is multisampled, so its depth cannot be measured.";
    }
    else
    {
        out_twin_ptr->original_description = in_description;
        result                             = create_readable_depth_buffer(in_device_ptr,
                                                                          in_description.Width,
                                                                          in_description.Height,
                                                                         &out_twin_ptr->surface_ptr,
                                                                         &out_twin_ptr->texture_ptr,
                                                                          out_error_ptr);
    }

    return result;
}

Interception::Hooks::D3D9::IDirect3DTexture9* Stereo::D3D9::D3D9ReadableDepthBinder::find_bound_texture_ptr(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                                                                            Interception::Hooks::D3D9::D3DSURFACE_DESC*  out_description_ptr) const
{
    Interception::Hooks::D3D9::IDirect3DTexture9*       result_ptr  = nullptr;
    Interception::Hooks::D3D9::IDirect3DSurface9* const surface_ptr = get_bound_surface_ptr(in_device_ptr);

    if (surface_ptr != nullptr)
    {
        for (const auto& twin_pair : m_twin_map)
        {
            const Twin& twin = twin_pair.second;

            if (twin.surface_ptr == surface_ptr)
            {
                *out_description_ptr = twin.original_description;
                result_ptr           = twin.texture_ptr;

                break;
            }
        }

        APIInterceptor::release_object(surface_ptr);
    }

    return result_ptr;
}

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::D3D9::D3D9ReadableDepthBinder::get_bound_surface_ptr(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr)
{
    const auto                                    get_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE>(in_device_ptr,
                                                                                                                                                                       Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE);
    Interception::Hooks::D3D9::IDirect3DSurface9* result_ptr   = nullptr;

    const HRESULT hresult = get_func_ptr(in_device_ptr,
                                        &result_ptr);

    return (hresult >= 0) ? result_ptr
                          : nullptr;
}

bool Stereo::D3D9::D3D9ReadableDepthBinder::is_same_kind(const Interception::Hooks::D3D9::D3DSURFACE_DESC& in_description_a,
                                                         const Interception::Hooks::D3D9::D3DSURFACE_DESC& in_description_b)
{
    return (in_description_a.Format          == in_description_b.Format          &&
            in_description_a.Height          == in_description_b.Height          &&
            in_description_a.MultiSampleType == in_description_b.MultiSampleType &&
            in_description_a.Width           == in_description_b.Width);
}

void Stereo::D3D9::D3D9ReadableDepthBinder::release()
{
    for (auto& twin_pair : m_twin_map)
    {
        release_twin(&twin_pair.second);
    }

    m_twin_map.clear();
}

void Stereo::D3D9::D3D9ReadableDepthBinder::release_twin(Twin* inout_twin_ptr)
{
    if (inout_twin_ptr->surface_ptr != nullptr)
    {
        APIInterceptor::release_object(inout_twin_ptr->surface_ptr);
    }

    if (inout_twin_ptr->texture_ptr != nullptr)
    {
        APIInterceptor::release_object(inout_twin_ptr->texture_ptr);
    }

    *inout_twin_ptr = Twin();
}
