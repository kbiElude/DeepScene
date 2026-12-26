/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for EyeShiftPlanner: what the shift does to points at known depths, and when there is none.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/recipe_applier.h"
#include "stereo/core/eye_shift_planner.h"

namespace
{
    constexpr float DISTANCE   = 8.0f;
    constexpr float SCALE_X    = 1.5f;
    constexpr float SEPARATION = 0.4f;

    /* Where a point at the depth in_w is on the screen after the shift, against where it was (-1 to 1 is the width of the picture). */
    float get_screen_shift(const Stereo::Core::EyeShift& in_shift,
                           const float&                  in_w)
    {
        return (in_shift.x_offset + in_shift.x_offset_per_w * in_w) / in_w;
    }
}

TEST(EyeShiftPlanner, WhatIsAtTheConvergenceDistanceStaysInPlace)
{
    for (const auto eye : {Analysis::Recipe::Eye::LEFT, Analysis::Recipe::Eye::RIGHT})
    {
        const auto shift = Stereo::Core::EyeShiftPlanner::plan(eye,
                                                               SEPARATION,
                                                               DISTANCE,
                                                               SCALE_X);

        EXPECT_NE  (shift.x_offset,
                    0.0f);
        EXPECT_NEAR(get_screen_shift(shift,
                                     DISTANCE),
                    0.0f,
                    1e-6f);
    }
}

TEST(EyeShiftPlanner, NearThingsStandInFrontOfTheScreenAndFarOnesBehindIt)
{
    const auto left  = Stereo::Core::EyeShiftPlanner::plan(Analysis::Recipe::Eye::LEFT,
                                                           SEPARATION,
                                                           DISTANCE,
                                                           SCALE_X);
    const auto right = Stereo::Core::EyeShiftPlanner::plan(Analysis::Recipe::Eye::RIGHT,
                                                           SEPARATION,
                                                           DISTANCE,
                                                           SCALE_X);

    /* In front of the screen, the image of the left eye is to the right of that of the right eye. */
    for (const float depth : {2.0f, 4.0f, 16.0f, 100.0f})
    {
        const float parallax = (get_screen_shift(left,
                                                 depth) - get_screen_shift(right,
                                                                           depth) ) * 0.5f;

        EXPECT_NEAR(parallax,
                    SCALE_X * SEPARATION * (1.0f / depth - 1.0f / DISTANCE) * 0.5f,
                    1e-6f);
        EXPECT_EQ  (parallax > 0.0f,
                    depth    < DISTANCE);
    }
}

TEST(EyeShiftPlanner, TheNearestSurfaceGetsTheParallaxThatTheComfortLimitsAllow)
{
    Analysis::Recipe::Comfort comfort;

    comfort.max_near_parallax = 0.03f;

    const float nearest = 3.0f;
    const auto  limits  = Analysis::Recipe::RecipeApplier::get_comfort_limits(comfort,
                                                                              nullptr,
                                                                              DISTANCE,
                                                                              nearest,
                                                                              50.0f,
                                                                              SCALE_X);
    const auto  left    = Stereo::Core::EyeShiftPlanner::plan(Analysis::Recipe::Eye::LEFT,
                                                              limits.max_separation,
                                                              limits.distance,
                                                              SCALE_X);

    /* The images of the eyes are twice that of one apart, and the picture is 2 wide. */
    EXPECT_NEAR(get_screen_shift(left,
                                 nearest),
                comfort.max_near_parallax,
                1e-6f);
}

TEST(EyeShiftPlanner, ThereIsNoShiftWithoutADistanceOrAScale)
{
    for (const auto& input : {std::pair<float, float>(0.0f, SCALE_X), std::pair<float, float>(DISTANCE, 0.0f)})
    {
        const auto shift = Stereo::Core::EyeShiftPlanner::plan(Analysis::Recipe::Eye::LEFT,
                                                               SEPARATION,
                                                               input.first,
                                                               input.second);

        EXPECT_EQ(shift.x_offset,
                  0.0f);
        EXPECT_EQ(shift.x_offset_per_w,
                  0.0f);
    }
}

TEST(EyeShiftPlanner, TheNearLimitLeavesWhatIsWellWithinItAndKeepsTheOrderOfTheRest)
{
    constexpr float LIMIT       = 0.02f;
    constexpr float MAX_ERROR   = 1.0e-7f;
    constexpr float N_STEPS     = 200.0f;
    constexpr float TESTED_SPAN = 0.4f;

    const auto constant = Stereo::Core::EyeShiftPlanner::plan_near_limit(LIMIT);

    /* What the edited shaders compute. */
    const auto limit_func = [&](const float& in_parallax)
    {
        const float bounded = (std::max)(in_parallax,
                                         constant.at(2) );

        return (std::min)(in_parallax,
                          constant.at(0) - constant.at(1) / bounded);
    };

    float last_parallax = -1.0f;

    for (float n_step = -N_STEPS;
               n_step <= N_STEPS;
             ++n_step)
    {
        const float parallax = TESTED_SPAN * n_step / N_STEPS;
        const float limited  = limit_func(parallax);

        EXPECT_GT(limited, last_parallax);
        EXPECT_LT(limited, LIMIT);

        if (parallax <= LIMIT / 2.0f)
        {
            EXPECT_NEAR(limited, parallax, MAX_ERROR);
        }

        last_parallax = limited;
    }
}
