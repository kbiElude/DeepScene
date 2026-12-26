/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_eye_texture_binder.h"

bool Stereo::D3D9::D3D9EyeTextureBinder::bind(const Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETTEXTURE& in_set_texture_func_ptr,
                                              Interception::Hooks::D3D9::IDirect3DDevice9*                      in_device_ptr,
                                              const FindCopyFunction&                                           in_find_copy_func,
                                              std::string*                                                      out_error_ptr)
{
    bool result = true;

    for (uint32_t n_slot = 0;
                  n_slot < N_SAMPLERS && result;
                ++n_slot)
    {
        D3D9TargetCopySlot&                     slot       = m_slot_array.at(n_slot);
        const D3D9EyeTargetTable::Target* const target_ptr = slot.get_target_ptr();

        if (target_ptr != nullptr)
        {
            const TargetCopyId copy_id = in_find_copy_func (*target_ptr);
            const uint32_t     sampler = get_sampler_number(n_slot);

            const auto set_texture_func = [&](const D3D9EyeTargetTable::CopyObjects& in_objects)
            {
                return in_set_texture_func_ptr(in_device_ptr,
                                               sampler,
                                               reinterpret_cast<Interception::Hooks::D3D9::IDirect3DBaseTexture9*>(in_objects.texture_ptr) );
            };

            result = slot.bind(copy_id,
                               set_texture_func);

            if (result == false)
            {
                *out_error_ptr = "The device does not take the texture of an eye.";
            }
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeTextureBinder::bind_application_textures(const Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETTEXTURE& in_set_texture_func_ptr,
                                                                   Interception::Hooks::D3D9::IDirect3DDevice9*                      in_device_ptr,
                                                                   std::string*                                                      out_error_ptr)
{
    const auto find_copy_func = [](const D3D9EyeTargetTable::Target&)
    {
        return TargetCopyId();
    };

    return bind(in_set_texture_func_ptr,
                in_device_ptr,
                find_copy_func,
                out_error_ptr);
}

uint32_t Stereo::D3D9::D3D9EyeTextureBinder::get_sampler_index(const uint32_t& in_sampler)
{
    constexpr uint32_t FIRST_SPECIAL_SAMPLER = 256; /* D3DDMAPSAMPLER; the four of the vertex shader follow */
    constexpr uint32_t N_PIXEL_SAMPLERS      = 16;
    constexpr uint32_t N_SPECIAL_SAMPLERS    = N_SAMPLERS - N_PIXEL_SAMPLERS;

    uint32_t result = N_SAMPLERS;

    if (in_sampler < N_PIXEL_SAMPLERS)
    {
        result = in_sampler;
    }
    else
    if (in_sampler >= FIRST_SPECIAL_SAMPLER                      &&
        in_sampler <  FIRST_SPECIAL_SAMPLER + N_SPECIAL_SAMPLERS)
    {
        result = in_sampler - FIRST_SPECIAL_SAMPLER + N_PIXEL_SAMPLERS;
    }

    return result;
}

uint32_t Stereo::D3D9::D3D9EyeTextureBinder::get_sampler_number(const uint32_t& in_n_slot)
{
    constexpr uint32_t FIRST_SPECIAL_SAMPLER = 256;
    constexpr uint32_t N_PIXEL_SAMPLERS      = 16;

    return (in_n_slot < N_PIXEL_SAMPLERS) ? in_n_slot
                                          : in_n_slot - N_PIXEL_SAMPLERS + FIRST_SPECIAL_SAMPLER;
}

bool Stereo::D3D9::D3D9EyeTextureBinder::is_read(const D3D9EyeTargetTable::Target& in_target) const
{
    bool result = false;

    for (const auto& slot : m_slot_array)
    {
        if (slot.get_target_ptr() == &in_target)
        {
            result = true;

            break;
        }
    }

    return result;
}

void Stereo::D3D9::D3D9EyeTextureBinder::on_target_found(D3D9EyeTargetTable::Target* in_target_ptr)
{
    const void* const texture_ptr = in_target_ptr->get_objects(TargetCopyId() ).texture_ptr;

    if (texture_ptr != nullptr)
    {
        for (auto& slot : m_slot_array)
        {
            if (slot.get_object_ptr() == texture_ptr)
            {
                slot.on_target_found(in_target_ptr);
            }
        }
    }
}

void Stereo::D3D9::D3D9EyeTextureBinder::on_texture_set(const uint32_t&             in_sampler,
                                                        void*                       in_texture_ptr,
                                                        D3D9EyeTargetTable::Target* in_target_ptr)
{
    const uint32_t n_slot = get_sampler_index(in_sampler);

    if (n_slot < N_SAMPLERS)
    {
        m_slot_array.at(n_slot).on_object_bound(in_texture_ptr,
                                                in_target_ptr);
    }
}

void Stereo::D3D9::D3D9EyeTextureBinder::reset()
{
    m_slot_array.fill(D3D9TargetCopySlot() );
}
