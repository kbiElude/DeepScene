/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for CameraScaleHistory: the scale of the camera of a frame is asked for one or two frames later.
 */
#include <gtest/gtest.h>
#include "camera_scale_history.h"

namespace
{
    void add_draw(const float&                              in_x_scale,
                  Stereo::ConverterDLL::CameraScaleHistory* inout_history_ptr)
    {
        Analysis::APIDumpAnalysis::DrawProjection projection;

        projection.x_scale = in_x_scale;

        inout_history_ptr->add_draw(projection);
    }
}

TEST(CameraScaleHistory, AFrameWithoutDrawsHasNoScale)
{
    Stereo::ConverterDLL::CameraScaleHistory history;

    add_draw(2.0f,
            &history);

    history.end_frame();
    history.end_frame();

    EXPECT_EQ(history.get_last_x_scale       (), 0.0f);
    EXPECT_EQ(history.get_second_last_x_scale(), 2.0f);
}

TEST(CameraScaleHistory, TheFrameBeingMadeIsNotPartOfIt)
{
    Stereo::ConverterDLL::CameraScaleHistory history;

    add_draw(2.0f,
            &history);

    EXPECT_EQ(history.get_last_x_scale(), 0.0f);

    history.end_frame();

    add_draw(3.0f,
            &history);

    EXPECT_EQ(history.get_last_x_scale       (), 2.0f);
    EXPECT_EQ(history.get_second_last_x_scale(), 0.0f);

    history.end_frame();

    EXPECT_EQ(history.get_last_x_scale       (), 3.0f);
    EXPECT_EQ(history.get_second_last_x_scale(), 2.0f);
}
