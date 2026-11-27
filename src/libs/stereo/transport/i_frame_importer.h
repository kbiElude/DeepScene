/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_TRANSPORT_I_FRAME_IMPORTER_H
#define STEREO_TRANSPORT_I_FRAME_IMPORTER_H

#include "stereo/transport/types.h"
#include <string>

namespace Stereo
{
    namespace Transport
    {
        /* The consumer's end of a channel. It makes the newest frame available to whatever shows it (see ImportedFrame). A frame is valid
         * until it is released. A consumer that can take shared textures says so, makes them when they are asked for, and offers them;
         * the methods for that do nothing for a transport that has no such kind.
         */
        class IFrameImporter
        {
        public:
            virtual ~IFrameImporter() = default;

            /* Returns the newest frame in out_frame_ptr. Returns false if there is none yet. */
            virtual bool acquire(ImportedFrame* out_frame_ptr) = 0;

            /* Call it when the acquired frame is no longer needed. */
            virtual void release() = 0;

            /* See FrameChannel::get_shared_images_request(). */
            virtual bool get_shared_images_request(SharedImagesRequest* out_request_ptr) const
            {
                (void) out_request_ptr;

                return false;
            }

            /* See FrameChannel::get_shared_fence_name() and get_shared_texture_name(). */
            virtual std::wstring get_shared_fence_name(const uint32_t& in_generation) const
            {
                (void) in_generation;

                return std::wstring();
            }

            virtual std::wstring get_shared_texture_name(const uint32_t& in_generation,
                                                         const uint32_t& in_slot) const
            {
                (void) in_generation;
                (void) in_slot;

                return std::wstring();
            }

            /* Says that the consumer takes shared textures as well as host memory. */
            virtual void accept_shared_images()
            {
                /* Stub */
            }

            /* See FrameChannel::set_shared_images_offer(). */
            virtual void set_shared_images_offer(const SharedImagesOffer& in_offer)
            {
                (void) in_offer;
            }

            /* set_pace_delay_us() sets how long, in microseconds, the producer waits after a signal. signal_pace() tells the producer that the
             * screen is about to want a frame (see FrameChannel::signal_pace()). Both do nothing for a transport that has no producer to hold
             * back.
             */
            virtual void set_pace_delay_us(const uint32_t& in_delay_us)
            {
                (void) in_delay_us;
            }

            virtual void signal_pace()
            {
                /* Stub */
            }

            /* Sets the ratio of the viewer's eye distance to the eye distance that the producer's separation is made for (see
             * FrameChannel::get_ipd_scale()).
             */
            virtual void set_ipd_scale(const float& in_ipd_scale)
            {
                (void) in_ipd_scale;
            }
        };
    }
}

#endif /* STEREO_TRANSPORT_I_FRAME_IMPORTER_H */
