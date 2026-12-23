/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D8_HOST_MEMORY_EXPORTER_H
#define STEREO_CONVERTERDLL_D3D8_HOST_MEMORY_EXPORTER_H

#include "interception/hooks/D3D8/types.h"
#include "threaded_host_memory_exporter_base.h"
#include <array>
#include <stdint.h>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Passes a Direct3D 8 device's eye images to the channel through host memory (Direct3D 8 cannot share surfaces across GPUs).
         * The device calls go through its virtual table.
         * Source (see ExportSource): null left = the back buffer; null right = one eye; both = channel image twice as wide. */
        class D3D8HostMemoryExporter : public ThreadedHostMemoryExporterBase
        {
        public:
            /* The channel must outlive the exporter; the exporter announces on it what it offers. */
            D3D8HostMemoryExporter(Stereo::Transport::FrameChannel*     inout_channel_ptr,
                                   const Analysis::Recipe::FramePacing& in_frame_pacing);

            ~D3D8HostMemoryExporter() override;

            D3D8HostMemoryExporter(const D3D8HostMemoryExporter&)            = delete;
            D3D8HostMemoryExporter& operator=(const D3D8HostMemoryExporter&) = delete;

        private:
            /* The system-memory copy of the surface of one eye. */
            struct Staging
            {
                Interception::Hooks::D3D8::D3DSURFACE_DESC    description = {};
                bool                                          is_locked   = false;
                Interception::Hooks::D3D8::IDirect3DSurface8* surface_ptr = nullptr;
            };

            /* What one frame is copied to. Follows Staging, which it depends on. */
            struct StagingSet
            {
                uint32_t                    n_eyes        = 0; /* 1: only the left surface is used */
                std::array<Staging, N_EYES> staging_array;
            };

            /* Ensures the staging surface has the description's size and format; keeps the existing one if it fits. */
            bool ensure_staging(void*                                             in_device_ptr,
                                const Interception::Hooks::D3D8::D3DSURFACE_DESC& in_description,
                                Staging*                                          inout_staging_ptr);

            bool lock_images(const uint32_t&  in_n_set,
                             LockedEyeImages* out_images_ptr) override;

            /* Locks the staging surface for reading. Returns false if it cannot be locked. */
            bool lock_staging(Staging*        inout_staging_ptr,
                              const uint8_t** out_bits_ptr_ptr,
                              uint32_t*       out_pitch_ptr);

            void release_staging(Staging* inout_staging_ptr);

            bool request_images(const Stereo::Transport::ExportSource& in_source,
                                const uint32_t&                        in_n_set) override;

            void unlock_images(const uint32_t& in_n_set) override;

            void unlock_staging(Staging* inout_staging_ptr);

            std::array<StagingSet, N_SETS> m_staging_set_array;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D8_HOST_MEMORY_EXPORTER_H */
