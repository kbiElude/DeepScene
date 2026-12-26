/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/finished_application_detector.h"

Stereo::Core::FinishedApplicationDetector::FinishedApplicationDetector(const Analysis::Recipe::FinishCondition& in_condition)
    :m_condition                       (in_condition),
     m_first_empty_frame_n_milliseconds(0),
     m_has_full_frame                  (false),
     m_is_finished                     (false),
     m_is_in_empty_run                 (false)
{
    /* Stub */
}

bool Stereo::Core::FinishedApplicationDetector::on_frame_ended(const uint64_t& in_n_draws,
                                                               const uint64_t& in_now_n_milliseconds)
{
    constexpr uint64_t N_MILLISECONDS_IN_SECOND = 1000;

    const uint64_t n_milliseconds_needed = m_condition.for_n_seconds * N_MILLISECONDS_IN_SECOND;

    if (in_n_draws > m_condition.n_draws_max)
    {
        m_has_full_frame  = true;
        m_is_in_empty_run = false;
    }
    else
    if (m_has_full_frame)
    {
        if (m_is_in_empty_run == false)
        {
            m_first_empty_frame_n_milliseconds = in_now_n_milliseconds;
            m_is_in_empty_run                  = true;
        }

        if (n_milliseconds_needed                                      != 0                     &&
            in_now_n_milliseconds - m_first_empty_frame_n_milliseconds >= n_milliseconds_needed)
        {
            m_is_finished = true;
        }
    }

    return m_is_finished;
}
