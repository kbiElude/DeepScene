/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_RIGHT_COPY_TABLE_H
#define STEREO_D3D9_D3D9_RIGHT_COPY_TABLE_H

#include "interception/hooks/D3D9/types.h"
#include <memory>
#include <string>
#include <unordered_map>

namespace Stereo
{
    namespace D3D9
    {
        /* Knows the render targets and depth buffers of an application, and makes a second one of the same kind for the right eye of those that need it. That of the application
         * is the left one, so the application sees nothing of this. The class holds references only to what it makes: the application decides when its own objects go.
         */
        class D3D9RightCopyTable
        {
        public:
            struct Target
            {
                Interception::Hooks::D3D9::D3DSURFACE_DESC    description       = {};
                bool                                          is_copyable       = false;   /* false: a face of a cube, or a texture with more than one level */
                bool                                          is_depth          = false;
                Interception::Hooks::D3D9::IDirect3DSurface9* left_surface_ptr  = nullptr; /* names the target                                                */
                Interception::Hooks::D3D9::IDirect3DTexture9* left_texture_ptr  = nullptr; /* nullptr if the surface is not that of a texture                 */
                Interception::Hooks::D3D9::IDirect3DSurface9* right_surface_ptr = nullptr; /* nullptr until create_right_copy()                               */
                Interception::Hooks::D3D9::IDirect3DTexture9* right_texture_ptr = nullptr;
            };

            D3D9RightCopyTable();
            ~D3D9RightCopyTable();

            /* Does nothing if there is one already. Returns false, with the reason in the error, if there can be none. */
            bool create_right_copy(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                   Target*                                      inout_target_ptr,
                                   std::string*                                 out_error_ptr);

            /* nullptr if the application has not used a surface of the texture as a target. */
            Target* find_texture_target_ptr(const void* in_texture_ptr) const;

            /* nullptr if the application has not used the surface as a target. */
            Target* find_target_ptr(const void* in_surface_ptr) const;

            /* Forgets the target, and releases its right copy. */
            void forget(const void* in_surface_ptr);

            uint32_t get_n_right_copies() const;

            /* Looks at the surface if it is a new one. The target stays where it is until it is forgotten. */
            Target* get_target_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr);

            /* Forgets all targets, and releases their right copies: to be called before the device is reset or released. */
            void release();

        private:
            D3D9RightCopyTable           (const D3D9RightCopyTable&) = delete;
            D3D9RightCopyTable& operator=(const D3D9RightCopyTable&) = delete;

            /* Finds out what the surface is part of. */
            static void find_container(Target* inout_target_ptr);

            static void release_right_copy(Target* inout_target_ptr);

            std::unordered_map<const void*, std::unique_ptr<Target> > m_target_by_surface_map;
            std::unordered_map<const void*, Target*>                  m_target_by_texture_map; /* those with a left_texture_ptr */
        };
    }
}

#endif /* STEREO_D3D9_D3D9_RIGHT_COPY_TABLE_H */
