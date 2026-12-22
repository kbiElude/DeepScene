/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_DRAW_START_LIST_H
#define STEREO_REPLAY_ENGINEDLL_DRAW_START_LIST_H

#include <stddef.h>
#include <stdint.h>
#include <utility>
#include <vector>

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* The calls at which the draws of a frame begin, each with a draw. Every call of a frame is looked up, nearly always in the order of the calls, so the list
             * remembers where the last look-up ended.
             */
            class DrawStartList
            {
            public:
                DrawStartList();

                /* A call that is in the list already gets the new draw. */
                void add  (const uint64_t& in_first_call_index,
                           const size_t&   in_n_draw);
                void clear();

                /* True if a draw begins at the call. The calls may be asked for in any order. */
                bool find (const uint64_t& in_call_index,
                           size_t*         out_n_draw_ptr);

            private:
                typedef std::pair<uint64_t, size_t> DrawStart; /* the first call, the draw */

                /* The position of the first entry at or after the call. */
                size_t find_position(const uint64_t& in_call_index) const;

                std::vector<DrawStart> m_draw_start_vec; /* by the call */
                size_t                 m_n_next;         /* where the last look-up ended: every entry before it is of an earlier call */
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_DRAW_START_LIST_H */
