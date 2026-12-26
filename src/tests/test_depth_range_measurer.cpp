/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for DepthRangeMeasurer: how deep a frame is, as the depth buffer that an application of OpenGL rendered says.
 */
#include <gtest/gtest.h>
#include "stereo/core/depth_range_measurer.h"
#include <vector>

namespace
{
    /* The elements 10 and 14 of the projection of OpenGL that has the planes at 1 and 100. */
    constexpr float NEAR_PLANE = 1.0f;
    constexpr float FAR_PLANE  = 100.0f;
    constexpr float Z_SCALE    = -(FAR_PLANE + NEAR_PLANE) / (FAR_PLANE - NEAR_PLANE);
    constexpr float Z_SHIFT    = -2.0f * FAR_PLANE * NEAR_PLANE / (FAR_PLANE - NEAR_PLANE);

    /* The depth that the buffer holds for a surface that is this far from the camera. */
    float get_depth(const float& in_distance)
    {
        const float device_z = Z_SHIFT / in_distance - Z_SCALE;

        return (device_z + 1.0f) * 0.5f;
    }

    Stereo::Core::PixelRect make_picture(const uint32_t& in_width,
                                         const uint32_t& in_height)
    {
        Stereo::Core::PixelRect result;

        result.height = in_height;
        result.width  = in_width;
        result.x      = 7;
        result.y      = 9;

        return result;
    }
}

TEST(DepthRangeMeasurer, ADepthIsTurnedBackIntoTheDistanceItWasMadeFrom)
{
    for (const float distance : {1.0f, 2.5f, 10.0f, 50.0f, 100.0f})
    {
        EXPECT_NEAR(Stereo::Core::DepthRangeMeasurer::get_distance(get_depth(distance),
                                                                   Z_SCALE,
                                                                   Z_SHIFT),
                    distance,
                    distance * 0.001f);
    }
}

TEST(DepthRangeMeasurer, TheNearestAndTheFarthestSurfacesAreTheEdgesOfWhatWasDrawn)
{
    std::vector<float> depth_vec;

    for (size_t n_pixel = 0;
                n_pixel < 1000;
              ++n_pixel)
    {
        depth_vec.push_back(get_depth( (n_pixel < 400) ? 10.0f
                                     : (n_pixel < 900) ? 20.0f
                                                       : 50.0f) );
    }

    const auto range = Stereo::Core::DepthRangeMeasurer::measure(depth_vec.data(),
                                                                 depth_vec.size(),
                                                                 1,
                                                                 Z_SCALE,
                                                                 Z_SHIFT,
                                                                 0.01f,
                                                                 false); /* in_is_small_share_enough */

    ASSERT_TRUE(range.has_depth);
    EXPECT_NEAR(range.near_depth,
                10.0f,
                0.1f);
    EXPECT_NEAR(range.far_depth,
                50.0f,
                0.5f);
    EXPECT_NEAR(range.median_depth,
                20.0f,
                0.2f);
}

TEST(DepthRangeMeasurer, WhatWasNotDrawnToIsTheSkyAndAsFarAsTheFarPlane)
{
    std::vector<float> depth_vec;

    for (size_t n_pixel = 0;
                n_pixel < 1000;
              ++n_pixel)
    {
        depth_vec.push_back( (n_pixel < 800) ? get_depth(10.0f)
                                             : 1.0f);
    }

    const auto range = Stereo::Core::DepthRangeMeasurer::measure(depth_vec.data(),
                                                                 depth_vec.size(),
                                                                 1,
                                                                 Z_SCALE,
                                                                 Z_SHIFT,
                                                                 0.01f,
                                                                 false); /* in_is_small_share_enough */

    ASSERT_TRUE(range.has_depth);
    EXPECT_NEAR(range.far_depth,
                FAR_PLANE,
                0.5f);
    EXPECT_NEAR(range.near_depth,
                10.0f,
                0.1f);

    /* Less of it than the fraction is not the sky: the farthest surface is the farthest that was drawn. */
    depth_vec.assign(1000,
                     get_depth(10.0f) );
    depth_vec.at(0) = get_depth(30.0f);

    const auto no_sky_range = Stereo::Core::DepthRangeMeasurer::measure(depth_vec.data(),
                                                                        depth_vec.size(),
                                                                        1,
                                                                        Z_SCALE,
                                                                        Z_SHIFT,
                                                                        0.0001f,
                                                                        false); /* in_is_small_share_enough */

    EXPECT_NEAR(no_sky_range.far_depth,
                30.0f,
                0.3f);
}

TEST(DepthRangeMeasurer, ABufferWithNothingDrawnInItSaysNothing)
{
    const std::vector<float> empty_vec(1000,
                                       1.0f);
    const std::vector<float> hardly_any_vec = [&]()
    {
        std::vector<float> result(10000,
                                  1.0f);

        for (size_t n_pixel = 0;
                    n_pixel < 20;
                  ++n_pixel)
        {
            result.at(n_pixel) = get_depth(10.0f);
        }

        return result;
    }();

    EXPECT_FALSE(Stereo::Core::DepthRangeMeasurer::measure(empty_vec.data(),
                                                           empty_vec.size(),
                                                           1,
                                                           Z_SCALE,
                                                           Z_SHIFT,
                                                           0.01f,
                                                           false).has_depth); /* in_is_small_share_enough */
    EXPECT_FALSE(Stereo::Core::DepthRangeMeasurer::measure(hardly_any_vec.data(),
                                                           hardly_any_vec.size(),
                                                           1,
                                                           Z_SCALE,
                                                           Z_SHIFT,
                                                           0.01f,
                                                           false).has_depth); /* in_is_small_share_enough */
}

TEST(DepthRangeMeasurer, AWidePictureIsCopiedAt320PixelsKeepingItsShape)
{
    const auto sample_rect = Stereo::Core::DepthRangeMeasurer::get_sample_rect(make_picture(1280,
                                                                                          720) );

    EXPECT_EQ(sample_rect.width,
              320u);
    EXPECT_EQ(sample_rect.height,
              180u);
    EXPECT_EQ(sample_rect.x,
              0u);
    EXPECT_EQ(sample_rect.y,
              0u);
}

TEST(DepthRangeMeasurer, ANarrowPictureIsNotEnlargedAndAFlatOneKeepsARow)
{
    const auto small_rect = Stereo::Core::DepthRangeMeasurer::get_sample_rect(make_picture(200,
                                                                                         100) );
    const auto flat_rect  = Stereo::Core::DepthRangeMeasurer::get_sample_rect(make_picture(4000,
                                                                                         2) );

    EXPECT_EQ(small_rect.width,
              200u);
    EXPECT_EQ(small_rect.height,
              100u);
    EXPECT_EQ(flat_rect.height,
              1u);
}

TEST(DepthRangeMeasurer, AnEmptyPictureHasNoCopy)
{
    const auto sample_rect = Stereo::Core::DepthRangeMeasurer::get_sample_rect(make_picture(0,
                                                                                          100) );

    EXPECT_EQ(sample_rect.width,
              0u);
    EXPECT_EQ(sample_rect.height,
              0u);
}

TEST(DepthRangeMeasurer, ADirect3DDepthIsReadWithTheProjectionThatIsMadeForIt)
{
    constexpr float  DISTANCE     = 12.5f;
    constexpr size_t PROJECTION_X = 0;
    constexpr size_t PROJECTION_W = 11;
    constexpr size_t Z_SCALE_AT   = 10;
    constexpr size_t Z_SHIFT_AT   = 14;
    constexpr float  X_SCALE      = 1.3f;

    /* Elements 10 and 14 of the projection of Direct3D that has the planes at 1 and 100. */
    constexpr float D3D_Z_SCALE = FAR_PLANE / (FAR_PLANE - NEAR_PLANE);
    constexpr float D3D_Z_SHIFT = -NEAR_PLANE * D3D_Z_SCALE;

    const float depth             = D3D_Z_SCALE + D3D_Z_SHIFT / DISTANCE;
    const auto  projection_f32mat = Stereo::Core::DepthRangeMeasurer::make_opengl_projection(X_SCALE,
                                                                                             D3D_Z_SCALE,
                                                                                             D3D_Z_SHIFT);

    EXPECT_FLOAT_EQ(projection_f32mat.at(PROJECTION_X),
                    X_SCALE);
    EXPECT_FLOAT_EQ(projection_f32mat.at(PROJECTION_W),
                    -1.0f);
    EXPECT_NEAR(projection_f32mat.at(Z_SCALE_AT),
                Z_SCALE,
                0.0001f);
    EXPECT_NEAR(projection_f32mat.at(Z_SHIFT_AT),
                Z_SHIFT,
                0.0001f);
    EXPECT_NEAR(Stereo::Core::DepthRangeMeasurer::get_distance(depth,
                                                               projection_f32mat.at(Z_SCALE_AT),
                                                               projection_f32mat.at(Z_SHIFT_AT) ),
                DISTANCE,
                DISTANCE * 0.001f);
}
