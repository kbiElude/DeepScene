/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_HOST_MEMORY_EXPORTER_H
#define STEREO_CONVERTERDLL_D3D9_HOST_MEMORY_EXPORTER_H

#include "D3D9/d3d9_driver_functions.h"
#include "D3D9/d3d9_readback_surface.h"
#include "threaded_host_memory_exporter_base.h"
#include <array>
#include <stdint.h>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Passes the images of a Direct3D 9 device to the channel through host memory. Its left surface (see ExportSource) has both eyes side by side (see D3D9SideBySideTarget), so one copy
         * is made for the two of them. There is no right surface.
         */
        class D3D9HostMemoryExporter : public ThreadedHostMemoryExporterBase
        {
        public:
            /* The channel must outlive the exporter; the exporter announces on it what it offers. */
            D3D9HostMemoryExporter(Stereo::Transport::FrameChannel*     inout_channel_ptr,
                                   const Analysis::Recipe::FramePacing& in_frame_pacing);

            ~D3D9HostMemoryExporter() override;

            D3D9HostMemoryExporter           (const D3D9HostMemoryExporter&) = delete;
            D3D9HostMemoryExporter& operator=(const D3D9HostMemoryExporter&) = delete;

        private:
            bool lock_images   (const uint32_t&                        in_n_set,
                                LockedEyeImages*                       out_images_ptr) override;
            bool request_images(const Stereo::Transport::ExportSource& in_source,
                                const uint32_t&                        in_n_set)       override;
            void unlock_images (const uint32_t&                        in_n_set)       override;

            void*                                   m_device_ptr; /* that the functions are of; nullptr before the first frame */
            D3D9DriverFunctions                     m_functions;
            std::array<D3D9ReadbackSurface, N_SETS> m_readback_surface_array;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_HOST_MEMORY_EXPORTER_H */
