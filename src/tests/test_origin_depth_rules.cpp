/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for OriginDepthRules: what the depth of a draw's origin says about the draw.
 */
#include <gtest/gtest.h>
#include "stereo/core/origin_depth_rules.h"

TEST(OriginDepthRules, AnOverlayAtTheCameraIsAttachedToItAndSoIsWhatIsNearEnough)
{
    EXPECT_TRUE (Stereo::Core::OriginDepthRules::is_attached_to_camera(0.0f,
                                                                       0.05f,
                                                                       900.0f,
                                                                       false /* in_is_eye_space */) );
    EXPECT_TRUE (Stereo::Core::OriginDepthRules::is_attached_to_camera(-44.0f,
                                                                       0.05f,
                                                                       900.0f,
                                                                       false /* in_is_eye_space */) );
    EXPECT_FALSE(Stereo::Core::OriginDepthRules::is_attached_to_camera(-46.0f,
                                                                       0.05f,
                                                                       900.0f,
                                                                       false /* in_is_eye_space */) );
}

TEST(OriginDepthRules, NothingIsAttachedWithoutTheSettingOrADistanceOrWithVerticesInTheSpaceOfTheCamera)
{
    EXPECT_FALSE(Stereo::Core::OriginDepthRules::is_attached_to_camera(0.0f,
                                                                       0.0f,
                                                                       900.0f,
                                                                       false /* in_is_eye_space */) );
    EXPECT_FALSE(Stereo::Core::OriginDepthRules::is_attached_to_camera(0.0f,
                                                                       0.05f,
                                                                       0.0f,
                                                                       false /* in_is_eye_space */) );
    EXPECT_FALSE(Stereo::Core::OriginDepthRules::is_attached_to_camera(0.0f,
                                                                       0.05f,
                                                                       900.0f,
                                                                       true /* in_is_eye_space */) );
}

TEST(OriginDepthRules, ThePicturesOfAPointAreNotApartAtTheDistanceOfConvergenceAndNotMovedBehindTheCamera)
{
    EXPECT_NEAR    (Stereo::Core::OriginDepthRules::get_eye_parallax(-10.0f, 1.0f, true /* in_is_perspective */, 1.0f, 10.0f),
                    0.0f,
                    1.0e-6f);
    EXPECT_NEAR    (Stereo::Core::OriginDepthRules::get_eye_parallax(-5.0f,  1.0f, true /* in_is_perspective */, 1.0f, 10.0f),
                    0.5f * 0.5f / 5.0f,
                    1.0e-6f);
    EXPECT_FLOAT_EQ(Stereo::Core::OriginDepthRules::get_eye_parallax(1.0f,   1.0f, true /* in_is_perspective */, 1.0f, 10.0f),
                    0.0f);
}

TEST(OriginDepthRules, APartIsMovedByItsPushAndItsDepthWithinTheLimitsOfTheScene)
{
    Analysis::Recipe::Recipe recipe;

    recipe.comfort.max_far_parallax  = 0.01f;
    recipe.comfort.max_near_parallax = 0.02f;

    const Analysis::Recipe::RecipeApplier applier(recipe);

    /* A push of 2 pixels and a parallax of 0.01 of a picture of 1000 pixels: 2 + 5 for the left eye, and the same the other way for the right one. */
    EXPECT_NEAR(Stereo::Core::OriginDepthRules::plan_part_shift(applier, 0, Analysis::Recipe::Eye::LEFT,  1000.0f,  2.0f, 0.01f),
                7.0f,
                1.0e-4f);
    EXPECT_NEAR(Stereo::Core::OriginDepthRules::plan_part_shift(applier, 0, Analysis::Recipe::Eye::RIGHT, 1000.0f, -2.0f, 0.01f),
                -7.0f,
                1.0e-4f);

    /* Beyond the near limit it stops there: 0.02 of the picture apart is a shift of 10 pixels. */
    EXPECT_NEAR(Stereo::Core::OriginDepthRules::plan_part_shift(applier, 0, Analysis::Recipe::Eye::LEFT,  1000.0f,  2.0f, 0.5f),
                10.0f,
                1.0e-4f);
    EXPECT_NEAR(Stereo::Core::OriginDepthRules::plan_part_shift(applier, 0, Analysis::Recipe::Eye::LEFT,  1000.0f,  0.0f, -0.5f),
                -5.0f,
                1.0e-4f);
}
