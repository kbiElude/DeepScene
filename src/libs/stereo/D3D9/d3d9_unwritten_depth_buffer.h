/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_UNWRITTEN_DEPTH_BUFFER_H
#define STEREO_D3D9_D3D9_UNWRITTEN_DEPTH_BUFFER_H

#include "interception/hooks/D3D9/types.h"
#include <functional>
#include <stdint.h>
#include <string>
#include <vector>

namespace Stereo
{
    namespace D3D9
    {
        /* Holds the depth of draws that write none themselves, so that the depth of a scene made of them can be measured (see Analysis::Recipe::EditedShader::measures_unwritten_depth).
         * Such a draw is made once more, into a depth buffer that is only for this and without changing any picture.
         *
         * The buffer belongs to the device: release() must be called before the device is reset or released.
         */
        class D3D9UnwrittenDepthBuffer
        {
        public:
            /* Makes the call of the application. Returns false, with the error where the owner has it, if that fails. */
            typedef std::function<bool()> CallFunction;

            /* What the device has before the draw, and gets back after it. */
            struct DeviceState
            {
                struct RenderState
                {
                    Interception::Hooks::D3D9::D3DRENDERSTATETYPE state = {};
                    DWORD                                         value = 0;
                };

                Interception::Hooks::D3D9::IDirect3DSurface9* depth_surface_ptr = nullptr; /* nullptr: there is none             */
                std::vector<RenderState>                      render_state_vec;            /* those that say what a draw writes */
            };

            D3D9UnwrittenDepthBuffer();
            ~D3D9UnwrittenDepthBuffer();

            /* The pass whose draws were made ends: the next draw starts with an empty buffer. */
            void end_pass();

            /* nullptr if no draw of this pass was made. The caller gets no reference. */
            Interception::Hooks::D3D9::IDirect3DTexture9* get_texture_ptr(uint32_t* out_width_ptr,
                                                                          uint32_t* out_height_ptr) const;

            /* Makes the draw. The first one of a pass empties the buffer first, in its viewport. The size is that of the render targets that are bound. Returns false, with the reason in the error unless the call of the application has failed, if the
             * device refuses.
             */
            bool draw(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                      const uint32_t&                              in_width,
                      const uint32_t&                              in_height,
                      const DeviceState&                           in_device_state,
                      const CallFunction&                          in_call_func,
                      std::string*                                 out_error_ptr);

            void release();

        private:
            D3D9UnwrittenDepthBuffer           (const D3D9UnwrittenDepthBuffer&) = delete;
            D3D9UnwrittenDepthBuffer& operator=(const D3D9UnwrittenDepthBuffer&) = delete;

            /* Makes the buffer, unless there is one of the size. */
            bool create(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                        const uint32_t&                              in_width,
                        const uint32_t&                              in_height,
                        std::string*                                 out_error_ptr);

            /* The render states that a draw is made with, so that it writes its depth and nothing else. */
            static std::vector<DeviceState::RenderState> get_depth_only_states();

            bool                                          m_has_draws; /* of the pass being made */
            uint32_t                                      m_height;
            Interception::Hooks::D3D9::IDirect3DSurface9* m_surface_ptr;
            Interception::Hooks::D3D9::IDirect3DTexture9* m_texture_ptr;
            uint32_t                                      m_width;
        };
    }
}

#endif /* STEREO_D3D9_D3D9_UNWRITTEN_DEPTH_BUFFER_H */
