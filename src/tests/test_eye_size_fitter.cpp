/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for EyeSizeFitter: the size an eye is rendered at, made to fit the shape that the catalog gives.
 */
#include <gtest/gtest.h>
#include "vr_player/app_catalog/eye_size_fitter.h"

namespace
{
    VRPlayer::AppCatalog::EyeAspect make_aspect(const uint32_t& in_width,
                                                const uint32_t& in_height)
    {
        VRPlayer::AppCatalog::EyeAspect result;

        result.height = in_height;
        result.width  = in_width;

        return result;
    }
}

TEST(EyeSizeFitter, AWideSizeGetsNarrowerAndKeepsItsHeight)
{
    uint32_t height = 1080;
    uint32_t width  = 1920;

    VRPlayer::AppCatalog::EyeSizeFitter::fit(make_aspect(4, 3),
                                            &width,
                                            &height);

    EXPECT_EQ(width,
              1440u);
    EXPECT_EQ(height,
              1080u);
}

TEST(EyeSizeFitter, ATallSizeGetsLowerAndKeepsItsWidth)
{
    uint32_t height = 2208;
    uint32_t width  = 2064;

    VRPlayer::AppCatalog::EyeSizeFitter::fit(make_aspect(4, 3),
                                            &width,
                                            &height);

    EXPECT_EQ(width,
              2064u);
    EXPECT_EQ(height,
              1548u);
}

TEST(EyeSizeFitter, ASizeOfTheShapeStaysAsItIs)
{
    uint32_t height = 1080;
    uint32_t width  = 1440;

    VRPlayer::AppCatalog::EyeSizeFitter::fit(make_aspect(4, 3),
                                            &width,
                                            &height);

    EXPECT_EQ(width,
              1440u);
    EXPECT_EQ(height,
              1080u);
}

TEST(EyeSizeFitter, NoShapeOrNoSizeLeavesTheSizeAlone)
{
    uint32_t height = 1080;
    uint32_t width  = 1920;

    VRPlayer::AppCatalog::EyeSizeFitter::fit(make_aspect(0, 0),
                                            &width,
                                            &height);

    EXPECT_EQ(width,
              1920u);
    EXPECT_EQ(height,
              1080u);

    uint32_t no_height = 0;
    uint32_t no_width  = 0;

    VRPlayer::AppCatalog::EyeSizeFitter::fit(make_aspect(4, 3),
                                            &no_width,
                                            &no_height);

    EXPECT_EQ(no_width,
              0u);
    EXPECT_EQ(no_height,
              0u);
}
