/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for ResolutionModeFinder: what it makes of the lists of a recipe, at the size of the lists and at another one.
 */
#include <gtest/gtest.h>
#include "resolution_mode_finder.h"

namespace
{
    constexpr uint32_t FORMAT = 21;

    class ResolutionModeFinderTest : public ::testing::Test
    {
    protected:
        /* The lists are those for a picture of 1024 x 768. */
        ResolutionModeFinderTest()
            :m_finder(make_resolution() )
        {
            /* Stub */
        }

        bool find_area(const uint32_t& in_x,
                       const uint32_t& in_y,
                       const uint32_t& in_width,
                       const uint32_t& in_height)
        {
            Stereo::Core::PixelRect area;

            area.height = in_height;
            area.width  = in_width;
            area.x      = in_x;
            area.y      = in_y;

            return m_finder.find_area_mode(area,
                                          &m_mode,
                                          &m_error);
        }

        bool find_texture(const uint32_t& in_width,
                          const uint32_t& in_height)
        {
            return m_finder.find_texture_mode(FORMAT,
                                              in_width,
                                              in_height,
                                             &m_mode,
                                             &m_error);
        }

        static Analysis::Recipe::PictureResolution make_resolution()
        {
            Analysis::Recipe::PictureArea       fixed_area;
            Analysis::Recipe::RenderTexture     fixed_texture;
            Analysis::Recipe::PictureArea       following_area;
            Analysis::Recipe::RenderTexture     following_texture;
            Analysis::Recipe::PictureResolution result;

            fixed_area.height = 256;
            fixed_area.width  = 512;

            fixed_texture.format = FORMAT;
            fixed_texture.height = 512;
            fixed_texture.width  = 512;

            following_area.height = 512;
            following_area.mode   = Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;
            following_area.width  = 1024;
            following_area.y      = 128;

            following_texture.format = FORMAT;
            following_texture.height = 512;
            following_texture.mode   = Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;
            following_texture.width  = 1024;

            result.area_vec           = {fixed_area, following_area};
            result.asked_height       = 768;
            result.asked_width        = 1024;
            result.is_enabled         = true;
            result.render_texture_vec = {fixed_texture, following_texture};

            return result;
        }

        std::string                                m_error;
        Stereo::ConverterDLL::ResolutionModeFinder m_finder;
        Analysis::Recipe::ResolutionMode           m_mode = Analysis::Recipe::ResolutionMode::FIXED;
    };
}

TEST_F(ResolutionModeFinderTest, WhatIsListedIsFoundAtTheSizeOfTheLists)
{
    EXPECT_TRUE(find_area(0, 0, 512, 256) ) << m_error;
    EXPECT_EQ  (m_mode, Analysis::Recipe::ResolutionMode::FIXED);
    EXPECT_TRUE(find_area(0, 128, 1024, 512) ) << m_error;
    EXPECT_EQ  (m_mode, Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    EXPECT_TRUE(find_texture(512, 512) ) << m_error;
    EXPECT_EQ  (m_mode, Analysis::Recipe::ResolutionMode::FIXED);
    EXPECT_TRUE(find_texture(1024, 512) ) << m_error;
    EXPECT_EQ  (m_mode, Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
}

TEST_F(ResolutionModeFinderTest, WhatFollowsThePictureHasAnotherSizeInAPictureOfAnotherSize)
{
    m_finder.set_asked_size(1600,
                            1200);

    EXPECT_TRUE (find_area(0, 0, 512, 256) ) << m_error;
    EXPECT_EQ   (m_mode, Analysis::Recipe::ResolutionMode::FIXED);
    EXPECT_TRUE (find_area(0, 200, 1600, 800) ) << m_error;
    EXPECT_EQ   (m_mode, Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    EXPECT_FALSE(find_area(0, 128, 1024, 512) );
    EXPECT_TRUE (find_texture(1600, 800) ) << m_error;
    EXPECT_FALSE(find_texture(1024, 512) );
}

TEST_F(ResolutionModeFinderTest, WhatIsNotListedOrCanBeBothIsRefused)
{
    EXPECT_FALSE(find_area(4, 0, 512, 256) );
    EXPECT_NE   (m_error.find("does not say whether it gets larger"), std::string::npos) << m_error;

    /* The texture that follows the picture is now as large as the fixed one. */
    m_finder.set_asked_size(512,
                            768);

    EXPECT_FALSE(find_texture(512, 512) );
    EXPECT_NE   (m_error.find("has both"), std::string::npos) << m_error;
}
