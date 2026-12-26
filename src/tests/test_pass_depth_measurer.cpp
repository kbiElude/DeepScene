/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for PassDepthMeasurer: which passes are measured, and the depth that a frame gets from them.
 */
#include <gtest/gtest.h>
#include "stereo/core/pass_depth_measurer.h"
#include <cmath>
#include <vector>

namespace
{
    /* Window depths that grow from 0.2 to 0.8. */
    std::vector<float> make_depths()
    {
        std::vector<float> result;

        for (uint32_t n_depth = 0;
                      n_depth < 1000;
                    ++n_depth)
        {
            result.push_back(0.2f + 0.6f * static_cast<float>(n_depth) / 1000.0f);
        }

        return result;
    }

    /* The projection of glFrustum with a near plane at 1 and a far one at 1000, and the x scale 2. */
    std::array<float, 16> make_perspective()
    {
        return {2.0f, 0.0f,  0.0f,               0.0f,
                0.0f, 2.0f,  0.0f,               0.0f,
                0.0f, 0.0f, -1001.0f / 999.0f,  -1.0f,
                0.0f, 0.0f, -2000.0f / 999.0f,   0.0f};
    }

    std::array<float, 16> make_identity()
    {
        return {1.0f, 0.0f, 0.0f, 0.0f,
                0.0f, 1.0f, 0.0f, 0.0f,
                0.0f, 0.0f, 1.0f, 0.0f,
                0.0f, 0.0f, 0.0f, 1.0f};
    }
}

TEST(PassDepthMeasurer, AMeasurerThatIsOffAsksForNoProjectionAndReadsNoPass)
{
    Stereo::Core::PassDepthMeasurer measurer(false /* in_is_measuring */,
                                             0.01f);

    EXPECT_FALSE(measurer.needs_projection() );

    measurer.on_affected_draw(make_perspective() );

    EXPECT_FALSE(measurer.end_pass() );
}

TEST(PassDepthMeasurer, APassIsReadIfAnAffectedDrawOfItHasAPerspectiveProjection)
{
    Stereo::Core::PassDepthMeasurer measurer(true /* in_is_measuring */,
                                             0.01f);

    measurer.on_affected_draw(make_identity() );

    EXPECT_TRUE(measurer.needs_projection() );

    measurer.on_affected_draw(make_perspective() );

    EXPECT_FALSE(measurer.needs_projection() );
    EXPECT_TRUE (measurer.end_pass() );

    /* The next pass starts with nothing. */
    EXPECT_TRUE (measurer.needs_projection() );
    EXPECT_FALSE(measurer.end_pass() );
}

TEST(PassDepthMeasurer, ADepthReadAtOnceBelongsToTheFrameBeingMade)
{
    Stereo::Core::PassDepthMeasurer measurer(true /* in_is_measuring */,
                                             0.01f);
    const std::vector<float>        depth_vec = make_depths();
    Stereo::Core::DepthRange        range;
    float                           x_scale   = 0.0f;

    measurer.on_affected_draw(make_perspective() );

    ASSERT_TRUE(measurer.end_pass() );

    measurer.add_result_now(depth_vec.data(),
                            depth_vec.size(),
                            false); /* in_is_depth_unwritten */
    measurer.end_frame     (0);

    ASSERT_TRUE(measurer.take_ready(&range,
                                    &x_scale) );

    EXPECT_FLOAT_EQ(x_scale,
                    2.0f);
    EXPECT_GT      (range.near_depth,
                    1.0f);
    EXPECT_GT      (range.median_depth,
                    range.near_depth);
    EXPECT_GT      (range.far_depth,
                    range.median_depth);
}

TEST(PassDepthMeasurer, WhatIsBehindDrawsThatWriteNoDepthIsInfinitelyFarAway)
{
    const std::vector<float>        depth_vec = make_depths();
    Stereo::Core::PassDepthMeasurer measurer(true /* in_is_measuring */,
                                             0.01f);

    for (const bool is_read_later : {false, true})
    {
        Stereo::Core::DepthRange       range;
        Stereo::Core::PendingDepthRead read;
        float                          x_scale = 0.0f;

        measurer.on_affected_draw(make_perspective() );

        ASSERT_TRUE(measurer.end_pass() );

        if (is_read_later)
        {
            measurer.add_pending(0,
                                 true); /* in_is_depth_unwritten */

            ASSERT_TRUE(measurer.pop_pending(false, /* in_only_older_frames */
                                            &read) );

            measurer.add_result(read,
                                depth_vec.data(),
                                depth_vec.size() );
        }
        else
        {
            measurer.add_result_now(depth_vec.data(),
                                    depth_vec.size(),
                                    true); /* in_is_depth_unwritten */
        }

        measurer.end_frame(0);

        ASSERT_TRUE(measurer.take_ready(&range,
                                        &x_scale) );

        EXPECT_TRUE(range.is_depth_unwritten);
        EXPECT_TRUE(std::isinf(range.far_depth) );
        EXPECT_GT  (range.near_depth, 1.0f);
    }
}

TEST(PassDepthMeasurer, ADepthThatComesLaterBelongsToTheFrameItsReadStartedIn)
{
    Stereo::Core::PassDepthMeasurer measurer(true /* in_is_measuring */,
                                             0.01f);
    const std::vector<float>        depth_vec = make_depths();
    Stereo::Core::PendingDepthRead  read;
    Stereo::Core::DepthRange        range;
    float                           x_scale   = 0.0f;

    measurer.on_affected_draw(make_perspective() );

    ASSERT_TRUE(measurer.end_pass() );

    measurer.add_pending(3,
                         false); /* in_is_depth_unwritten */
    measurer.end_frame  (1);

    EXPECT_FALSE(measurer.take_ready(&range,
                                     &x_scale) );

    ASSERT_TRUE(measurer.pop_pending(true /* in_only_older_frames */,
                                     &read) );

    EXPECT_EQ(read.slot,
              3u);

    measurer.add_result(read,
                        depth_vec.data(),
                        depth_vec.size() );
    measurer.end_frame (1);

    EXPECT_TRUE(measurer.take_ready(&range,
                                    &x_scale) );
}

TEST(PassDepthMeasurer, APassWithOneDepthEverywhereGivesTheFrameNone)
{
    Stereo::Core::PassDepthMeasurer measurer(true /* in_is_measuring */,
                                             0.01f);
    const std::vector<float>        depth_vec(1000,
                                              0.5f);
    Stereo::Core::DepthRange        range;
    float                           x_scale   = 0.0f;

    measurer.on_affected_draw(make_perspective() );

    ASSERT_TRUE(measurer.end_pass() );

    measurer.add_result_now(depth_vec.data(),
                            depth_vec.size(),
                            false); /* in_is_depth_unwritten */
    measurer.end_frame     (0);

    EXPECT_FALSE(measurer.take_ready(&range,
                                     &x_scale) );
}

TEST(PassDepthMeasurer, ASmallPartOfThePictureIsEnoughOnlyForDrawsThatWriteNoDepth)
{
    /* The rest of the picture was not drawn to. */
    std::vector<float>              depth_vec = make_depths();
    Stereo::Core::PassDepthMeasurer measurer(true /* in_is_measuring */,
                                             0.01f);

    depth_vec.resize(depth_vec.size() * 200,
                     1.0f);

    for (const bool is_depth_unwritten : {false, true})
    {
        Stereo::Core::DepthRange range;
        float                    x_scale = 0.0f;

        measurer.on_affected_draw(make_perspective() );

        ASSERT_TRUE(measurer.end_pass() );

        measurer.add_result_now(depth_vec.data(),
                                depth_vec.size(),
                                is_depth_unwritten);
        measurer.end_frame     (0);

        EXPECT_EQ(measurer.take_ready(&range,
                                      &x_scale),
                  is_depth_unwritten);
    }
}
