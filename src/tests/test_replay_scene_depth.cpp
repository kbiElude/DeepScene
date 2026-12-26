/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for ReplaySceneDepth: where the eyes of a replay are at each frame, for a depth strength.
 */
#include <gtest/gtest.h>
#include "tools/stereo_replay/engine_dll/replay_scene_depth.h"
#include <vector>

namespace
{
    /* Ticks a second of the time stamps, and the ticks of a frame of a 72nd of a second or so. */
    constexpr uint64_t QPC_FREQUENCY = 72000;
    constexpr uint64_t FRAME_TICKS   = 1000;

    /* The recipe has the distance 30 for the shape 1 and 60 for the shape 2. With measured depth, the comfort settings hold the shape 1 at
     * 250 whatever is measured.
     */
    Analysis::Recipe::Recipe make_recipe(const bool& in_measures_depth)
    {
        Analysis::Recipe::Recipe result;

        result.comfort.measures_depth = in_measures_depth;

        result.comfort.scene_override_vec.resize(1);

        result.comfort.scene_override_vec.at(0).convergence_distance = 250.0f;
        result.comfort.scene_override_vec.at(0).shape_key            = 1;

        result.comfort.max_near_parallax = 0.015f;

        result.scene_convergence_vec.push_back({30.0f, 1});
        result.scene_convergence_vec.push_back({60.0f, 2});

        return result;
    }
}

TEST(ReplaySceneDepth, TheEyesFollowTheScenesOfTheFramesThatEndedBefore)
{
    const Analysis::Recipe::RecipeApplier       applier(make_recipe(false /* in_measures_depth */) );
    Stereo::Replay::EngineDLL::ReplaySceneDepth depth  (applier);

    depth.set_depth_strength(1.0f);
    depth.on_draw           (0);

    /* Nothing before the first frame: the eyes converge nowhere. */
    EXPECT_FLOAT_EQ(depth.get_draw_depth().convergence_distance,
                    0.0f);

    depth.on_frame_ended(1,
                         FRAME_TICKS,
                         QPC_FREQUENCY);

    const auto draw_depth = depth.get_draw_depth();

    EXPECT_FLOAT_EQ(draw_depth.convergence_distance,
                    30.0f);
    EXPECT_FLOAT_EQ(draw_depth.eye_separation,
                    1.0f);
    EXPECT_FLOAT_EQ(draw_depth.anchor_distance,
                    draw_depth.convergence_distance);
    EXPECT_FLOAT_EQ(draw_depth.anchor_separation,
                    draw_depth.eye_separation);
    EXPECT_FLOAT_EQ(draw_depth.separation_limit,
                    0.0f);
}

TEST(ReplaySceneDepth, AMeasuredDepthArrivesWhenTheNextFrameEnds)
{
    const Analysis::Recipe::RecipeApplier       applier(make_recipe(true /* in_measures_depth */) );
    Stereo::Replay::EngineDLL::ReplaySceneDepth depth  (applier);
    std::vector<float>                          depth_vec;

    for (uint32_t n_depth = 0;
                  n_depth < 1000;
                ++n_depth)
    {
        depth_vec.push_back(0.2f + 0.6f * static_cast<float>(n_depth) / 1000.0f);
    }

    const std::array<float, 16> projection_f32mat = {2.0f, 0.0f,  0.0f,              0.0f,
                                                     0.0f, 2.0f,  0.0f,              0.0f,
                                                     0.0f, 0.0f, -1001.0f / 999.0f, -1.0f,
                                                     0.0f, 0.0f, -2000.0f / 999.0f,  0.0f};

    depth.set_depth_strength(1.0f);
    depth.on_affected_draw  (projection_f32mat);

    ASSERT_TRUE(depth.end_pass() );

    depth.add_pass_depths(depth_vec.data(),
                          depth_vec.size(),
                          false); /* in_is_depth_unwritten */
    depth.on_frame_ended (1,
                          FRAME_TICKS,
                          QPC_FREQUENCY);
    depth.on_draw        (0);

    /* The frame that was measured has just ended: the recipe's value for it holds. */
    EXPECT_FLOAT_EQ(depth.get_draw_depth().convergence_distance,
                    30.0f);

    depth.on_frame_ended(1,
                         2 * FRAME_TICKS,
                         QPC_FREQUENCY);
    depth.on_draw       (0);

    /* Now the depth of the frame before is in, and the eyes are on their way to what the comfort settings say of it. */
    EXPECT_GT(depth.get_draw_depth().convergence_distance,
              30.0f);
}

TEST(ReplaySceneDepth, AResetForgetsTheFramesAndKeepsTheStrength)
{
    const Analysis::Recipe::RecipeApplier       applier(make_recipe(false /* in_measures_depth */) );
    Stereo::Replay::EngineDLL::ReplaySceneDepth depth  (applier);

    depth.set_depth_strength(2.0f);
    depth.on_frame_ended    (1,
                             FRAME_TICKS,
                             QPC_FREQUENCY);
    depth.reset             ();

    EXPECT_FLOAT_EQ(depth.get_draw_depth().convergence_distance,
                    0.0f);

    depth.on_frame_ended(2,
                         FRAME_TICKS,
                         QPC_FREQUENCY);
    depth.on_draw       (0);

    EXPECT_FLOAT_EQ(depth.get_draw_depth().eye_separation,
                    4.0f);
}
