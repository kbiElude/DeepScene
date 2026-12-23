/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for PicturePlacement: how the pixels of an application become those of the eye image.
 */
#include "gtest/gtest.h"
#include "picture_placement.h"
#include <vector>

namespace
{
    constexpr uint32_t ASKED_HEIGHT = 768;
    constexpr uint32_t ASKED_WIDTH  = 1024;

    Stereo::Core::PixelRect make_rect(const uint32_t& in_x,
                                      const uint32_t& in_y,
                                      const uint32_t& in_width,
                                      const uint32_t& in_height)
    {
        Stereo::Core::PixelRect result;

        result.height = in_height;
        result.width  = in_width;
        result.x      = in_x;
        result.y      = in_y;

        return result;
    }

    void expect_rect(const Stereo::Core::PixelRect& in_rect,
                     const Stereo::Core::PixelRect& in_expected_rect)
    {
        EXPECT_EQ(in_rect.height, in_expected_rect.height);
        EXPECT_EQ(in_rect.width,  in_expected_rect.width);
        EXPECT_EQ(in_rect.x,      in_expected_rect.x);
        EXPECT_EQ(in_rect.y,      in_expected_rect.y);
    }
}

TEST(PicturePlacement, NothingIsChangedBeforeTheSizesAreKnownAndWithoutATarget)
{
    Stereo::ConverterDLL::PicturePlacement placement;

    EXPECT_FALSE(placement.is_changed() );
    EXPECT_EQ   (placement.get_asked_width(), 0u);

    placement.plan(ASKED_WIDTH, ASKED_HEIGHT, 0, 0, 0);

    EXPECT_FALSE(placement.is_changed() );
    EXPECT_EQ   (placement.get_frame_height(), ASKED_HEIGHT);
    EXPECT_EQ   (placement.get_frame_width (), ASKED_WIDTH);
    expect_rect (placement.place_rect(make_rect(3, 5, 7, 11), false),
                 make_rect(3, 5, 7, 11) );
}

TEST(PicturePlacement, ThePictureIsEnlargedAndTheRestOfTheEyeImageIsBars)
{
    Stereo::ConverterDLL::PicturePlacement placement;

    placement.plan(ASKED_WIDTH, ASKED_HEIGHT, 2048, 2000, 0);

    EXPECT_TRUE(placement.is_changed() );
    EXPECT_EQ  (placement.get_frame_height(), 2000u);
    EXPECT_EQ  (placement.get_frame_width (), 2048u);
    expect_rect(placement.get_picture(),
                make_rect(0, 232, 2048, 1536) );
    expect_rect(placement.place_rect(make_rect(0, 128, 1024, 512), false),
                make_rect(0, 488, 2048, 1024) );
    EXPECT_EQ  (placement.place_x(100), 200u);
    EXPECT_EQ  (placement.place_y(100), 432u);

    uint32_t x = 0;
    uint32_t y = 0;

    placement.place_pixel(5, 6, &x, &y);

    EXPECT_EQ(x, 11u);
    EXPECT_EQ(y, 245u);
}

TEST(PicturePlacement, ARectangleThatReachesOutIsCutOnlyIfItIsToBeKeptInside)
{
    Stereo::ConverterDLL::PicturePlacement placement;

    placement.plan(ASKED_WIDTH, ASKED_HEIGHT, 2048, 1536, 0);

    expect_rect(placement.place_rect(make_rect(512, 0, 1024, 768), false),
                make_rect(1024, 0, 2048, 1536) );
    expect_rect(placement.place_rect(make_rect(512, 0, 1024, 768), true),
                make_rect(1024, 0, 1024, 1536) );
}

TEST(PicturePlacement, OnlyAnotherSizeOrScaleIsReportedAsAChange)
{
    Stereo::ConverterDLL::PicturePlacement placement;

    EXPECT_TRUE (placement.plan(ASKED_WIDTH, ASKED_HEIGHT, 2048, 1536, 0) );
    EXPECT_FALSE(placement.plan(ASKED_WIDTH, ASKED_HEIGHT, 2048, 1536, 0) );
    EXPECT_TRUE (placement.plan(ASKED_WIDTH, ASKED_HEIGHT, 2048, 1536, 1024) );
    EXPECT_TRUE (placement.plan(800,         600,          2048, 1536, 1024) );
}

TEST(PicturePlacement, TheLogSaysWhereThePictureIsOnlyIfThereAreBars)
{
    std::vector<std::string>               line_vec;
    Stereo::ConverterDLL::PicturePlacement placement;
    const Stereo::Core::LogFunc            log_func = [&](const std::string& in_line)
    {
        line_vec.push_back(in_line);
    };

    placement.plan     (ASKED_WIDTH, ASKED_HEIGHT, 2048, 1536, 0);
    placement.log_sizes("framebuffer", log_func);

    EXPECT_EQ(line_vec.size(), 1u);

    placement.plan     (ASKED_WIDTH, ASKED_HEIGHT, 2048, 2000, 0);
    placement.log_sizes("framebuffer", log_func);

    ASSERT_EQ(line_vec.size(), 3u);
    EXPECT_EQ(line_vec.at(2),
              "The picture is placed in the eye image of 2048 x 2000, at 0, 232");
}

TEST(PicturePlacement, ImagesThatTheChannelCannotHoldAreRefused)
{
    std::string                            error;
    Stereo::ConverterDLL::PicturePlacement placement;

    placement.plan(ASKED_WIDTH, ASKED_HEIGHT, 0, 0, 0);

    EXPECT_TRUE(placement.check_can_be_passed_on(&error) );

    placement.plan(100000, 100000, 0, 0, 0);

    EXPECT_FALSE(placement.check_can_be_passed_on(&error) );
    EXPECT_FALSE(error.empty() );
}

TEST(PicturePlacement, AnAreaThatDoesNotFollowThePictureKeepsItsSizeAndMovesWithTheCornerOfThePicture)
{
    Stereo::ConverterDLL::PicturePlacement placement;

    placement.plan(ASKED_WIDTH,
                   ASKED_HEIGHT,
                   2048,  /* in_target_width       */
                   2048,  /* in_target_height      */
                   0);    /* in_max_surface_extent */

    expect_rect(placement.place_area(make_rect(8, 16, 512, 256),
                                     Analysis::Recipe::ResolutionMode::FIXED),
                make_rect(8, 272, 512, 256) );
    expect_rect(placement.place_area(make_rect(8, 16, 512, 256),
                                     Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE),
                make_rect(16, 288, 1024, 512) );
}
