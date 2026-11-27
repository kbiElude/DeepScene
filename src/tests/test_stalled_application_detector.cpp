/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for the rule that says when an application that hangs at its end has stalled: late enough after its first frame, and with no new
 * frame for long enough.
 */
#include <gtest/gtest.h>
#include "runtime/launcher/stalled_application_detector.h"

TEST(StalledApplicationDetectorTest, AnApplicationThatHasShownNothingIsNotStalled)
{
    Stereo::Launcher::StalledApplicationDetector detector(10,
                                                          2);

    EXPECT_FALSE(detector.update(0,
                                 0) );
    EXPECT_FALSE(detector.update(1000000,
                                 0) );
}

TEST(StalledApplicationDetectorTest, APauseBeforeTheKnownEndIsLeftAlone)
{
    Stereo::Launcher::StalledApplicationDetector detector(10,
                                                          2);

    EXPECT_FALSE(detector.update(1000,
                                 1) );
    EXPECT_FALSE(detector.update(10999,
                                 1) );
}

TEST(StalledApplicationDetectorTest, TheTimeIsCountedFromTheFirstFrame)
{
    Stereo::Launcher::StalledApplicationDetector detector(10,
                                                          2);

    EXPECT_FALSE(detector.update(0,
                                 0) );
    EXPECT_FALSE(detector.update(50000,
                                 1) );
    EXPECT_FALSE(detector.update(59999,
                                 1) );
    EXPECT_TRUE (detector.update(60000,
                                 1) );
}

TEST(StalledApplicationDetectorTest, AnApplicationThatStillShowsFramesIsNotEndedHoweverLateItIs)
{
    Stereo::Launcher::StalledApplicationDetector detector(10,
                                                          2);

    EXPECT_FALSE(detector.update(0,
                                 1) );

    /* One frame every 1.9 seconds, which is slow but not stalled. */
    for (uint64_t n_frame = 2;
                  n_frame < 100;
                ++n_frame)
    {
        EXPECT_FALSE(detector.update(n_frame * 1900,
                                     n_frame) );
    }

    EXPECT_FALSE(detector.update(99 * 1900 + 1999,
                                 99) );
    EXPECT_TRUE (detector.update(99 * 1900 + 2000,
                                 99) );
}
