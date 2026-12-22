/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for OverlayChunkSource: chunks of its own on top of another chunk source.
 */
#include <gtest/gtest.h>
#include "map_chunk_source.h"
#include "overlay_chunk_source.h"

TEST(OverlayChunkSource, AChunkOfItsOwnHidesTheOneOfTheBase)
{
    Tests::MapChunkSource base;

    base.chunk_map[1] = {1};
    base.chunk_map[2] = {2};

    Stereo::Replay::EngineDLL::OverlayChunkSource overlay(base);

    /* Nothing was added: the base answers. */
    EXPECT_EQ(overlay.get_data_chunk_ptr(1),
              base.get_data_chunk_ptr(1) );
    EXPECT_EQ(overlay.get_data_chunk_ptr(3),
              nullptr);

    overlay.set_chunk(1,
                      {10});

    const auto* first_chunk_ptr = overlay.get_data_chunk_ptr(1);

    overlay.set_chunk(3,
                      {30});

    /* A chunk stays where it is when another one is added. */
    ASSERT_NE(first_chunk_ptr,
              nullptr);
    EXPECT_EQ(overlay.get_data_chunk_ptr(1),
              first_chunk_ptr);
    EXPECT_EQ(first_chunk_ptr->at(0),
              10);
    EXPECT_EQ(overlay.get_data_chunk_ptr(2),
              base.get_data_chunk_ptr(2) );
    ASSERT_NE(overlay.get_data_chunk_ptr(3),
              nullptr);
    EXPECT_EQ(overlay.get_data_chunk_ptr(3)->at(0),
              30);
}
