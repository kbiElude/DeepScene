/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for the size of the small depth copy that GLDepthSampler makes.
 */
#include <gtest/gtest.h>
#include "stereo/OpenGL/gl_depth_sampler.h"

namespace
{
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

TEST(GLDepthSampler, AWidePictureIsCopiedAt320PixelsKeepingItsShape)
{
    const auto sample_rect = Stereo::OpenGL::GLDepthSampler::get_sample_rect(make_picture(1280,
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

TEST(GLDepthSampler, ANarrowPictureIsNotEnlargedAndAFlatOneKeepsARow)
{
    const auto small_rect = Stereo::OpenGL::GLDepthSampler::get_sample_rect(make_picture(200,
                                                                                         100) );
    const auto flat_rect  = Stereo::OpenGL::GLDepthSampler::get_sample_rect(make_picture(4000,
                                                                                         2) );

    EXPECT_EQ(small_rect.width,
              200u);
    EXPECT_EQ(small_rect.height,
              100u);
    EXPECT_EQ(flat_rect.height,
              1u);
}

TEST(GLDepthSampler, AnEmptyPictureHasNoCopy)
{
    const auto sample_rect = Stereo::OpenGL::GLDepthSampler::get_sample_rect(make_picture(0,
                                                                                          100) );

    EXPECT_EQ(sample_rect.width,
              0u);
    EXPECT_EQ(sample_rect.height,
              0u);
}
