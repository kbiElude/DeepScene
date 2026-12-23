/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_texture_twin_table.h"

#include "common/vtable.h"

Stereo::ConverterDLL::D3D9TextureTwinTable::D3D9TextureTwinTable()
{
    /* Stub */
}

void Stereo::ConverterDLL::D3D9TextureTwinTable::bind_eye(const D3D9DriverFunctions&                   in_functions,
                                                          Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                          const Analysis::Recipe::Eye&                 in_eye)
{
    const bool is_right_eye = (in_eye == Analysis::Recipe::Eye::RIGHT);

    if (m_twin_by_surface_map.empty() == false)
    {
        for (uint32_t n_sampler = 0;
                      n_sampler < N_SAMPLERS;
                    ++n_sampler)
        {
            Sampler& sampler = m_sampler_array[n_sampler];

            if (sampler.twin_ptr      != nullptr      &&
                sampler.is_twin_bound != is_right_eye)
            {
                void* const texture_ptr = (is_right_eye) ? sampler.twin_ptr
                                                         : sampler.texture_ptr;

                in_functions.set_texture_func_ptr(in_device_ptr,
                                                  n_sampler,
                                                  static_cast<Interception::Hooks::D3D9::IDirect3DBaseTexture9*>(texture_ptr) );

                sampler.is_twin_bound = is_right_eye;
            }
        }
    }
}

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::ConverterDLL::D3D9TextureTwinTable::create_twin_surface_ptr(const D3D9DriverFunctions&                    in_functions,
                                                                                                                  Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                                                                                                                  Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr,
                                                                                                                  std::string*                                  out_error_ptr)
{
    /* IID_IDirect3DTexture9 */
    constexpr GUID TEXTURE_INTERFACE_ID = {0x85C31227, 0x3DE5, 0x4F00, {0x9B, 0x3A, 0xF1, 0x1A, 0xC3, 0x8C, 0x18, 0xB5}};

    void*                                               container_ptr = nullptr;
    Interception::Hooks::D3D9::D3DSURFACE_DESC          description   = {};
    HRESULT                                             hresult       = 0;
    Interception::Hooks::D3D9::IDirect3DSurface9*       result_ptr    = find_twin_surface_ptr(in_surface_ptr);
    Twin                                                twin;

    if (result_ptr != nullptr)
    {
        goto end;
    }

    hresult = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETCONTAINER>(in_surface_ptr,
                                                                                                            Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETCONTAINER)(in_surface_ptr,
                                                                                                                                                                                    TEXTURE_INTERFACE_ID,
                                                                                                                                                                                   &container_ptr);

    if (FAILED(hresult) )
    {
        *out_error_ptr = "The application copies its picture to a surface that is not that of a texture";

        goto end;
    }

    /* The table keeps the reference. */
    twin.original_ptr = static_cast<Interception::Hooks::D3D9::IDirect3DTexture9*>(container_ptr);

    if (APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETLEVELCOUNT>(twin.original_ptr,
                                                                                                       Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETLEVELCOUNT)(twin.original_ptr) != 1)
    {
        *out_error_ptr = "The application copies its picture to a texture that has more than one level";

        goto end;
    }

    APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETDESC>(in_surface_ptr,
                                                                                             Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)(in_surface_ptr,
                                                                                                                                                               &description);

    hresult = in_functions.create_texture_func_ptr(in_device_ptr,
                                                   description.Width,
                                                   description.Height,
                                                   1, /* Levels */
                                                   description.Usage,
                                                   description.Format,
                                                   description.Pool,
                                                  &twin.texture_ptr,
                                                   nullptr); /* pSharedHandle */

    if (SUCCEEDED(hresult) )
    {
        hresult = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETSURFACELEVEL>(twin.texture_ptr,
                                                                                                                   Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL)(twin.texture_ptr,
                                                                                                                                                                                              0, /* Level */
                                                                                                                                                                                             &twin.surface_ptr);
    }

    if (SUCCEEDED(hresult) )
    {
        hresult = in_functions.stretch_rect_func_ptr(in_device_ptr,
                                                     in_surface_ptr,
                                                     nullptr, /* pSourceRect */
                                                     twin.surface_ptr,
                                                     nullptr, /* pDestRect   */
                                                     Interception::Hooks::D3D9::D3DTEXF_NONE);
    }

    if (FAILED(hresult) )
    {
        *out_error_ptr = "The device cannot make a texture for the right eye";

        goto end;
    }

    m_twin_by_surface_map[in_surface_ptr]    = twin;
    m_twin_by_texture_map[twin.original_ptr] = twin.texture_ptr;
    result_ptr                               = twin.surface_ptr;

    for (auto& sampler : m_sampler_array)
    {
        if (sampler.texture_ptr == twin.original_ptr)
        {
            sampler.twin_ptr = twin.texture_ptr;
        }
    }

end:
    if (result_ptr == nullptr)
    {
        for (void* const object_ptr : {static_cast<void*>(twin.original_ptr), static_cast<void*>(twin.surface_ptr), static_cast<void*>(twin.texture_ptr)})
        {
            if (object_ptr != nullptr)
            {
                APIInterceptor::release_object(object_ptr);
            }
        }
    }

    return result_ptr;
}

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::ConverterDLL::D3D9TextureTwinTable::find_twin_surface_ptr(const void* in_surface_ptr) const
{
    const auto iterator = m_twin_by_surface_map.find(in_surface_ptr);

    return (iterator != m_twin_by_surface_map.end() ) ? iterator->second.surface_ptr
                                                      : nullptr;
}

uint32_t Stereo::ConverterDLL::D3D9TextureTwinTable::get_n_twins() const
{
    return static_cast<uint32_t>(m_twin_by_surface_map.size() );
}

bool Stereo::ConverterDLL::D3D9TextureTwinTable::has_twin(const void* in_texture_ptr) const
{
    return (m_twin_by_texture_map.find(in_texture_ptr) != m_twin_by_texture_map.end() );
}

bool Stereo::ConverterDLL::D3D9TextureTwinTable::on_texture_set(const uint32_t& in_sampler,
                                                                void*           in_texture_ptr)
{
    const auto  iterator = m_twin_by_texture_map.find(in_texture_ptr);
    void* const twin_ptr = (iterator != m_twin_by_texture_map.end() ) ? iterator->second
                                                                      : nullptr;

    if (in_sampler < N_SAMPLERS)
    {
        Sampler& sampler = m_sampler_array[in_sampler];

        sampler.is_twin_bound = false;
        sampler.texture_ptr   = in_texture_ptr;
        sampler.twin_ptr      = twin_ptr;
    }

    return (in_sampler < N_SAMPLERS ||
            twin_ptr   == nullptr);
}

void Stereo::ConverterDLL::D3D9TextureTwinTable::release()
{
    for (auto& twin_pair : m_twin_by_surface_map)
    {
        APIInterceptor::release_object(twin_pair.second.original_ptr);
        APIInterceptor::release_object(twin_pair.second.surface_ptr);
        APIInterceptor::release_object(twin_pair.second.texture_ptr);
    }

    m_sampler_array.fill(Sampler() );

    m_twin_by_surface_map.clear();
    m_twin_by_texture_map.clear();
}
