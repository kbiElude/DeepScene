/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_EYE_TEXTURE_TABLE_H
#define STEREO_CONVERTERDLL_D3D9_EYE_TEXTURE_TABLE_H

#include "D3D9/d3d9_driver_functions.h"
#include "analysis/recipe/types.h"
#include "interception/hooks/D3D9/types.h"
#include "stereo/core/resolution_policy.h"
#include <array>
#include <map>
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The textures that differ for the eyes: those the picture was copied into. Each eye has one in place of the texture of the application. That of the left eye is the application's
         * own, unless the picture is enlarged and the texture with it. The table also knows which of them the application samples from, and gives the device the ones of an eye.
         *
         * An entry holds a reference to the texture of the application, so that no other texture gets its address. release() must be called before the device is reset.
         */
        class D3D9EyeTextureTable
        {
        public:
            /* What the eyes have in place of the surface of a texture of the application. The caller must not release anything of it. */
            struct EyeSurfaces
            {
                Stereo::Core::ResolutionPolicy                               policy;            /* how much larger they are than the surface of the application */
                std::array<Interception::Hooks::D3D9::IDirect3DSurface9*, 2> surface_ptr_array; /* of the left and of the right eye                             */

                EyeSurfaces();
            };

            D3D9EyeTextureTable();

            /* Gives the device the textures that the application has set. */
            void bind_application_textures(const D3D9DriverFunctions&                   in_functions,
                                           Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr);

            /* Gives the device the textures of the eye. */
            void bind_eye(const D3D9DriverFunctions&                   in_functions,
                          Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                          const Analysis::Recipe::Eye&                 in_eye);

            /* The surfaces for the texture that the surface belongs to; makes them, with the content that the texture has, if there are none. The policy says how much larger than the
             * texture. nullptr, with the reason in the error, if the surface is not that of a texture with one level, or if they cannot be made.
             */
            const EyeSurfaces* create_surfaces_ptr(const D3D9DriverFunctions&                    in_functions,
                                                   Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                                                   Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr,
                                                   const Stereo::Core::ResolutionPolicy&         in_policy,
                                                   std::string*                                  out_error_ptr);

            /* nullptr if the eyes have nothing in place of the surface. */
            const EyeSurfaces* find_surfaces_ptr(const void* in_surface_ptr) const;

            /* The textures of the application that the eyes have something in place of. */
            uint32_t get_n_textures() const;

            bool has_eye_textures(const void* in_texture_ptr) const;

            /* The application gives the device the texture, or none, for the sampler. Returns false if the converter cannot give the sampler another texture for an eye. */
            bool on_texture_set(const uint32_t& in_sampler,
                                void*           in_texture_ptr);

            void release();

        private:
            static constexpr uint32_t N_SAMPLERS = 16; /* those of pixel shaders */

            /* Textures of the left and of the right eye. */
            typedef std::array<Interception::Hooks::D3D9::IDirect3DTexture9*, 2> EyeTextures;

            /* What the application samples from. */
            struct Sampler
            {
                void*              bound_texture_ptr = nullptr; /* what the device has                                              */
                const EyeTextures* eye_textures_ptr  = nullptr; /* nullptr: the eyes have nothing in place of the application's own */
                void*              texture_ptr       = nullptr; /* of the application                                               */
            };

            struct Entry
            {
                EyeSurfaces                                   eye_surfaces;
                EyeTextures                                   eye_textures = {};
                Interception::Hooks::D3D9::IDirect3DTexture9* original_ptr = nullptr;
            };

            static void bind_texture(const D3D9DriverFunctions&                   in_functions,
                                     Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                     const uint32_t&                              in_n_sampler,
                                     void*                                        in_texture_ptr,
                                     Sampler*                                     inout_sampler_ptr);

            static void release_entry(const Entry& in_entry);

            std::map<const void*, Entry>              m_entry_by_surface_map;        /* by the surface of the texture of the application                                  */
            std::map<const void*, const EyeTextures*> m_eye_textures_by_texture_map; /* those of the entries (which a map does not move), by the texture of the application */
            std::array<Sampler, N_SAMPLERS>           m_sampler_array;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_EYE_TEXTURE_TABLE_H */
