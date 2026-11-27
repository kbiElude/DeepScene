/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stalled_application_detector.h"

Stereo::Launcher::StalledApplicationDetector::StalledApplicationDetector(const uint32_t& in_after_n_seconds,
                                                                         const uint32_t& in_no_frames_n_seconds)
    :m_after_n_milliseconds      (static_cast<uint64_t>(in_after_n_seconds) * 1000),
     m_first_frame_n_milliseconds(0),
     m_has_frame                 (false),
     m_last_change_n_milliseconds(0),
     m_last_n_frames             (0),
     m_no_frames_n_milliseconds  (static_cast<uint64_t>(in_no_frames_n_seconds) * 1000)
{
    /* Stub */
}

bool Stereo::Launcher::StalledApplicationDetector::update(const uint64_t& in_now_n_milliseconds,
                                                          const uint64_t& in_n_frames)
{
    bool result = false;

    if (in_n_frames != m_last_n_frames)
    {
        if (m_has_frame == false)
        {
            m_first_frame_n_milliseconds = in_now_n_milliseconds;
            m_has_frame                  = true;
        }

        m_last_change_n_milliseconds = in_now_n_milliseconds;
        m_last_n_frames              = in_n_frames;
    }

    if (m_has_frame)
    {
        result = (in_now_n_milliseconds - m_first_frame_n_milliseconds >= m_after_n_milliseconds     &&
                  in_now_n_milliseconds - m_last_change_n_milliseconds >= m_no_frames_n_milliseconds);
    }

    return result;
}
