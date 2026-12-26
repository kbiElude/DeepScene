/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_eye_target_table.h"

#include "common/vtable.h"
#include <utility>

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::D3D9::D3D9EyeTargetTable::Target::get_application_surface_ptr() const
{
    return get_objects(TargetCopyId() ).surface_ptr;
}

Stereo::D3D9::D3D9EyeTargetTable::CopyObjects& Stereo::D3D9::D3D9EyeTargetTable::Target::get_objects(const TargetCopyId& in_copy_id)
{
    return copy_objects_array.at(get_copy_index(in_copy_id) );
}

const Stereo::D3D9::D3D9EyeTargetTable::CopyObjects& Stereo::D3D9::D3D9EyeTargetTable::Target::get_objects(const TargetCopyId& in_copy_id) const
{
    return copy_objects_array.at(get_copy_index(in_copy_id) );
}

bool Stereo::D3D9::D3D9EyeTargetTable::Target::has_copy(const TargetCopyId& in_copy_id) const
{
    return (get_objects(in_copy_id).surface_ptr != nullptr);
}

Stereo::D3D9::D3D9EyeTargetTable::D3D9EyeTargetTable()
    :m_resolution_policy(Core::ResolutionPolicy::get_min_scale() )
{
    /* Stub */
}

Stereo::D3D9::D3D9EyeTargetTable::~D3D9EyeTargetTable()
{
    /* The device may be gone by now, and its objects with it: release() is for the owner to call. */
}

bool Stereo::D3D9::D3D9EyeTargetTable::copy_picture(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                    const Target&                                in_target,
                                                    const TargetCopyId&                          in_source_id,
                                                    const TargetCopyId&                          in_destination_id,
                                                    std::string*                                 out_error_ptr)
{
    const auto    copy_func_ptr   = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_STRETCHRECT>(in_device_ptr,
                                                                                                                                Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_STRETCHRECT);
    auto* const   destination_ptr = in_target.get_objects(in_destination_id).surface_ptr;
    const bool    is_same_size    = (in_source_id.resolution_mode == in_destination_id.resolution_mode);
    const auto    filter          = (is_same_size) ? Interception::Hooks::D3D9::D3DTEXF_NONE
                                                   : Interception::Hooks::D3D9::D3DTEXF_LINEAR;
    auto* const   source_ptr      = in_target.get_objects(in_source_id).surface_ptr;
    const HRESULT hresult         = copy_func_ptr(in_device_ptr,
                                                  source_ptr,
                                                  nullptr, /* pSourceRect */
                                                  destination_ptr,
                                                  nullptr, /* pDestRect   */
                                                  filter);
    const bool    result          = (hresult >= 0);

    if (result == false)
    {
        *out_error_ptr = "The device cannot copy the picture of a render target for an eye.";
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeTargetTable::create_copy(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                   const TargetCopyId&                          in_copy_id,
                                                   Target*                                      inout_target_ptr,
                                                   std::string*                                 out_error_ptr) const
{
    const auto&    description = inout_target_ptr->description;
    const bool     is_larger   = (in_copy_id.resolution_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    const uint32_t height      = (is_larger) ? m_resolution_policy.scale_extent(description.Height)
                                             : description.Height;
    HRESULT        hresult     = 0;
    CopyObjects&   objects     = inout_target_ptr->get_objects(in_copy_id);
    bool           result      = true;
    const uint32_t width       = (is_larger) ? m_resolution_policy.scale_extent(description.Width)
                                             : description.Width;

    if (objects.surface_ptr != nullptr)
    {
        goto end;
    }

    if (inout_target_ptr->is_copyable == false)
    {
        *out_error_ptr = "A render target that needs a copy for each eye is a part of a cube texture or of a texture with more than one level.";
        result         = false;

        goto end;
    }

    if (inout_target_ptr->get_objects(TargetCopyId() ).texture_ptr != nullptr)
    {
        const auto create_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATETEXTURE>(in_device_ptr,
                                                                                                                                   Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATETEXTURE);

        hresult = create_func_ptr(in_device_ptr,
                                  width,
                                  height,
                                  1, /* Levels */
                                  description.Usage,
                                  description.Format,
                                  description.Pool,
                                 &objects.texture_ptr,
                                  nullptr); /* pSharedHandle */

        if (hresult >= 0)
        {
            const auto get_surface_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETSURFACELEVEL>(objects.texture_ptr,
                                                                                                                                               Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL);

            hresult = get_surface_func_ptr(objects.texture_ptr,
                                           0, /* Level */
                                          &objects.surface_ptr);
        }
    }
    else
    if (inout_target_ptr->is_depth)
    {
        const auto create_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATEDEPTHSTENCILSURFACE>(in_device_ptr,
                                                                                                                                               Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEDEPTHSTENCILSURFACE);

        hresult = create_func_ptr(in_device_ptr,
                                  width,
                                  height,
                                  description.Format,
                                  description.MultiSampleType,
                                  description.MultiSampleQuality,
                                  FALSE, /* Discard */
                                 &objects.surface_ptr,
                                  nullptr); /* pSharedHandle */
    }
    else
    {
        const auto create_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATERENDERTARGET>(in_device_ptr,
                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATERENDERTARGET);

        hresult = create_func_ptr(in_device_ptr,
                                  width,
                                  height,
                                  description.Format,
                                  description.MultiSampleType,
                                  description.MultiSampleQuality,
                                  FALSE, /* Lockable */
                                 &objects.surface_ptr,
                                  nullptr); /* pSharedHandle */
    }

    if (hresult < 0)
    {
        const uint32_t format = static_cast<uint32_t>(description.Format);

        *out_error_ptr = "The device cannot make a render target of " +
                         std::to_string(width)                        +
                         " x "                                        +
                         std::to_string(height)                       +
                         " pixels in the format "                     +
                         std::to_string(format)                       +
                         " for an eye.";
        result         = false;

        release_objects(&objects);
    }

end:
    return result;
}

void Stereo::D3D9::D3D9EyeTargetTable::find_container(Target* inout_target_ptr)
{
    /* IID_IDirect3DCubeTexture9 */
    constexpr GUID CUBE_TEXTURE_INTERFACE_ID = {0xFFF32F81, 0xD953, 0x473A, {0x92, 0x23, 0x93, 0xD6, 0x52, 0xAB, 0xA9, 0x3F}};

    /* IID_IDirect3DTexture9 */
    constexpr GUID TEXTURE_INTERFACE_ID = {0x85C31227, 0x3DE5, 0x4F00, {0x9B, 0x3A, 0xF1, 0x1A, 0xC3, 0x8C, 0x18, 0xB5}};

    void*        container_ptr          = nullptr;
    CopyObjects& objects                = inout_target_ptr->get_objects(TargetCopyId() );
    const auto   get_container_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETCONTAINER>(objects.surface_ptr,
                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETCONTAINER);
    HRESULT      hresult                = get_container_func_ptr(objects.surface_ptr,
                                                                 TEXTURE_INTERFACE_ID,
                                                                &container_ptr);

    if (hresult >= 0)
    {
        auto* const texture_ptr              = static_cast<Interception::Hooks::D3D9::IDirect3DTexture9*>(container_ptr);
        const auto  get_level_count_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETLEVELCOUNT>(texture_ptr,
                                                                                                                                              Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETLEVELCOUNT);

        inout_target_ptr->is_copyable = (get_level_count_func_ptr(texture_ptr) == 1);
        objects.texture_ptr           = texture_ptr;
    }
    else
    {
        hresult = get_container_func_ptr(objects.surface_ptr,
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

Stereo::D3D9::D3D9EyeTargetTable::Target* Stereo::D3D9::D3D9EyeTargetTable::find_target_ptr(const void* in_surface_ptr) const
{
    Target*    result_ptr      = nullptr;
    const auto target_iterator = m_target_by_surface_map.find(in_surface_ptr);

    if (target_iterator != m_target_by_surface_map.end() )
    {
        result_ptr = target_iterator->second.get();
    }

    return result_ptr;
}

Stereo::D3D9::D3D9EyeTargetTable::Target* Stereo::D3D9::D3D9EyeTargetTable::find_texture_target_ptr(const void* in_texture_ptr) const
{
    Target*    result_ptr      = nullptr;
    const auto target_iterator = m_target_by_texture_map.find(in_texture_ptr);

    if (target_iterator != m_target_by_texture_map.end() )
    {
        result_ptr = target_iterator->second;
    }

    return result_ptr;
}

void Stereo::D3D9::D3D9EyeTargetTable::forget(const void* in_surface_ptr)
{
    const auto target_iterator = m_target_by_surface_map.find(in_surface_ptr);

    if (target_iterator != m_target_by_surface_map.end() )
    {
        Target* const target_ptr       = target_iterator->second.get();
        const auto    texture_iterator = m_target_by_texture_map.find(target_ptr->get_objects(TargetCopyId() ).texture_ptr);

        /* Another level of the same texture can have taken the place in the map. */
        if (texture_iterator         != m_target_by_texture_map.end() &&
            texture_iterator->second == target_ptr)
        {
            m_target_by_texture_map.erase(texture_iterator);
        }

        release_copies(target_ptr);

        m_target_by_surface_map.erase(target_iterator);
    }
}

size_t Stereo::D3D9::D3D9EyeTargetTable::get_copy_index(const TargetCopyId& in_copy_id)
{
    const size_t n_eye  = (in_copy_id.eye             == Analysis::Recipe::Eye::RIGHT)                      ? 1
                                                                                                            : 0;
    const size_t n_size = (in_copy_id.resolution_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE) ? 1
                                                                                                            : 0;

    return n_size * 2 + n_eye;
}

uint32_t Stereo::D3D9::D3D9EyeTargetTable::get_n_right_copies() const
{
    TargetCopyId fixed_id;
    TargetCopyId larger_id;
    uint32_t     result    = 0;

    fixed_id.eye              = Analysis::Recipe::Eye::RIGHT;
    larger_id.eye             = Analysis::Recipe::Eye::RIGHT;
    larger_id.resolution_mode = Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;

    for (const auto& target_pair : m_target_by_surface_map)
    {
        const bool has_fixed_copy  = target_pair.second->has_copy(fixed_id);
        const bool has_larger_copy = target_pair.second->has_copy(larger_id);

        if (has_fixed_copy  ||
            has_larger_copy)
        {
            ++result;
        }
    }

    return result;
}

const Stereo::Core::ResolutionPolicy& Stereo::D3D9::D3D9EyeTargetTable::get_resolution_policy() const
{
    return m_resolution_policy;
}

Stereo::D3D9::D3D9EyeTargetTable::Target* Stereo::D3D9::D3D9EyeTargetTable::get_target_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr)
{
    Target* result_ptr = find_target_ptr(in_surface_ptr);

    if (result_ptr == nullptr)
    {
        const auto              get_description_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETDESC>(in_surface_ptr,
                                                                                                                                                    Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC);
        std::unique_ptr<Target> target_ptr               (new Target() );

        CopyObjects& objects = target_ptr->get_objects(TargetCopyId() );

        objects.surface_ptr = in_surface_ptr;
        result_ptr          = target_ptr.get();

        get_description_func_ptr(in_surface_ptr,
                                &result_ptr->description);

        find_container(result_ptr);

        result_ptr->is_depth = ( (result_ptr->description.Usage & Interception::Hooks::D3D9::D3DUSAGE_DEPTHSTENCIL) != 0);

        if (objects.texture_ptr != nullptr)
        {
            m_target_by_texture_map[objects.texture_ptr] = result_ptr;
        }

        m_target_by_surface_map[in_surface_ptr] = std::move(target_ptr);
    }

    return result_ptr;
}

void Stereo::D3D9::D3D9EyeTargetTable::keep_application_object(Target* inout_target_ptr)
{
    if (inout_target_ptr->is_kept == false)
    {
        /* A surface of a texture shares the references of the texture. */
        APIInterceptor::add_object_reference(inout_target_ptr->get_application_surface_ptr() );

        inout_target_ptr->is_kept = true;
    }
}

void Stereo::D3D9::D3D9EyeTargetTable::release()
{
    for (auto& target_pair : m_target_by_surface_map)
    {
        release_copies(target_pair.second.get() );
    }

    m_target_by_surface_map.clear();
    m_target_by_texture_map.clear();
}

void Stereo::D3D9::D3D9EyeTargetTable::release_copies(Target* inout_target_ptr)
{
    const size_t n_application_copy = get_copy_index(TargetCopyId() );

    for (size_t n_copy = 0;
                n_copy < inout_target_ptr->copy_objects_array.size();
              ++n_copy)
    {
        if (n_copy != n_application_copy)
        {
            release_objects(&inout_target_ptr->copy_objects_array.at(n_copy) );
        }
    }

    if (inout_target_ptr->is_kept)
    {
        APIInterceptor::release_object(inout_target_ptr->get_application_surface_ptr() );

        inout_target_ptr->is_kept = false;
    }
}

void Stereo::D3D9::D3D9EyeTargetTable::release_objects(CopyObjects* inout_objects_ptr)
{
    if (inout_objects_ptr->surface_ptr != nullptr)
    {
        APIInterceptor::release_object(inout_objects_ptr->surface_ptr);
    }

    if (inout_objects_ptr->texture_ptr != nullptr)
    {
        APIInterceptor::release_object(inout_objects_ptr->texture_ptr);
    }

    *inout_objects_ptr = CopyObjects();
}

void Stereo::D3D9::D3D9EyeTargetTable::set_resolution_policy(const Core::ResolutionPolicy& in_policy)
{
    m_resolution_policy = in_policy;
}
