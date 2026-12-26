/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for FinishedApplicationDetector: only a long run of almost empty frames after a full one is the end of an application.
 */
#include <gtest/gtest.h>
#include "stereo/core/finished_application_detector.h"

static Stereo::Core::FinishedApplicationDetector get_detector()
{
    Analysis::Recipe::FinishCondition condition;

    condition.for_n_seconds = 3;
    condition.n_draws_max   = 1;

    return Stereo::Core::FinishedApplicationDetector(condition);
}

TEST(FinishedApplicationDetectorTest, ALoadingScreenIsNotTheEndHoweverLongItLasts)
{
    auto detector = get_detector();

    for (uint64_t now_n_milliseconds = 0;
                  now_n_milliseconds < 100000;
                  now_n_milliseconds += 1000)
    {
        EXPECT_FALSE(detector.on_frame_ended(1,
                                             now_n_milliseconds) );
    }
}

TEST(FinishedApplicationDetectorTest, TheApplicationHasFinishedWhenItsFramesStayAlmostEmpty)
{
    auto detector = get_detector();

    EXPECT_FALSE(detector.on_frame_ended(500,
                                         1000) );
    EXPECT_FALSE(detector.on_frame_ended(1,
                                         2000) );
    EXPECT_FALSE(detector.on_frame_ended(0,
                                         4999) );
    EXPECT_TRUE (detector.on_frame_ended(1,
                                         5000) );

    /* It stays finished. */
    EXPECT_TRUE (detector.on_frame_ended(500,
                                         5001) );
}

TEST(FinishedApplicationDetectorTest, AFrameWithMoreDrawsStartsTheTimeAgain)
{
    auto detector = get_detector();

    EXPECT_FALSE(detector.on_frame_ended(500,
                                         0) );
    EXPECT_FALSE(detector.on_frame_ended(1,
                                         1000) );
    EXPECT_FALSE(detector.on_frame_ended(2,
                                         3900) ) << "two draws are more than one: the logo at the end of Ceasefire";
    EXPECT_FALSE(detector.on_frame_ended(1,
                                         4000) );
    EXPECT_FALSE(detector.on_frame_ended(1,
                                         6999) );
    EXPECT_TRUE (detector.on_frame_ended(1,
                                         7000) );
}

TEST(FinishedApplicationDetectorTest, WithoutAConditionNothingIsTheEnd)
{
    Stereo::Core::FinishedApplicationDetector detector = Stereo::Core::FinishedApplicationDetector(Analysis::Recipe::FinishCondition() );

    EXPECT_FALSE(detector.on_frame_ended(500,
                                         0) );
    EXPECT_FALSE(detector.on_frame_ended(0,
                                         1000) );
    EXPECT_FALSE(detector.on_frame_ended(0,
                                         1000000) );
}
