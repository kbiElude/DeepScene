/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_eye_texture_table.h"

#include "common/vtable.h"

Stereo::ConverterDLL::D3D9EyeTextureTable::EyeSurfaces::EyeSurfaces()
    :policy           (Stereo::Core::ResolutionPolicy::get_min_scale() ),
     surface_ptr_array()
{
    /* Stub */
}

Stereo::ConverterDLL::D3D9EyeTextureTable::D3D9EyeTextureTable()
{
    /* Stub */
}

void Stereo::ConverterDLL::D3D9EyeTextureTable::bind_application_textures(const D3D9DriverFunctions&                   in_functions,
                                                                          Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr)
{
    for (uint32_t n_sampler = 0;
                  n_sampler < N_SAMPLERS;
                ++n_sampler)
    {
        Sampler& sampler = m_sampler_array[n_sampler];

        bind_texture(in_functions,
                     in_device_ptr,
                     n_sampler,
                     sampler.texture_ptr,
                    &sampler);
    }
}

void Stereo::ConverterDLL::D3D9EyeTextureTable::bind_eye(const D3D9DriverFunctions&                   in_functions,
                                                         Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                         const Analysis::Recipe::Eye&                 in_eye)
{
    const size_t n_eye = (in_eye == Analysis::Recipe::Eye::LEFT) ? 0
                                                                 : 1;

    if (m_entry_by_surface_map.empty() == false)
    {
        for (uint32_t n_sampler = 0;
                      n_sampler < N_SAMPLERS;
                    ++n_sampler)
        {
            Sampler& sampler = m_sampler_array[n_sampler];

            if (sampler.eye_textures_ptr != nullptr)
            {
                void* const eye_texture_ptr = (*sampler.eye_textures_ptr)[n_eye];

                bind_texture(in_functions,
                             in_device_ptr,
                             n_sampler,
                             eye_texture_ptr,
                            &sampler);
            }
        }
    }
}

void Stereo::ConverterDLL::D3D9EyeTextureTable::bind_texture(const D3D9DriverFunctions&                   in_functions,
                                                             Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                             const uint32_t&                              in_n_sampler,
                                                             void*                                        in_texture_ptr,
                                                             Sampler*                                     inout_sampler_ptr)
{
    if (inout_sampler_ptr->bound_texture_ptr != in_texture_ptr)
    {
        in_functions.set_texture_func_ptr(in_device_ptr,
                                          in_n_sampler,
                                          static_cast<Interception::Hooks::D3D9::IDirect3DBaseTexture9*>(in_texture_ptr) );

        inout_sampler_ptr->bound_texture_ptr = in_texture_ptr;
    }
}

const Stereo::ConverterDLL::D3D9EyeTextureTable::EyeSurfaces* Stereo::ConverterDLL::D3D9EyeTextureTable::create_surfaces_ptr(const D3D9DriverFunctions&                    in_functions,
                                                                                                                             Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                                                                                                                             Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr,
                                                                                                                             const Stereo::Core::ResolutionPolicy&         in_policy,
                                                                                                                             std::string*                                  out_error_ptr)
{
    /* IID_IDirect3DTexture9 */
    constexpr GUID TEXTURE_INTERFACE_ID = {0x85C31227, 0x3DE5, 0x4F00, {0x9B, 0x3A, 0xF1, 0x1A, 0xC3, 0x8C, 0x18, 0xB5}};

    void*                                      container_ptr = nullptr;
    const auto                                 copy_filter   = (in_policy.is_identity() ) ? Interception::Hooks::D3D9::D3DTEXF_NONE
                                                                                          : Interception::Hooks::D3D9::D3DTEXF_LINEAR;
    Interception::Hooks::D3D9::D3DSURFACE_DESC description   = {};
    Entry                                      entry;
    HRESULT                                    hresult       = 0;
    const EyeSurfaces*                         result_ptr    = find_surfaces_ptr(in_surface_ptr);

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
    entry.eye_surfaces.policy = in_policy;
    entry.original_ptr        = static_cast<Interception::Hooks::D3D9::IDirect3DTexture9*>(container_ptr);

    if (APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETLEVELCOUNT>(entry.original_ptr,
                                                                                                       Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETLEVELCOUNT)(entry.original_ptr) != 1)
    {
        *out_error_ptr = "The application copies its picture to a texture that has more than one level";

        goto end;
    }

    APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETDESC>(in_surface_ptr,
                                                                                             Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)(in_surface_ptr,
                                                                                                                                                               &description);

    for (size_t n_eye = 0;
                n_eye < entry.eye_textures.size();
              ++n_eye)
    {
        const bool is_original_used = (n_eye == 0               &&
                                       in_policy.is_identity() );

        if (is_original_used)
        {
            entry.eye_surfaces.surface_ptr_array[n_eye] = in_surface_ptr;
            entry.eye_textures                  [n_eye] = entry.original_ptr;

            /* The entry holds a reference to each of its objects, whatever they are. */
            APIInterceptor::add_object_reference(in_surface_ptr);
            APIInterceptor::add_object_reference(entry.original_ptr);
        }
        else
        {
            const uint32_t height = in_policy.scale_extent(description.Height);
            const uint32_t width  = in_policy.scale_extent(description.Width);

            hresult = in_functions.create_texture_func_ptr(in_device_ptr,
                                                           width,
                                                           height,
                                                           1, /* Levels */
                                                           description.Usage,
                                                           description.Format,
                                                           description.Pool,
                                                          &entry.eye_textures[n_eye],
                                                           nullptr); /* pSharedHandle */

            if (SUCCEEDED(hresult) )
            {
                hresult = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETSURFACELEVEL>(entry.eye_textures[n_eye],
                                                                                                                           Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL)(entry.eye_textures[n_eye],
                                                                                                                                                                                                      0, /* Level */
                                                                                                                                                                                                     &entry.eye_surfaces.surface_ptr_array[n_eye]);
            }

            if (SUCCEEDED(hresult) )
            {
                hresult = in_functions.stretch_rect_func_ptr(in_device_ptr,
                                                             in_surface_ptr,
                                                             nullptr, /* pSourceRect */
                                                             entry.eye_surfaces.surface_ptr_array[n_eye],
                                                             nullptr, /* pDestRect   */
                                                             copy_filter);
            }

            if (FAILED(hresult) )
            {
                *out_error_ptr = "The device cannot make a texture for each eye";

                goto end;
            }
        }
    }

    {
        const Entry& kept_entry = (m_entry_by_surface_map[in_surface_ptr] = entry);

        m_eye_textures_by_texture_map[entry.original_ptr] = &kept_entry.eye_textures;
        result_ptr                                        = &kept_entry.eye_surfaces;

        for (auto& sampler : m_sampler_array)
        {
            if (sampler.texture_ptr == entry.original_ptr)
            {
                sampler.eye_textures_ptr = &kept_entry.eye_textures;
            }
        }
    }

end:
    if (result_ptr == nullptr)
    {
        release_entry(entry);
    }

    return result_ptr;
}

const Stereo::ConverterDLL::D3D9EyeTextureTable::EyeSurfaces* Stereo::ConverterDLL::D3D9EyeTextureTable::find_surfaces_ptr(const void* in_surface_ptr) const
{
    const auto iterator = m_entry_by_surface_map.find(in_surface_ptr);

    return (iterator != m_entry_by_surface_map.end() ) ? &iterator->second.eye_surfaces
                                                       : nullptr;
}

uint32_t Stereo::ConverterDLL::D3D9EyeTextureTable::get_n_textures() const
{
    return static_cast<uint32_t>(m_entry_by_surface_map.size() );
}

bool Stereo::ConverterDLL::D3D9EyeTextureTable::has_eye_textures(const void* in_texture_ptr) const
{
    return (m_eye_textures_by_texture_map.find(in_texture_ptr) != m_eye_textures_by_texture_map.end() );
}

bool Stereo::ConverterDLL::D3D9EyeTextureTable::on_texture_set(const uint32_t& in_sampler,
                                                               void*           in_texture_ptr)
{
    const auto               iterator         = m_eye_textures_by_texture_map.find(in_texture_ptr);
    const EyeTextures* const eye_textures_ptr = (iterator != m_eye_textures_by_texture_map.end() ) ? iterator->second
                                                                                                   : nullptr;

    if (in_sampler < N_SAMPLERS)
    {
        Sampler& sampler = m_sampler_array[in_sampler];

        /* The call of the application is made as it is. */
        sampler.bound_texture_ptr = in_texture_ptr;
        sampler.eye_textures_ptr  = eye_textures_ptr;
        sampler.texture_ptr       = in_texture_ptr;
    }

    return (in_sampler       < N_SAMPLERS ||
            eye_textures_ptr == nullptr);
}

void Stereo::ConverterDLL::D3D9EyeTextureTable::release()
{
    for (const auto& entry_pair : m_entry_by_surface_map)
    {
        release_entry(entry_pair.second);
    }

    m_sampler_array.fill(Sampler() );

    m_entry_by_surface_map.clear       ();
    m_eye_textures_by_texture_map.clear();
}

void Stereo::ConverterDLL::D3D9EyeTextureTable::release_entry(const Entry& in_entry)
{
    const std::array<void*, 5> object_ptr_array =
    { {
        in_entry.eye_surfaces.surface_ptr_array[0],
        in_entry.eye_surfaces.surface_ptr_array[1],
        in_entry.eye_textures                  [0],
        in_entry.eye_textures                  [1],
        in_entry.original_ptr
    } };

    for (void* const object_ptr : object_ptr_array)
    {
        if (object_ptr != nullptr)
        {
            APIInterceptor::release_object(object_ptr);
        }
    }
}
