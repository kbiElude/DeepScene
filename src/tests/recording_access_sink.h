/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef TESTS_RECORDING_ACCESS_SINK_H
#define TESTS_RECORDING_ACCESS_SINK_H

#include "analysis/api_dump_analysis/i_access_sink.h"
#include <stdint.h>
#include <vector>

namespace Tests
{
    /* Keeps the accesses that the model builder tells of. */
    class RecordingAccessSink : public Analysis::APIDumpAnalysis::IAccessSink
    {
    public:
        void on_access(const Analysis::APIDumpAnalysis::AccessEvent& in_event) override
        {
            event_vec.push_back(in_event);
        }

        void on_frame_ended(const uint64_t& in_frame_index,
                            const uint64_t& in_first_call_index,
                            const uint64_t& in_last_call_index) override
        {
            (void) in_frame_index;
            (void) in_first_call_index;
            (void) in_last_call_index;
        }

        std::vector<Analysis::APIDumpAnalysis::AccessEvent> event_vec;
    };
}

#endif /* TESTS_RECORDING_ACCESS_SINK_H */
