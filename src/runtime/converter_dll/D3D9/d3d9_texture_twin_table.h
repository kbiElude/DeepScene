/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_TEXTURE_TWIN_TABLE_H
#define STEREO_CONVERTERDLL_D3D9_TEXTURE_TWIN_TABLE_H

#include "D3D9/d3d9_driver_functions.h"
#include "analysis/recipe/types.h"
#include "interception/hooks/D3D9/types.h"
#include <array>
#include <map>
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The textures that differ for the eyes: those the picture was copied into. The texture of the application has the content of the left eye, and its twin that of the right eye.
         * The table also knows which of them the application samples from, and gives the device the ones of an eye.
         *
         * A twin holds a reference to the texture of the application, so that no other texture gets its address. release() must be called before the device is reset.
         */
        class D3D9TextureTwinTable
        {
        public:
            D3D9TextureTwinTable();

            /* Gives the device the textures of the eye. */
            void bind_eye(const D3D9DriverFunctions&                   in_functions,
                          Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                          const Analysis::Recipe::Eye&                 in_eye);

            /* The surface of the twin of the texture that the surface belongs to; makes the twin, with the content that the texture has, if there is none. nullptr, with the reason in the
             * error, if the surface is not that of a texture with one level, or if the twin cannot be made.
             */
            Interception::Hooks::D3D9::IDirect3DSurface9* create_twin_surface_ptr(const D3D9DriverFunctions&                    in_functions,
                                                                                  Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                                                                                  Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr,
                                                                                  std::string*                                  out_error_ptr);

            /* nullptr if there is no twin. */
            Interception::Hooks::D3D9::IDirect3DSurface9* find_twin_surface_ptr(const void* in_surface_ptr) const;

            uint32_t get_n_twins() const;

            /* Whether the texture of the application has a twin. */
            bool has_twin(const void* in_texture_ptr) const;

            /* The application gives the device the texture, or none, for the sampler. Returns false if the converter cannot give the sampler another texture for the right eye. */
            bool on_texture_set(const uint32_t& in_sampler,
                                void*           in_texture_ptr);

            void release();

        private:
            static constexpr uint32_t N_SAMPLERS = 16; /* those of pixel shaders */

            /* What the application samples from. */
            struct Sampler
            {
                bool  is_twin_bound = false;   /* whether the device has the twin at the moment */
                void* texture_ptr   = nullptr; /* of the application                            */
                void* twin_ptr      = nullptr; /* nullptr: the texture has none                 */
            };

            struct Twin
            {
                Interception::Hooks::D3D9::IDirect3DTexture9* original_ptr = nullptr;
                Interception::Hooks::D3D9::IDirect3DSurface9* surface_ptr  = nullptr; /* of the twin */
                Interception::Hooks::D3D9::IDirect3DTexture9* texture_ptr  = nullptr;
            };

            std::array<Sampler, N_SAMPLERS> m_sampler_array;
            std::map<const void*, Twin>     m_twin_by_surface_map;  /* by the surface of the texture of the application */
            std::map<const void*, void*>    m_twin_by_texture_map;  /* the twins, by the texture of the application     */
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_TEXTURE_TWIN_TABLE_H */
