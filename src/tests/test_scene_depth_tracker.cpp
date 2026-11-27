/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for SceneDepthTracker: what the eyes follow at the end of a frame.
 */
#include <gtest/gtest.h>
#include "stereo/core/scene_depth_tracker.h"

namespace
{
    /* Two kinds of frames, with the shape keys 1 and 2. The comfort settings hold the first at 250 and the second at 500 whatever depth is
     * measured, and the recipe's values without a measurement are 10 and 18.
     */
    Analysis::Recipe::Recipe make_two_scene_recipe()
    {
        Analysis::Recipe::Recipe result;

        result.comfort.scene_override_vec.resize(2);

        result.comfort.scene_override_vec.at(0).convergence_distance = 250.0f;
        result.comfort.scene_override_vec.at(0).shape_key            = 1;
        result.comfort.scene_override_vec.at(1).convergence_distance = 500.0f;
        result.comfort.scene_override_vec.at(1).shape_key            = 2;

        result.comfort.max_near_parallax = 0.015f;

        result.scene_convergence_vec.push_back({10.0f, 1});
        result.scene_convergence_vec.push_back({18.0f, 2});

        return result;
    }

    Stereo::Core::DepthRange make_range()
    {
        Stereo::Core::DepthRange result;

        result.far_depth    = 1000.0f;
        result.has_depth    = true;
        result.median_depth = 400.0f;
        result.near_depth   = 100.0f;

        return result;
    }
}

TEST(SceneDepthTracker, WithoutADepthTheEndOfAFrameFollowsWhatTheRecipeHasForIt)
{
    const Analysis::Recipe::RecipeApplier applier(make_two_scene_recipe() );
    Stereo::Core::SceneDepthTracker       tracker(applier);

    EXPECT_FALSE(tracker.on_frame_ended(1,
                                        false /* in_has_depth */,
                                        make_range(),
                                        1.0f,
                                        0) );

    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_convergence_distance(),
                    10.0f);
    EXPECT_EQ      (tracker.get_scene_shape_key(),
                    1u);
}

TEST(SceneDepthTracker, ADepthWithNothingInItIsAsNone)
{
    const Analysis::Recipe::RecipeApplier applier(make_two_scene_recipe() );
    Stereo::Core::SceneDepthTracker       tracker(applier);

    EXPECT_FALSE(tracker.on_frame_ended(2,
                                        true /* in_has_depth */,
                                        Stereo::Core::DepthRange(),
                                        1.0f,
                                        0) );

    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_convergence_distance(),
                    18.0f);
}

TEST(SceneDepthTracker, ADepthWithoutALagBelongsToTheFrameThatEnded)
{
    const Analysis::Recipe::RecipeApplier applier(make_two_scene_recipe() );
    Stereo::Core::SceneDepthTracker       tracker(applier);

    ASSERT_TRUE(tracker.on_frame_ended(2,
                                       true /* in_has_depth */,
                                       make_range(),
                                       1.0f,
                                       0) );

    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_convergence_distance(),
                    500.0f);
    EXPECT_EQ      (tracker.get_scene_shape_key(),
                    2u);
}

TEST(SceneDepthTracker, ADepthWithALagBelongsToTheFrameBeforeAndTheDrawsStayInTheSceneOfTheLastOne)
{
    const Analysis::Recipe::RecipeApplier applier(make_two_scene_recipe() );
    Stereo::Core::SceneDepthTracker       tracker(applier);

    tracker.on_frame_ended(1,
                           false /* in_has_depth */,
                           Stereo::Core::DepthRange(),
                           1.0f,
                           1);

    ASSERT_TRUE(tracker.on_frame_ended(2,
                                       true /* in_has_depth */,
                                       make_range(),
                                       1.0f,
                                       1) );

    /* The first distance was taken at once; the eyes are now on the way to that of the first scene, not of the second. */
    EXPECT_GT(tracker.get_model().get_scene_convergence_distance(),
              10.0f);
    EXPECT_LT(tracker.get_model().get_scene_convergence_distance(),
              250.0f + 1.0f);
    EXPECT_EQ(tracker.get_scene_shape_key(),
              2u);
}

TEST(SceneDepthTracker, FramesOfAShapeThatTheRecipeDoesNotKnowAreCounted)
{
    const Analysis::Recipe::RecipeApplier applier(make_two_scene_recipe() );
    Stereo::Core::SceneDepthTracker       tracker(applier);

    tracker.on_frame_completed(1);
    tracker.on_frame_completed(99);

    EXPECT_EQ      (tracker.get_n_unknown_frames(),
                    1u);
    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_convergence_distance(),
                    10.0f);
    EXPECT_EQ      (tracker.get_scene_shape_key(),
                    99u);
}
