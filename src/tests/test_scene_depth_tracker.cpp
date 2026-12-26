/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for SceneDepthTracker: what the eyes follow at the end of a frame.
 */
#include <gtest/gtest.h>
#include "stereo/core/scene_depth_tracker.h"
#include <limits>
#include <vector>

namespace
{
    Analysis::Recipe::Recipe make_measured_recipe(const bool& in_detects_cuts_by_depth)
    {
        Analysis::Recipe::Recipe result;

        result.comfort.detects_cuts_by_depth = in_detects_cuts_by_depth;
        result.comfort.max_near_parallax     = 0.03f;
        result.comfort.measures_depth        = true;

        return result;
    }

    Stereo::Core::DepthRange make_range(const float& in_near_depth,
                                        const float& in_median_depth,
                                        const float& in_far_depth)
    {
        Stereo::Core::DepthRange result;

        result.far_depth    = in_far_depth;
        result.has_depth    = true;
        result.median_depth = in_median_depth;
        result.near_depth   = in_near_depth;

        return result;
    }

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
        return make_range(100.0f,
                          400.0f,
                          1000.0f);
    }

    /* The limit of the eyes after a frame with each of the depths. */
    float get_limit_after(const bool&                                  in_detects_cuts_by_depth,
                          const std::vector<Stereo::Core::DepthRange>& in_range_vec)
    {
        const Analysis::Recipe::RecipeApplier applier(make_measured_recipe(in_detects_cuts_by_depth) );
        Stereo::Core::SceneDepthTracker       tracker(applier);

        for (const auto& range : in_range_vec)
        {
            tracker.on_frame_depth(1,
                                   range,
                                   1.0f);
        }

        return tracker.get_model().get_scene_max_separation();
    }
}

TEST(SceneDepthTracker, ACutThatTheDepthShowsIsTakenAtOnce)
{
    const Analysis::Recipe::RecipeApplier applier(make_measured_recipe(true /* in_detects_cuts_by_depth */) );
    const auto                            new_range = make_range(10.0f,
                                                                 40.0f,
                                                                 90.0f);
    Stereo::Core::SceneDepthTracker       tracker(applier);

    tracker.on_frame_depth(1,
                           make_range(),
                           1.0f);
    tracker.on_frame_depth(1,
                           new_range,
                           1.0f);

    const float expected_limit = get_limit_after(true /* in_detects_cuts_by_depth */,
                                                 {new_range});

    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_convergence_distance(),
                    40.0f);
    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_max_separation(),
                    expected_limit);
}

TEST(SceneDepthTracker, AMiddleDistanceThatJumpsAloneIsNoCut)
{
    const Analysis::Recipe::RecipeApplier applier(make_measured_recipe(true /* in_detects_cuts_by_depth */) );
    Stereo::Core::SceneDepthTracker       tracker(applier);

    tracker.on_frame_depth(1,
                           make_range(16.0f,
                                      87.0f,
                                      516.0f),
                           1.0f);
    tracker.on_frame_depth(1,
                           make_range(16.5f,
                                      415.0f,
                                      515.0f),
                           1.0f);

    EXPECT_LT(tracker.get_model().get_scene_convergence_distance(),
              100.0f);
}

TEST(SceneDepthTracker, ASceneWithNothingNearMeasuredConvergesWhereTheRecipeSays)
{
    const auto                      backdrop_range = make_range(240.0f,
                                                                266.0f,
                                                                700.0f);
    Analysis::Recipe::Recipe        recipe         = make_measured_recipe(true /* in_detects_cuts_by_depth */);
    const auto                      scene_range    = make_range(2.0f,
                                                                2.5f,
                                                                20.0f);

    recipe.comfort.max_far_parallax = 0.02f;

    recipe.comfort.scene_override_vec.resize(1);

    recipe.comfort.scene_override_vec.at(0).convergence_distance = 1.5f;
    recipe.comfort.scene_override_vec.at(0).nothing_nearer_than  = 100.0f;

    const Analysis::Recipe::RecipeApplier applier(recipe);
    Stereo::Core::SceneDepthTracker       tracker(applier);

    /* Neither scene has a shape key that is known. */
    tracker.on_frame_depth(0,
                           scene_range,
                           1.0f);

    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_convergence_distance(),
                    2.5f);

    /* The measured depth shows the cut, so the distance is taken at once, though it is close to the one before. */
    tracker.on_frame_depth(0,
                           backdrop_range,
                           1.0f);

    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_convergence_distance(),
                    1.5f);
    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_max_separation(),
                    0.04f / (1.0f / 1.5f - 1.0f / 700.0f) );

    tracker.on_frame_depth(0,
                           scene_range,
                           1.0f);

    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_convergence_distance(),
                    2.5f);
}

TEST(SceneDepthTracker, ASceneThatWritesNoDepthHasTheComfortThatTheRecipeSaysForIt)
{
    Analysis::Recipe::Recipe recipe          = make_measured_recipe(true /* in_detects_cuts_by_depth */);
    const auto               scene_range     = make_range(2.0f,
                                                          2.5f,
                                                          20.0f);
    auto                     unwritten_range = make_range(2.0f,
                                                          2.5f,
                                                          std::numeric_limits<float>::infinity() );

    unwritten_range.is_depth_unwritten = true;

    recipe.comfort.max_far_parallax = 0.02f;

    recipe.comfort.scene_override_vec.resize(1);

    recipe.comfort.scene_override_vec.at(0).balances_convergence = true;
    recipe.comfort.scene_override_vec.at(0).is_depth_unwritten   = true;
    recipe.comfort.scene_override_vec.at(0).max_near_parallax    = 0.015f;

    const Analysis::Recipe::RecipeApplier applier(recipe);
    Stereo::Core::SceneDepthTracker       tracker(applier);

    /* The two limits split what is between the nearest depth and infinity. */
    tracker.on_frame_depth(0,
                           unwritten_range,
                           1.0f);

    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_convergence_distance(),
                    3.5f);
    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_max_separation(),
                    0.14f);

    /* Scenes with a depth, and those of which nothing else is known, are as if the recipe did not say it. */
    Analysis::Recipe::Recipe              usual_recipe = recipe;

    usual_recipe.comfort.scene_override_vec.clear();

    const Analysis::Recipe::RecipeApplier usual_applier(usual_recipe);
    Stereo::Core::SceneDepthTracker       usual_tracker  (usual_applier);
    Stereo::Core::SceneDepthTracker       written_tracker(applier);

    for (auto* const tracker_ptr : {&usual_tracker, &written_tracker})
    {
        tracker_ptr->on_frame_depth(0,
                                    scene_range,
                                    1.0f);
    }

    EXPECT_EQ(applier.find_scene_comfort_ptr(0),                            nullptr);
    EXPECT_EQ(written_tracker.get_model().get_scene_convergence_distance(), usual_tracker.get_model().get_scene_convergence_distance() );
    EXPECT_EQ(written_tracker.get_model().get_scene_max_separation      (), usual_tracker.get_model().get_scene_max_separation      () );
}

TEST(SceneDepthTracker, WhatIsSaidOfAShapeWinsOverWhatIsSaidOfAMeasuredScene)
{
    Analysis::Recipe::Recipe recipe = make_two_scene_recipe();

    recipe.comfort.scene_override_vec.resize(3);

    recipe.comfort.scene_override_vec.at(2).convergence_distance = 1.5f;
    recipe.comfort.scene_override_vec.at(2).nothing_nearer_than  = 50.0f;

    const Analysis::Recipe::RecipeApplier applier(recipe);
    Stereo::Core::SceneDepthTracker       tracker(applier);

    tracker.on_frame_depth(1,
                           make_range(),
                           1.0f);

    EXPECT_FLOAT_EQ(tracker.get_model().get_scene_convergence_distance(),
                    250.0f);
}

TEST(SceneDepthTracker, ALimitThatFallsInASceneIsFollowedFasterThanOneThatRisesIfCutsAreDetectedByDepth)
{
    const auto  close_range = make_range(20.0f,
                                         400.0f,
                                         1000.0f);
    const auto  wide_range  = make_range();
    const float close_limit = get_limit_after(true /* in_detects_cuts_by_depth */,
                                              {close_range});
    const float wide_limit  = get_limit_after(true /* in_detects_cuts_by_depth */,
                                              {wide_range});

    const float eased_fall_limit = get_limit_after(false /* in_detects_cuts_by_depth */,
                                                   {wide_range, close_range});
    const float fall_limit       = get_limit_after(true /* in_detects_cuts_by_depth */,
                                                   {wide_range, close_range});

    const float eased_rise_limit = get_limit_after(false /* in_detects_cuts_by_depth */,
                                                   {close_range, wide_range});
    const float rise_limit       = get_limit_after(true /* in_detects_cuts_by_depth */,
                                                   {close_range, wide_range});

    ASSERT_LT(close_limit,
              wide_limit);

    EXPECT_LT      (fall_limit,
                    eased_fall_limit);
    EXPECT_GT      (fall_limit,
                    close_limit);
    EXPECT_FLOAT_EQ(rise_limit,
                    eased_rise_limit);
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
