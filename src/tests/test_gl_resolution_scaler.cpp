/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for GLResolutionScaler: how the rectangle of a copy from the framebuffer to a texture is scaled when the application is rendered larger than it asks for.
 */
#include "analysis/recipe/types.h"
#include <array>
#include <gtest/gtest.h>
#include "OpenGL/gl_driver_functions.h"
#include "OpenGL/gl_resolution_scaler.h"
#include "stereo/core/recipe_stereo_planner.h"
#include <string>

/* The copies that these tests make do not call the driver, so the functions are left empty. */
const Stereo::ConverterDLL::GLDriverFunctions& Stereo::ConverterDLL::GLDriverFunctions::get()
{
    static const GLDriverFunctions empty_functions;

    return empty_functions;
}

namespace
{
    constexpr int32_t  RGB8_FORMAT    = 0x8051;
    constexpr uint32_t TEXTURE_NUMBER = 7;
    constexpr int32_t  TEXTURE_TARGET = 0x0DE1;
    constexpr uint32_t WINDOW_HEIGHT  = 600;
    constexpr uint32_t WINDOW_WIDTH   = 800;

    /* A scaler for a window of 800 x 600 that is rendered into an eye of 1920 x 1440, which is 2.4 times larger. */
    struct ScalerFixture
    {
        explicit ScalerFixture(const uint32_t& in_max_extent = 0)
            :core    (make_recipe(),
                      [this](const std::string& in_message)
                      {
                          has_failed = true;
                          message    = in_message;
                      }),
             scaler  (1920,
                      1440,
                      &core,
                      [](const std::string&)
                      {
                      })
        {
            Stereo::Core::PixelRect picture;
            uint32_t                frame_height = 0;
            uint32_t                frame_width  = 0;

            scaler.plan(WINDOW_WIDTH,
                        WINDOW_HEIGHT,
                        in_max_extent,
                       &frame_width,
                       &frame_height,
                       &picture);
        }

        static Analysis::Recipe::Recipe make_recipe()
        {
            Analysis::Recipe::Recipe recipe;

            recipe.is_baked = true;

            return recipe;
        }

        Stereo::Core::RecipeStereoPlanner         core;
        bool                                      has_failed = false;
        std::string                               message;
        Stereo::ConverterDLL::GLResolutionScaler  scaler;
    };
}

TEST(GLResolutionScaler, ACopyIntoAnExistingTextureStaysInsideTheFramebuffer)
{
    ScalerFixture fixture;

    /* The texture is made by a copy first, so that it is one the scaler knows to be larger. */
    std::array<int32_t, 8> image_value_array = {TEXTURE_TARGET, 0, RGB8_FORMAT, 0, 0, 1024, 1024, 0};
    std::array<int32_t, 8> sub_image_value_array = {TEXTURE_TARGET, 0, 0, 0, 0, 0, 1024, 1024};

    fixture.scaler.scale_copy(false, /* in_is_sub_image */
                              TEXTURE_NUMBER,
                             &image_value_array);
    fixture.scaler.scale_copy(true,  /* in_is_sub_image */
                              TEXTURE_NUMBER,
                             &sub_image_value_array);

    EXPECT_FALSE(fixture.has_failed) << fixture.message;
    EXPECT_EQ   (sub_image_value_array.at(6),
                 1920);
    EXPECT_EQ   (sub_image_value_array.at(7),
                 1440);
}

TEST(GLResolutionScaler, ACopyThatMakesATextureKeepsItsScaledSizeBeyondTheFramebuffer)
{
    ScalerFixture fixture;

    /* The application copies 1024 x 1024 of a window of 800 x 600, and draws with texture coordinates that are parts of 1024. */
    std::array<int32_t, 8> value_array = {TEXTURE_TARGET, 0, RGB8_FORMAT, 0, 0, 1024, 1024, 0};

    const int32_t scaled_extent = static_cast<int32_t>(fixture.scaler.get_policy().scale_extent(1024) );

    fixture.scaler.scale_copy(false, /* in_is_sub_image */
                              TEXTURE_NUMBER,
                             &value_array);

    EXPECT_FALSE(fixture.has_failed) << fixture.message;
    EXPECT_EQ   (value_array.at(5),
                 scaled_extent);
    EXPECT_EQ   (value_array.at(6),
                 scaled_extent);
    EXPECT_GT   (value_array.at(5),
                 1920);
    EXPECT_GT   (value_array.at(6),
                 1440);
}

TEST(GLResolutionScaler, ACopyThatMakesATextureTheDriverCannotMakeEndsTheApplication)
{
    ScalerFixture fixture(2048); /* in_max_extent */

    std::array<int32_t, 8> value_array = {TEXTURE_TARGET, 0, RGB8_FORMAT, 0, 0, 1024, 1024, 0};

    fixture.scaler.scale_copy(false, /* in_is_sub_image */
                              TEXTURE_NUMBER,
                             &value_array);

    EXPECT_TRUE(fixture.has_failed);
    EXPECT_NE  (fixture.message.find("larger than the driver makes"),
                std::string::npos);
}
