/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_DEPTH_SAMPLER_H
#define STEREO_D3D9_D3D9_DEPTH_SAMPLER_H

#include "interception/hooks/D3D9/types.h"
#include "stereo/core/types.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Stereo
{
    namespace D3D9
    {
        /* Makes a small copy of a depth buffer on the graphics card and reads it, for measuring how deep a scene is: what GLDepthSampler is for OpenGL. The depth buffer has
         * to be a texture (see D3D9ReadableDepthBinder).
         *
         * What it makes belongs to the device: release() must be called before the device is reset or released.
         */
        class D3D9DepthSampler
        {
        public:
            D3D9DepthSampler();
            ~D3D9DepthSampler();

            D3D9DepthSampler           (const D3D9DepthSampler&) = delete;
            D3D9DepthSampler& operator=(const D3D9DepthSampler&) = delete;

            /* Reads the copy made by sample(): 0 at the near plane, 1 at the far one, row by row. Waits for the graphics card. Returns false, with the reason in the error,
             * if the device refuses.
             */
            bool read(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                      std::vector<float>*                          out_depth_f32_vec_ptr,
                      std::string*                                 out_error_ptr);

            void release();

            /* Copies the picture, a part of the depth texture, to the small copy, which gets the size of DepthRangeMeasurer::get_sample_rect(). The state of the device is
             * the same afterwards. Returns false, with the reason in the error, if the device refuses.
             */
            bool sample(Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                        Interception::Hooks::D3D9::IDirect3DTexture9* in_depth_texture_ptr,
                        const uint32_t&                               in_texture_width,
                        const uint32_t&                               in_texture_height,
                        const Core::PixelRect&                        in_picture,
                        std::string*                                  out_error_ptr);

        private:
            /* What a device can draw to at a time. */
            static constexpr uint32_t N_RENDER_TARGETS = 4;

            typedef std::array<Interception::Hooks::D3D9::IDirect3DSurface9*, N_RENDER_TARGETS> RenderTargetArray;

            /* A corner of the rectangle that is drawn: a position in pixels (D3DFVF_XYZRHW), and one in the texture (D3DFVF_TEX1). */
            struct Vertex
            {
                float x;
                float y;
                float z;
                float reciprocal_w;
                float u;
                float v;
            };

            /* Draws the picture to the small copy, with the state of the device changed as it needs. */
            bool draw(Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                      Interception::Hooks::D3D9::IDirect3DTexture9* in_depth_texture_ptr,
                      const uint32_t&                               in_texture_width,
                      const uint32_t&                               in_texture_height,
                      const Core::PixelRect&                        in_picture) const;

            /* Makes what sample() needs for a small copy of the size, unless it is there. */
            bool ensure(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                        const Core::PixelRect&                       in_sample_rect);

            Interception::Hooks::D3D9::IDirect3DSurface9*    m_image_ptr;         /* in the memory of the processor, for reading */
            Interception::Hooks::D3D9::IDirect3DPixelShader9* m_pixel_shader_ptr;
            Core::PixelRect                                  m_sample_rect;
            Interception::Hooks::D3D9::IDirect3DStateBlock9* m_state_block_ptr;   /* for the state of the application           */
            Interception::Hooks::D3D9::IDirect3DSurface9*    m_target_ptr;        /* the small copy                             */
        };
    }
}

#endif /* STEREO_D3D9_D3D9_DEPTH_SAMPLER_H */
