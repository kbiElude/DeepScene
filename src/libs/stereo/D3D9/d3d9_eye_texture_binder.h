/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_EYE_TEXTURE_BINDER_H
#define STEREO_D3D9_D3D9_EYE_TEXTURE_BINDER_H

#include "stereo/D3D9/d3d9_target_copy_slot.h"
#include <array>
#include <functional>
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace D3D9
    {
        /* Knows what an application has bound to the samplers of the device, and gives them the copies that a draw for an eye reads instead (see D3D9EyeTargetTable). */
        class D3D9EyeTextureBinder
        {
        public:
            /* Says which copy of the target the samplers get. The copy must exist. */
            typedef std::function<TargetCopyId(const D3D9EyeTargetTable::Target&)> FindCopyFunction;

            /* Textures that are no targets stay as they are. Returns false, with the reason in the error, if the device refuses. */
            bool bind(const Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETTEXTURE& in_set_texture_func_ptr,
                      Interception::Hooks::D3D9::IDirect3DDevice9*                      in_device_ptr,
                      const FindCopyFunction&                                           in_find_copy_func,
                      std::string*                                                      out_error_ptr);

            /* Gives the device what the application has bound. */
            bool bind_application_textures(const Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETTEXTURE& in_set_texture_func_ptr,
                                           Interception::Hooks::D3D9::IDirect3DDevice9*                      in_device_ptr,
                                           std::string*                                                      out_error_ptr);

            /* Whether the application has bound the texture of the target to a sampler. */
            bool is_read(const D3D9EyeTargetTable::Target& in_target) const;

            /* A surface has become a target. The application can have bound its texture before. */
            void on_target_found(D3D9EyeTargetTable::Target* in_target_ptr);

            /* The application has bound the texture, or nothing (nullptr). The target is nullptr if it does not draw to the texture. */
            void on_texture_set(const uint32_t&             in_sampler,
                                void*                       in_texture_ptr,
                                D3D9EyeTargetTable::Target* in_target_ptr);

            /* Takes nothing to be bound: to be called when the device is reset, after bind_application_textures(). */
            void reset();

        private:
            static constexpr uint32_t N_SAMPLERS = 21; /* 16 of the pixel shader, that of the displacement map, 4 of the vertex shader */

            /* The place of a sampler of the device in m_slot_array; N_SAMPLERS if there is no such sampler. */
            static uint32_t get_sampler_index(const uint32_t& in_sampler);

            /* The number of the sampler for the device. */
            static uint32_t get_sampler_number(const uint32_t& in_n_slot);

            std::array<D3D9TargetCopySlot, N_SAMPLERS> m_slot_array;
        };
    }
}

#endif /* STEREO_D3D9_D3D9_EYE_TEXTURE_BINDER_H */
