/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_READABLE_DEPTH_BINDER_H
#define STEREO_D3D9_D3D9_READABLE_DEPTH_BINDER_H

#include "interception/hooks/D3D9/types.h"
#include <map>
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace D3D9
    {
        /* Direct3D 9 cannot read an ordinary depth buffer. This class gives the depth buffer of an application a twin of the same size that is a texture, and binds the
         * twin in its place. The application keeps its own surface, which nothing is drawn to any more.
         *
         * The twins belong to the device: release() must be called before the device is reset or released.
         */
        class D3D9ReadableDepthBinder
        {
        public:
            D3D9ReadableDepthBinder();
            ~D3D9ReadableDepthBinder();

            D3D9ReadableDepthBinder           (const D3D9ReadableDepthBinder&) = delete;
            D3D9ReadableDepthBinder& operator=(const D3D9ReadableDepthBinder&) = delete;

            /* Binds the twin of the depth buffer that the device has now. To be called after each call that binds a depth buffer. Does nothing if the device has none, or
             * has a twin already. Returns false, with the reason in the error, if there can be no twin.
             */
            bool bind(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                      std::string*                                 out_error_ptr);

            /* The texture of the depth buffer that the device has now, and its size. Returns nullptr if the device has no depth buffer, or not a twin. The caller must not
             * release the texture.
             */
            Interception::Hooks::D3D9::IDirect3DTexture9* find_bound_texture_ptr(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                                                 Interception::Hooks::D3D9::D3DSURFACE_DESC*  out_description_ptr) const;

            void release();

            /* Makes a depth buffer that is a texture: 24 bits of depth and 8 of stencil. The caller releases the texture and its surface. Returns false, with the reason in the error, if
             * the graphics card cannot make it.
             */
            static bool create_readable_depth_buffer(Interception::Hooks::D3D9::IDirect3DDevice9*   in_device_ptr,
                                                     const uint32_t&                                in_width,
                                                     const uint32_t&                                in_height,
                                                     Interception::Hooks::D3D9::IDirect3DSurface9** out_surface_ptr_ptr,
                                                     Interception::Hooks::D3D9::IDirect3DTexture9** out_texture_ptr_ptr,
                                                     std::string*                                   out_error_ptr);

        private:
            struct Twin
            {
                Interception::Hooks::D3D9::D3DSURFACE_DESC    original_description = {};
                Interception::Hooks::D3D9::IDirect3DSurface9* surface_ptr          = nullptr; /* of the texture */
                Interception::Hooks::D3D9::IDirect3DTexture9* texture_ptr          = nullptr;
            };

            bool create_twin(Interception::Hooks::D3D9::IDirect3DDevice9*       in_device_ptr,
                             const Interception::Hooks::D3D9::D3DSURFACE_DESC&  in_description,
                             Twin*                                              out_twin_ptr,
                             std::string*                                       out_error_ptr) const;

            /* The depth buffer that the device has, with a reference that the caller releases; nullptr if it has none. */
            static Interception::Hooks::D3D9::IDirect3DSurface9* get_bound_surface_ptr(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr);

            static bool is_same_kind(const Interception::Hooks::D3D9::D3DSURFACE_DESC& in_description_a,
                                     const Interception::Hooks::D3D9::D3DSURFACE_DESC& in_description_b);

            static void release_twin(Twin* inout_twin_ptr);

            std::map<void*, Twin> m_twin_map; /* by the surface of the application, which it does not keep alive */
        };
    }
}

#endif /* STEREO_D3D9_D3D9_READABLE_DEPTH_BINDER_H */
