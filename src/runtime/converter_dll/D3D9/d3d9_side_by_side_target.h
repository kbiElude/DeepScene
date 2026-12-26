/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_SIDE_BY_SIDE_TARGET_H
#define STEREO_CONVERTERDLL_D3D9_SIDE_BY_SIDE_TARGET_H

#include "D3D9/d3d9_driver_functions.h"
#include "interception/hooks/D3D9/types.h"
#include "stereo/core/types.h"
#include <map>
#include <stdint.h>
#include <string>
#include <vector>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The surface that stands in for the back buffer of a Direct3D 9 application: the images of both eyes side by side, that of the left eye first. An image is as large as the back buffer, or larger if the picture is enlarged (see PicturePlacement). A depth buffer
         * of the application gets a stand-in as well, a texture, so that its depth can be read.
         *
         * All of it belongs to the device: release() must be called before the device is reset.
         */
        class D3D9SideBySideTarget
        {
        public:
            D3D9SideBySideTarget();
            ~D3D9SideBySideTarget();

            D3D9SideBySideTarget           (const D3D9SideBySideTarget&) = delete;
            D3D9SideBySideTarget& operator=(const D3D9SideBySideTarget&) = delete;

            /* Copies the pictures of the eyes into the surface. in_picture is the part of the image of an eye that gets the picture, and in_is_stretched says that this has another size than
             * the surfaces. Returns false, with the reason in the error, if the device refuses.
             */
            bool copy_eyes(Interception::Hooks::D3D9::IDirect3DSurface9* in_left_surface_ptr,
                           Interception::Hooks::D3D9::IDirect3DSurface9* in_right_surface_ptr,
                           const Stereo::Core::PixelRect&                in_picture,
                           const bool&                                   in_is_stretched,
                           std::string*                                  out_error_ptr) const;

            /* Copies the picture of the left eye to the back buffer, for the window of the application. The picture is the part of the image that has it. */
            bool copy_to_back_buffer(const Stereo::Core::PixelRect& in_picture) const;

            /* Makes the surface for images of a size. find_back_buffer() must have been called. Returns false, with the reason in the error, if it cannot be made. */
            bool create(const uint32_t& in_eye_width,
                        const uint32_t& in_eye_height,
                        std::string*    out_error_ptr);

            /* Finds the back buffer that the device has, and forgets the surfaces for an earlier one. Returns false, with the reason in the error, if the converter cannot stand in for it. */
            bool find_back_buffer(const D3D9DriverFunctions&                   in_functions,
                                  Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                  std::string*                                 out_error_ptr);

            /* The texture of the stand-in for a depth buffer of the application, and its size. The caller must not release it. nullptr if there is no stand-in. */
            Interception::Hooks::D3D9::IDirect3DTexture9* find_depth_texture_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_depth_surface_ptr,
                                                                                 uint32_t*                                     out_width_ptr,
                                                                                 uint32_t*                                     out_height_ptr) const;

            uint32_t                                      get_back_buffer_height() const;
            Interception::Hooks::D3D9::IDirect3DSurface9* get_back_buffer_ptr   () const;
            uint32_t                                      get_back_buffer_width () const;
            Interception::Hooks::D3D9::IDirect3DSurface9* get_color_surface_ptr () const;
            uint32_t                                      get_eye_height        () const;
            uint32_t                                      get_eye_width         () const;

            /* The stand-in for a depth buffer of the application, which is made if there is none. The surface must not be released by the caller. nullptr, with the reason in the error, if
             * it cannot be made.
             */
            Interception::Hooks::D3D9::IDirect3DSurface9* get_depth_surface_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_depth_surface_ptr,
                                                                                std::string*                                  out_error_ptr);

            /* Whether the surface is the back buffer of the device. */
            bool is_back_buffer(const void* in_surface_ptr) const;

            /* Reads the images of both eyes: 8 bits for each of B, G, R and A, the top row first. It waits for the graphics card, so it is a debugging aid. */
            bool read_pixels(std::vector<uint8_t>* out_pixel_u8_vec_ptr) const;

            void release();

        private:
            /* The stand-in for one depth buffer. */
            struct DepthTwin
            {
                uint32_t                                      height       = 0;
                Interception::Hooks::D3D9::IDirect3DSurface9* original_ptr = nullptr; /* of the application; held, so that no other surface gets its address */
                Interception::Hooks::D3D9::IDirect3DSurface9* surface_ptr  = nullptr; /* of the texture                                                     */
                Interception::Hooks::D3D9::IDirect3DTexture9* texture_ptr  = nullptr;
                uint32_t                                      width        = 0;
            };

            uint32_t                                      m_back_buffer_height;
            Interception::Hooks::D3D9::IDirect3DSurface9* m_back_buffer_ptr;   /* not held: the device keeps it until it is reset */
            uint32_t                                      m_back_buffer_width;
            Interception::Hooks::D3D9::IDirect3DSurface9* m_color_surface_ptr;
            std::map<void*, DepthTwin>                    m_depth_twin_map;    /* by the surface of the application */
            Interception::Hooks::D3D9::IDirect3DDevice9*  m_device_ptr;
            uint32_t                                      m_eye_height;
            uint32_t                                      m_eye_width;
            Interception::Hooks::D3D9::D3DFORMAT          m_format;
            D3D9DriverFunctions                           m_functions;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_SIDE_BY_SIDE_TARGET_H */
