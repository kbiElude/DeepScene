/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for DrawStartList: the calls at which the draws of a frame begin.
 */
#include <gtest/gtest.h>
#include "draw_start_list.h"
#include <map>
#include <random>

TEST(DrawStartList, AnEmptyListHasNoDraw)
{
    size_t                                   n_draw = 0;
    Stereo::Replay::EngineDLL::DrawStartList list;

    EXPECT_FALSE(list.find(0,
                          &n_draw) );
}

TEST(DrawStartList, ACallIsFoundInEveryExecutionOfTheFrame)
{
    size_t                                   n_draw = 0;
    Stereo::Replay::EngineDLL::DrawStartList list;

    list.add(10, 0);
    list.add(20, 3);

    for (uint32_t n_execution = 0;
                  n_execution < 2;
                ++n_execution)
    {
        EXPECT_FALSE(list.find(9,
                              &n_draw) );
        ASSERT_TRUE (list.find(10,
                              &n_draw) );
        EXPECT_EQ   (n_draw,
                     0u);

        /* The same call again. */
        EXPECT_TRUE (list.find(10,
                              &n_draw) );
        EXPECT_FALSE(list.find(15,
                              &n_draw) );
        ASSERT_TRUE (list.find(20,
                              &n_draw) );
        EXPECT_EQ   (n_draw,
                     3u);
        EXPECT_FALSE(list.find(21,
                              &n_draw) );
    }

    list.clear();

    EXPECT_FALSE(list.find(10,
                          &n_draw) );
}

TEST(DrawStartList, ItAnswersAsAMapDoesInAnyOrder)
{
    constexpr uint32_t N_CALLS    = 200;
    constexpr uint32_t N_LISTS    = 50;
    constexpr uint32_t N_LOOK_UPS = 500;

    std::mt19937 generator(1);

    for (uint32_t n_list = 0;
                  n_list < N_LISTS;
                ++n_list)
    {
        std::map<uint64_t, size_t>               expected_map;
        Stereo::Replay::EngineDLL::DrawStartList list;

        /* Calls in no order, some of them twice. */
        for (size_t n_draw = 0;
                    n_draw < N_CALLS / 2;
                  ++n_draw)
        {
            const uint64_t call_index = generator() % N_CALLS;

            expected_map[call_index] = n_draw;

            list.add(call_index,
                     n_draw);
        }

        for (uint32_t n_look_up = 0;
                      n_look_up < N_LOOK_UPS;
                    ++n_look_up)
        {
            /* In order, with a jump from time to time. */
            const uint64_t call_index        = (n_look_up % 7 == 0) ? generator() % N_CALLS
                                                                    : n_look_up   % N_CALLS;
            const auto     expected_iterator = expected_map.find(call_index);
            size_t         n_draw            = 0;
            const bool     is_found          = list.find(call_index,
                                                        &n_draw);

            ASSERT_EQ(is_found,
                      expected_iterator != expected_map.end() );

            if (is_found)
            {
                ASSERT_EQ(n_draw,
                          expected_iterator->second);
            }
        }
    }
}
