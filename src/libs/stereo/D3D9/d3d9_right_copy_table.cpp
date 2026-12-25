/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_right_copy_table.h"

#include "common/vtable.h"
#include <utility>

Stereo::D3D9::D3D9RightCopyTable::D3D9RightCopyTable()
{
    /* Stub */
}

Stereo::D3D9::D3D9RightCopyTable::~D3D9RightCopyTable()
{
    release();
}

bool Stereo::D3D9::D3D9RightCopyTable::create_right_copy(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                         Target*                                      inout_target_ptr,
                                                         std::string*                                 out_error_ptr)
{
    const auto& description = inout_target_ptr->description;
    HRESULT     hresult     = 0;
    bool        result      = true;

    if (inout_target_ptr->right_surface_ptr != nullptr)
    {
        goto end;
    }

    if (inout_target_ptr->is_copyable == false)
    {
        *out_error_ptr = "A render target that needs a copy for each eye is a part of a cube texture or of a texture with more than one level.";
        result         = false;

        goto end;
    }

    if (inout_target_ptr->left_texture_ptr != nullptr)
    {
        const auto create_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATETEXTURE>(in_device_ptr,
                                                                                                                                   Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATETEXTURE);

        hresult = create_func_ptr(in_device_ptr,
                                  description.Width,
                                  description.Height,
                                  1, /* Levels */
                                  description.Usage,
                                  description.Format,
                                  description.Pool,
                                 &inout_target_ptr->right_texture_ptr,
                                  nullptr); /* pSharedHandle */

        if (hresult >= 0)
        {
            const auto get_surface_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETSURFACELEVEL>(inout_target_ptr->right_texture_ptr,
                                                                                                                                               Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL);

            hresult = get_surface_func_ptr(inout_target_ptr->right_texture_ptr,
                                           0, /* Level */
                                          &inout_target_ptr->right_surface_ptr);
        }
    }
    else
    if (inout_target_ptr->is_depth)
    {
        const auto create_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATEDEPTHSTENCILSURFACE>(in_device_ptr,
                                                                                                                                               Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEDEPTHSTENCILSURFACE);

        hresult = create_func_ptr(in_device_ptr,
                                  description.Width,
                                  description.Height,
                                  description.Format,
                                  description.MultiSampleType,
                                  description.MultiSampleQuality,
                                  FALSE, /* Discard */
                                 &inout_target_ptr->right_surface_ptr,
                                  nullptr); /* pSharedHandle */
    }
    else
    {
        const auto create_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATERENDERTARGET>(in_device_ptr,
                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATERENDERTARGET);

        hresult = create_func_ptr(in_device_ptr,
                                  description.Width,
                                  description.Height,
                                  description.Format,
                                  description.MultiSampleType,
                                  description.MultiSampleQuality,
                                  FALSE, /* Lockable */
                                 &inout_target_ptr->right_surface_ptr,
                                  nullptr); /* pSharedHandle */
    }

    if (hresult < 0)
    {
        const uint32_t format = static_cast<uint32_t>(description.Format);

        *out_error_ptr = "The device cannot make a render target of " +
                         std::to_string(description.Width)            +
                         " x "                                        +
                         std::to_string(description.Height)           +
                         " pixels in the format "                     +
                         std::to_string(format)                       +
                         " for the right eye.";
        result         = false;

        release_right_copy(inout_target_ptr);
    }

end:
    return result;
}

void Stereo::D3D9::D3D9RightCopyTable::find_container(Target* inout_target_ptr)
{
    /* IID_IDirect3DCubeTexture9 */
    constexpr GUID CUBE_TEXTURE_INTERFACE_ID = {0xFFF32F81, 0xD953, 0x473A, {0x92, 0x23, 0x93, 0xD6, 0x52, 0xAB, 0xA9, 0x3F}};

    /* IID_IDirect3DTexture9 */
    constexpr GUID TEXTURE_INTERFACE_ID = {0x85C31227, 0x3DE5, 0x4F00, {0x9B, 0x3A, 0xF1, 0x1A, 0xC3, 0x8C, 0x18, 0xB5}};

    void*      container_ptr          = nullptr;
    const auto get_container_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETCONTAINER>(inout_target_ptr->left_surface_ptr,
                                                                                                                                      Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETCONTAINER);
    HRESULT    hresult                = get_container_func_ptr(inout_target_ptr->left_surface_ptr,
                                                               TEXTURE_INTERFACE_ID,
                                                              &container_ptr);

    if (hresult >= 0)
    {
        auto* const texture_ptr              = static_cast<Interception::Hooks::D3D9::IDirect3DTexture9*>(container_ptr);
        const auto  get_level_count_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETLEVELCOUNT>(texture_ptr,
                                                                                                                                              Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETLEVELCOUNT);

        inout_target_ptr->is_copyable      = (get_level_count_func_ptr(texture_ptr) == 1);
        inout_target_ptr->left_texture_ptr = texture_ptr;
    }
    else
    {
        hresult = get_container_func_ptr(inout_target_ptr->left_surface_ptr,
                                         CUBE_TEXTURE_INTERFACE_ID,
                                        &container_ptr);

        inout_target_ptr->is_copyable = (hresult < 0);
    }

    if (hresult       >= 0       &&
        container_ptr != nullptr)
    {
        APIInterceptor::release_object(container_ptr);
    }
}

Stereo::D3D9::D3D9RightCopyTable::Target* Stereo::D3D9::D3D9RightCopyTable::find_target_ptr(const void* in_surface_ptr) const
{
    Target*    result_ptr      = nullptr;
    const auto target_iterator = m_target_by_surface_map.find(in_surface_ptr);

    if (target_iterator != m_target_by_surface_map.end() )
    {
        result_ptr = target_iterator->second.get();
    }

    return result_ptr;
}

Stereo::D3D9::D3D9RightCopyTable::Target* Stereo::D3D9::D3D9RightCopyTable::find_texture_target_ptr(const void* in_texture_ptr) const
{
    Target*    result_ptr      = nullptr;
    const auto target_iterator = m_target_by_texture_map.find(in_texture_ptr);

    if (target_iterator != m_target_by_texture_map.end() )
    {
        result_ptr = target_iterator->second;
    }

    return result_ptr;
}

void Stereo::D3D9::D3D9RightCopyTable::forget(const void* in_surface_ptr)
{
    const auto target_iterator = m_target_by_surface_map.find(in_surface_ptr);

    if (target_iterator != m_target_by_surface_map.end() )
    {
        Target* const target_ptr       = target_iterator->second.get();
        const auto    texture_iterator = m_target_by_texture_map.find(target_ptr->left_texture_ptr);

        /* Another level of the same texture can have taken the place in the map. */
        if (texture_iterator         != m_target_by_texture_map.end() &&
            texture_iterator->second == target_ptr)
        {
            m_target_by_texture_map.erase(texture_iterator);
        }

        release_right_copy(target_ptr);

        m_target_by_surface_map.erase(target_iterator);
    }
}

uint32_t Stereo::D3D9::D3D9RightCopyTable::get_n_right_copies() const
{
    uint32_t result = 0;

    for (const auto& target_pair : m_target_by_surface_map)
    {
        if (target_pair.second->right_surface_ptr != nullptr)
        {
            ++result;
        }
    }

    return result;
}

Stereo::D3D9::D3D9RightCopyTable::Target* Stereo::D3D9::D3D9RightCopyTable::get_target_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr)
{
    Target* result_ptr = find_target_ptr(in_surface_ptr);

    if (result_ptr == nullptr)
    {
        const auto              get_description_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETDESC>(in_surface_ptr,
                                                                                                                                                    Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC);
        std::unique_ptr<Target> target_ptr               (new Target() );

        result_ptr                   = target_ptr.get();
        result_ptr->left_surface_ptr = in_surface_ptr;

        get_description_func_ptr(in_surface_ptr,
                                &result_ptr->description);

        find_container(result_ptr);

        result_ptr->is_depth = ( (result_ptr->description.Usage & Interception::Hooks::D3D9::D3DUSAGE_DEPTHSTENCIL) != 0);

        if (result_ptr->left_texture_ptr != nullptr)
        {
            m_target_by_texture_map[result_ptr->left_texture_ptr] = result_ptr;
        }

        m_target_by_surface_map[in_surface_ptr] = std::move(target_ptr);
    }

    return result_ptr;
}

void Stereo::D3D9::D3D9RightCopyTable::release()
{
    for (auto& target_pair : m_target_by_surface_map)
    {
        release_right_copy(target_pair.second.get() );
    }

    m_target_by_surface_map.clear();
    m_target_by_texture_map.clear();
}

void Stereo::D3D9::D3D9RightCopyTable::release_right_copy(Target* inout_target_ptr)
{
    if (inout_target_ptr->right_surface_ptr != nullptr)
    {
        APIInterceptor::release_object(inout_target_ptr->right_surface_ptr);

        inout_target_ptr->right_surface_ptr = nullptr;
    }

    if (inout_target_ptr->right_texture_ptr != nullptr)
    {
        APIInterceptor::release_object(inout_target_ptr->right_texture_ptr);

        inout_target_ptr->right_texture_ptr = nullptr;
    }
}
