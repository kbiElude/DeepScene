/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CORE_FINISHED_APPLICATION_DETECTOR_H
#define STEREO_CORE_FINISHED_APPLICATION_DETECTOR_H

#include "analysis/recipe/types.h"
#include <stdint.h>

namespace Stereo
{
    namespace Core
    {
        /* Tells when an application that never closes by itself has shown everything: for some time, its frames have had almost no draws (see
         * Analysis::Recipe::FinishCondition). The frames before the first one with more draws do not count, because a loading screen looks the same.
         */
        class FinishedApplicationDetector
        {
        public:
            explicit FinishedApplicationDetector(const Analysis::Recipe::FinishCondition& in_condition);

            /* Takes the number of draws that a frame had, at the time it ended, in milliseconds from any fixed start. Returns true from the frame on that shows that
             * the application has finished; always false if the recipe has no condition.
             */
            bool on_frame_ended(const uint64_t& in_n_draws,
                                const uint64_t& in_now_n_milliseconds);

        private:
            Analysis::Recipe::FinishCondition m_condition;
            uint64_t                          m_first_empty_frame_n_milliseconds; /* when the current run of frames with few draws began; valid if m_is_in_empty_run */
            bool                              m_has_full_frame;                   /* a frame with more draws has been seen                                           */
            bool                              m_is_finished;
            bool                              m_is_in_empty_run;
        };
    }
}

#endif /* STEREO_CORE_FINISHED_APPLICATION_DETECTOR_H */
