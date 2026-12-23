/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_READBACK_SURFACE_H
#define STEREO_CONVERTERDLL_D3D9_READBACK_SURFACE_H

#include "D3D9/d3d9_driver_functions.h"
#include "interception/hooks/D3D9/types.h"
#include <stdint.h>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* A surface in the memory of the processor that a render target of a Direct3D 9 device is copied to, so that its pixels can be read. A reset of the device leaves it alone. */
        class D3D9ReadbackSurface
        {
        public:
            D3D9ReadbackSurface();
            ~D3D9ReadbackSurface();

            D3D9ReadbackSurface           (const D3D9ReadbackSurface&) = delete;
            D3D9ReadbackSurface& operator=(const D3D9ReadbackSurface&) = delete;

            /* What the render target of the last request_copy() is like. */
            const Interception::Hooks::D3D9::D3DSURFACE_DESC& get_description() const;

            /* Lets the pixels be read, until unlock(). It waits for the graphics card to finish the copy. Returns false if it fails. */
            bool lock(const uint8_t** out_pixel_ptr_ptr,
                      uint32_t*       out_pitch_ptr);

            /* Asks the device to copy the render target to the surface, which is made anew if the size or the format is another one. Must not be called while the surface is locked. Returns
             * false if the device refuses.
             */
            bool request_copy(const D3D9DriverFunctions&                    in_functions,
                              Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                              Interception::Hooks::D3D9::IDirect3DSurface9* in_render_target_ptr);

            /* Does nothing if the surface is not locked. */
            void unlock();

        private:
            void release();

            Interception::Hooks::D3D9::D3DSURFACE_DESC    m_description;
            bool                                          m_is_locked;
            Interception::Hooks::D3D9::IDirect3DSurface9* m_surface_ptr;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_READBACK_SURFACE_H */
