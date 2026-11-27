/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_HOST_MEMORY_EXPORTER_BASE_H
#define STEREO_CONVERTERDLL_HOST_MEMORY_EXPORTER_BASE_H

#include "analysis/recipe/types.h"
#include "stereo/transport/frame_channel.h"
#include "stereo/transport/i_frame_exporter.h"
#include <stdint.h>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The base of the exporters that pass the images through the host memory of the frame channel. It offers that transport kind, to which
         * a derived exporter can add better ones, and it keeps time the same way for all of them: pace() waits for the viewer, and holds the
         * application to a rate as the recipe says (see Analysis::Recipe::FramePacing).
         */
        class HostMemoryExporterBase : public Stereo::Transport::IFrameExporter
        {
        public:
            Stereo::Transport::TransportKindMask get_offered_kinds() const override;

        protected:
            /* The channel must outlive the exporter. The constructor registers the offered transport kind on the channel. */
            HostMemoryExporterBase(Stereo::Transport::FrameChannel*     inout_channel_ptr,
                                   const Analysis::Recipe::FramePacing& in_frame_pacing);

            ~HostMemoryExporterBase() override;

            Stereo::Transport::FrameChannel* get_channel_ptr() const;

            /* Returns false until the other side reports that it accepts the host memory transport kind. */
            bool is_host_memory_negotiated() const;

            /* Waits until the screen wants a frame, then holds the application to the rate that the frame pacing gives, if it gives one.
             * Returns true if a screen kept the time. Call it once per frame.
             */
            bool pace();

        private:
            /* The rate that the application is held to, given whether a screen keeps time: the rate of the frame pacing without a screen, and
             * never more than its ceiling. 0: it is not held.
             */
            float get_held_frame_rate(const bool& in_is_paced_by_screen) const;

            /* Blocks the calling thread until the next frame is due, so that at most in_n_frames_per_second frames per second pass through it. The first
             * frame is not held. The thread sleeps in whole milliseconds, so the system timer must tick that often (timeBeginPeriod).
             */
            void hold_to_frame_rate(const int64_t& in_n_frames_per_second);

            /* Makes the next frame that hold_to_frame_rate() sees count from now, after a frame that was not held. */
            void restart_frame_rate_clock();

            /* Waits until the screen wants a frame. Returns false if the wait timed out. */
            bool wait_for_screen();

            Stereo::Transport::FrameChannel* m_channel_ptr;
            Analysis::Recipe::FramePacing    m_frame_pacing;
            int64_t                          m_last_frame_qpc; /* time of the last frame that was held to a rate or that started the clock; 0: none yet */
            bool                             m_uses_fine_timer; /* the frame pacing can hold the application */
        };
    }
}

#endif /* STEREO_CONVERTERDLL_HOST_MEMORY_EXPORTER_BASE_H */
