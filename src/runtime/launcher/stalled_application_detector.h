/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_LAUNCHER_STALLED_APPLICATION_DETECTOR_H
#define STEREO_LAUNCHER_STALLED_APPLICATION_DETECTOR_H

#include <stdint.h>

namespace Stereo
{
    namespace Launcher
    {
        /* Tells when an application that is known to hang at its end has stalled: at least a given time has passed since its first frame,
         * and no new frame has come for another given time. Only the passing of time counts, not how many frames there are.
         */
        class StalledApplicationDetector
        {
        public:
            StalledApplicationDetector(const uint32_t& in_after_n_seconds,
                                       const uint32_t& in_no_frames_n_seconds);

            /* Takes the number of frames that the application has passed on so far, as seen at a time given in milliseconds from any fixed
             * start. Returns true if the application has stalled.
             */
            bool update(const uint64_t& in_now_n_milliseconds,
                        const uint64_t& in_n_frames);

        private:
            uint64_t m_after_n_milliseconds;
            uint64_t m_first_frame_n_milliseconds;  /* when the first frame was seen; valid if m_has_frame        */
            bool     m_has_frame;
            uint64_t m_last_change_n_milliseconds;  /* when the number of frames was last seen to change          */
            uint64_t m_last_n_frames;
            uint64_t m_no_frames_n_milliseconds;
        };
    }
}

#endif /* STEREO_LAUNCHER_STALLED_APPLICATION_DETECTOR_H */
