/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_TRANSPORT_CHANNEL_FRAME_IMPORTER_H
#define STEREO_TRANSPORT_CHANNEL_FRAME_IMPORTER_H

#include "stereo/transport/frame_channel.h"
#include "stereo/transport/i_frame_importer.h"
#include <memory>

namespace Stereo
{
    namespace Transport
    {
        /* Takes the frames of the channel. It tells the channel that it accepts host memory, and shared textures once accept_shared_images()
         * is called.
         */
        class ChannelFrameImporter : public IFrameImporter
        {
        public:
            explicit ChannelFrameImporter(std::unique_ptr<FrameChannel> in_channel_ptr);

            void         accept_shared_images     ()                                         override;
            bool         acquire                  (ImportedFrame*           out_frame_ptr)   override;
            std::wstring get_shared_fence_name    (const uint32_t&          in_generation)   const override;
            bool         get_shared_images_request(SharedImagesRequest*     out_request_ptr) const override;
            std::wstring get_shared_texture_name  (const uint32_t&          in_generation,
                                                   const uint32_t&          in_slot) const override;
            void         release                  ()                                         override;
            void         set_ipd_scale            (const float&             in_ipd_scale)    override;
            void         set_pace_delay_us        (const uint32_t&          in_delay_us)     override;
            void         set_shared_images_offer  (const SharedImagesOffer& in_offer)        override;
            void         signal_pace              ()                                         override;

        private:
            std::unique_ptr<FrameChannel> m_channel_ptr;
        };
    }
}

#endif /* STEREO_TRANSPORT_CHANNEL_FRAME_IMPORTER_H */
