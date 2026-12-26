/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for TargetSizeTracker. The last one makes random calls the way the plans of this class and of EyeContentTracker say together, and compares what each eye gets with a model
 * that has one size and two pictures of everything.
 */
#include <gtest/gtest.h>
#include "stereo/core/eye_content_tracker.h"
#include "stereo/core/target_size_tracker.h"
#include <algorithm>
#include <array>
#include <map>
#include <random>

namespace
{
    constexpr auto FIXED           = Analysis::Recipe::ResolutionMode::FIXED;
    constexpr auto FOLLOWS_PICTURE = Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;

    typedef std::vector<const void*> TargetVector;

    class TargetSizeTrackerTest : public ::testing::Test
    {
    protected:
        static Stereo::Core::WrittenTarget make_written(const void* in_target_ptr,
                                                        const bool& in_is_replaced)
        {
            Stereo::Core::WrittenTarget result;

            result.is_replaced = in_is_replaced;
            result.target_ptr  = in_target_ptr;

            return result;
        }

        static void expect_written(const Stereo::Core::SizeWritePlan& in_plan,
                                   const bool&                        in_is_fixed_version_written,
                                   const bool&                        in_is_larger_version_written,
                                   const TargetVector&                in_converted_target_vec = {})
        {
            EXPECT_EQ(in_plan.converted_target_vec,
                      in_converted_target_vec);
            EXPECT_EQ(in_plan.is_fixed_version_written,
                      in_is_fixed_version_written);
            EXPECT_EQ(in_plan.is_larger_version_written,
                      in_is_larger_version_written);
        }

        const int                       m_color   = 0;
        const int                       m_depth   = 0;
        const int                       m_texture = 0;
        Stereo::Core::TargetSizeTracker m_tracker;
    };
}

TEST_F(TargetSizeTrackerTest, ATextureServesASimulationAndThenThePicture)
{
    expect_written(m_tracker.plan_draw(FIXED, {make_written(&m_texture, true /* in_is_replaced */)}, {}),
                   true,   /* in_is_fixed_version_written  */
                   false); /* in_is_larger_version_written */
    EXPECT_EQ     (m_tracker.find_read_version(FOLLOWS_PICTURE, &m_texture),
                   FIXED);

    expect_written(m_tracker.plan_draw(FOLLOWS_PICTURE, {make_written(&m_texture, true /* in_is_replaced */)}, {}),
                   false, /* in_is_fixed_version_written  */
                   true); /* in_is_larger_version_written */
    EXPECT_EQ     (m_tracker.find_read_version(FIXED, &m_texture),
                   FOLLOWS_PICTURE);
}

TEST_F(TargetSizeTrackerTest, WhatIsAddedToThePictureOfTheOtherSizeNeedsAConversion)
{
    m_tracker.plan_draw(FIXED,
                        {make_written(&m_texture, true /* in_is_replaced */)},
                        {});

    expect_written(m_tracker.plan_draw(FOLLOWS_PICTURE, {make_written(&m_texture, false /* in_is_replaced */)}, {}),
                   false, /* in_is_fixed_version_written  */
                   true,  /* in_is_larger_version_written */
                   {&m_texture});
    expect_written(m_tracker.plan_draw(FOLLOWS_PICTURE, {make_written(&m_texture, false /* in_is_replaced */)}, {}),
                   false, /* in_is_fixed_version_written  */
                   true); /* in_is_larger_version_written */
    expect_written(m_tracker.plan_draw(FIXED, {make_written(&m_texture, false /* in_is_replaced */)}, {}),
                   true,  /* in_is_fixed_version_written  */
                   false, /* in_is_larger_version_written */
                   {&m_texture});
}

TEST_F(TargetSizeTrackerTest, ADepthBufferThatIsOnlyTestedAgainstMustHaveTheSizeOfTheDraw)
{
    m_tracker.plan_draw(FOLLOWS_PICTURE,
                        {make_written(&m_depth, true /* in_is_replaced */)},
                        {});

    expect_written(m_tracker.plan_draw(FIXED, {make_written(&m_color, true /* in_is_replaced */)}, {&m_depth}),
                   true,  /* in_is_fixed_version_written  */
                   false, /* in_is_larger_version_written */
                   {&m_depth});

    /* Nothing was written to it, so both versions hold the picture. */
    for (const auto& mode : {FIXED, FOLLOWS_PICTURE})
    {
        EXPECT_EQ(m_tracker.find_read_version(mode, &m_depth),
                  mode);
    }
}

TEST_F(TargetSizeTrackerTest, AfterAClearBothSizesCanBeDrawnWithoutAConversion)
{
    m_tracker.on_larger_version_made(&m_depth);

    expect_written(m_tracker.plan_clear({make_written(&m_depth, true /* in_is_replaced */)}),
                   true,  /* in_is_fixed_version_written  */
                   true); /* in_is_larger_version_written */

    /* A clear of the stencil alone replaces only a part of a depth buffer. It must not leave one version behind. */
    expect_written(m_tracker.plan_clear({make_written(&m_depth, false /* in_is_replaced */)}),
                   true,  /* in_is_fixed_version_written  */
                   true); /* in_is_larger_version_written */
    expect_written(m_tracker.plan_draw(FOLLOWS_PICTURE, {make_written(&m_depth, false /* in_is_replaced */)}, {}),
                   false, /* in_is_fixed_version_written  */
                   true); /* in_is_larger_version_written */
    expect_written(m_tracker.plan_clear({make_written(&m_depth, false /* in_is_replaced */)}),
                   false, /* in_is_fixed_version_written  */
                   true); /* in_is_larger_version_written */

    /* A version that is out of date is not worth a clear of a part of it. */
    m_tracker.plan_draw(FIXED,
                        {make_written(&m_depth, true /* in_is_replaced */)},
                        {});

    expect_written(m_tracker.plan_clear({make_written(&m_depth, false /* in_is_replaced */)}),
                   true,   /* in_is_fixed_version_written  */
                   false); /* in_is_larger_version_written */
}

TEST_F(TargetSizeTrackerTest, ACopyHasTheSizeOfItsSource)
{
    expect_written(m_tracker.plan_copy(&m_color, make_written(&m_texture, true /* in_is_replaced */) ),
                   true,   /* in_is_fixed_version_written  */
                   false); /* in_is_larger_version_written */

    m_tracker.plan_draw(FOLLOWS_PICTURE,
                        {make_written(&m_color, true /* in_is_replaced */)},
                        {});

    expect_written(m_tracker.plan_copy(&m_color, make_written(&m_texture, true /* in_is_replaced */) ),
                   false, /* in_is_fixed_version_written  */
                   true); /* in_is_larger_version_written */
    EXPECT_EQ     (m_tracker.find_read_version(FIXED, &m_texture),
                   FOLLOWS_PICTURE);
}

TEST_F(TargetSizeTrackerTest, ANewTargetAtTheAddressOfAReleasedOneHasOnlyItsOwnSize)
{
    m_tracker.plan_draw(FOLLOWS_PICTURE,
                        {make_written(&m_color, true /* in_is_replaced */), make_written(&m_texture, true /* in_is_replaced */)},
                        {});
    m_tracker.forget   (&m_color);

    EXPECT_EQ(m_tracker.find_read_version(FOLLOWS_PICTURE, &m_color),
              FIXED);
    EXPECT_EQ(m_tracker.find_read_version(FOLLOWS_PICTURE, &m_texture),
              FOLLOWS_PICTURE);

    m_tracker.clear();

    EXPECT_EQ(m_tracker.find_read_version(FOLLOWS_PICTURE, &m_texture),
              FIXED);
}

TEST_F(TargetSizeTrackerTest, RandomCallsGiveEachEyeItsPictureAtWhicheverSizeItIs)
{
    constexpr auto     EACH_EYE  = Analysis::Recipe::EyeDrawMode::EACH_EYE;
    constexpr uint32_t N_CALLS   = 200000;
    constexpr uint32_t N_EYES    = 2;
    constexpr uint32_t N_TARGETS = 6;
    constexpr auto     ONCE      = Analysis::Recipe::EyeDrawMode::ONCE;

    /* A picture is the sum of what went into it: a number that is the same at both sizes. The first is that of the left eye. */
    typedef std::array<uint64_t, N_EYES>       EyePictures;
    typedef std::array<EyePictures, N_TARGETS> TargetPictures;

    Stereo::Core::EyeContentTracker                            eye_tracker;
    TargetPictures                                             model_array    = {};
    uint32_t                                                   n_both_sizes   = 0;
    uint32_t                                                   n_conversions  = 0;
    uint32_t                                                   n_larger_reads = 0;
    std::mt19937_64                                            random_engine(1234);
    std::map<Analysis::Recipe::ResolutionMode, TargetPictures> version_map    = {{FIXED, {}}, {FOLLOWS_PICTURE, {}}};

    const auto get_index_func = [&](const void* in_target_ptr)
    {
        return static_cast<size_t>(static_cast<const EyePictures*>(in_target_ptr) - model_array.data() );
    };
    const auto get_other_func = [](const Analysis::Recipe::ResolutionMode& in_mode)
    {
        return (in_mode == FIXED) ? FOLLOWS_PICTURE
                                  : FIXED;
    };

    /* What a copy holds that nobody wrote to must never be seen. Only the left picture of the fixed version is there from the start. */
    const auto spoil_func = [&](const size_t& in_n_target)
    {
        version_map.at(FIXED).at          (in_n_target) = {model_array.at(in_n_target).at(0), random_engine()};
        version_map.at(FOLLOWS_PICTURE).at(in_n_target) = {random_engine(),                   random_engine()};
    };

    for (size_t n_target = 0;
                n_target < N_TARGETS;
              ++n_target)
    {
        spoil_func(n_target);
    }

    for (uint32_t n_call = 0;
                  n_call < N_CALLS;
                ++n_call)
    {
        const auto                               eye_mode    = (random_engine() % 2 == 0) ? EACH_EYE
                                                                                          : ONCE;
        std::array<uint32_t, N_TARGETS>          index_array = {0, 1, 2, 3, 4, 5};
        const uint32_t                           kind        = random_engine() % 8; /* 0: a clear, 1: a copy, 2: a release (and a new target), others: a draw */
        const uint32_t                           n_written   = (kind == 1) ? 1
                                                                           : 1 + random_engine() % 3;
        const auto                               size_mode   = (random_engine() % 2 == 0) ? FIXED
                                                                                          : FOLLOWS_PICTURE;
        Stereo::Core::SizeWritePlan              size_plan;
        const uint64_t                           value       = random_engine();
        std::vector<Stereo::Core::WrittenTarget> written_vec;

        std::shuffle(index_array.begin(),
                     index_array.end  (),
                     random_engine);

        const EyePictures& source_ref   = model_array.at(index_array.at(n_written) );     /* never one of the written */
        const EyePictures& unwritten_ref = model_array.at(index_array.at(n_written + 1) ); /* bound, but not written   */

        if (kind == 2)
        {
            EyePictures& released_ref = model_array.at(index_array.at(0) );

            eye_tracker.forget(&released_ref);
            m_tracker.forget  (&released_ref);

            if (random_engine() % 2 == 0)
            {
                eye_tracker.on_right_copy_made  (&released_ref);
                m_tracker.on_larger_version_made(&released_ref);
            }

            released_ref = {value, value};

            spoil_func(index_array.at(0) );

            continue;
        }

        for (uint32_t n_target = 0;
                      n_target < n_written;
                    ++n_target)
        {
            written_vec.push_back(make_written(&model_array.at(index_array.at(n_target) ),
                                               random_engine() % 2 == 0) );
        }

        const bool is_source_per_eye = (eye_tracker.get_content(&source_ref) == Stereo::Core::EyeContent::OWN_PICTURES);
        const auto read_eye_mode     = (kind != 1)          ? eye_mode
                                     : (is_source_per_eye) ? EACH_EYE
                                                           : ONCE;
        const auto read_size         = m_tracker.find_read_version(size_mode,
                                                                   &source_ref);
        const bool is_right_read     = eye_tracker.is_right_copy_read(read_eye_mode,
                                                                      &source_ref);

        if (kind == 0)
        {
            size_plan = m_tracker.plan_clear(written_vec);
        }
        else
        if (kind == 1)
        {
            size_plan = m_tracker.plan_copy(&source_ref,
                                            written_vec.at(0) );
        }
        else
        {
            size_plan = m_tracker.plan_draw(size_mode,
                                            written_vec,
                                            {&unwritten_ref});
        }

        const auto copied_size = (size_plan.is_larger_version_written) ? FOLLOWS_PICTURE
                                                                       : FIXED;

        /* The sizes come first, while the tracker of the eyes still says what there was before the call. */
        for (const void* const target_ptr : size_plan.converted_target_vec)
        {
            const size_t   n_target         = get_index_func(target_ptr);
            const uint32_t n_converted_eyes = (eye_tracker.get_content(target_ptr) == Stereo::Core::EyeContent::LEFT_ONLY) ? 1
                                                                                                                          : 2;

            for (uint32_t n_eye = 0;
                          n_eye < n_converted_eyes;
                        ++n_eye)
            {
                version_map.at(copied_size).at(n_target).at(n_eye) = version_map.at(get_other_func(copied_size) ).at(n_target).at(n_eye);
            }

            ++n_conversions;
        }

        const auto eye_plan = (kind == 0) ? eye_tracker.plan_clear(written_vec)
                            : (kind == 1) ? eye_tracker.plan_copy (&source_ref,
                                                                   written_vec.at(0) )
                                          : eye_tracker.plan_draw (eye_mode,
                                                                   written_vec);

        for (const void* const target_ptr : eye_plan.copied_target_vec)
        {
            EyePictures& pictures_ref = version_map.at(copied_size).at(get_index_func(target_ptr) );

            pictures_ref.at(1) = pictures_ref.at(0);
        }

        /* The model makes every call for both eyes. What is made once reads what the left eye has. A copy reads at the size that it writes. */
        const auto        read_version    = (kind == 1) ? copied_size
                                                        : read_size;
        const EyePictures model_read      = source_ref;
        const EyePictures tracked_read    = version_map.at(read_version).at(get_index_func(&source_ref) );
        const auto        get_added_func  = [&](const EyePictures& in_read_pictures,
                                                const bool&        in_is_right_read,
                                                const uint32_t&    in_n_eye)
        {
            const uint64_t eye_value  = (kind     >  2 &&
                                         eye_mode == EACH_EYE) ? value * (1 + in_n_eye)
                                                               : value;
            const uint64_t read_value = (kind == 0) ? 0
                                                    : in_read_pictures.at( (in_is_right_read) ? 1 : 0);

            return eye_value + read_value * 3;
        };

        n_both_sizes   += (size_plan.is_fixed_version_written && size_plan.is_larger_version_written) ? 1 : 0;
        n_larger_reads += (read_version == FOLLOWS_PICTURE)                                           ? 1 : 0;

        for (uint32_t n_eye = 0;
                      n_eye < N_EYES;
                    ++n_eye)
        {
            const bool     is_model_right_read = (n_eye == 1 &&
                                                  (kind == 1 || eye_mode == EACH_EYE) );
            const uint64_t model_added         = get_added_func(model_read,
                                                                is_model_right_read,
                                                                n_eye);
            const uint64_t tracked_added       = get_added_func(tracked_read,
                                                                n_eye == 1 && is_right_read,
                                                                n_eye);

            for (const auto& written : written_vec)
            {
                const size_t n_target    = get_index_func(written.target_ptr);
                uint64_t&    picture_ref = model_array.at(n_target).at(n_eye);

                picture_ref = model_added + ( (written.is_replaced) ? 0 : picture_ref);

                for (const auto& mode : {FIXED, FOLLOWS_PICTURE})
                {
                    const bool is_version_written = (mode == FIXED) ? size_plan.is_fixed_version_written
                                                                    : size_plan.is_larger_version_written;

                    if (is_version_written   &&
                        (n_eye == 0          ||
                         eye_plan.is_made_twice) )
                    {
                        uint64_t& version_ref = version_map.at(mode).at(n_target).at(n_eye);

                        version_ref = tracked_added + ( (written.is_replaced) ? 0 : version_ref);
                    }
                }
            }
        }

        for (size_t n_target = 0;
                    n_target < N_TARGETS;
                  ++n_target)
        {
            const EyePictures& model_ref     = model_array.at(n_target);
            const bool         is_right_used = eye_tracker.is_right_copy_read(EACH_EYE,
                                                                             &model_ref);

            /* A draw of either size gets the picture. */
            for (const auto& mode : {FIXED, FOLLOWS_PICTURE})
            {
                const EyePictures& version_ref = version_map.at(m_tracker.find_read_version(mode, &model_ref) ).at(n_target);

                ASSERT_EQ(version_ref.at(0),
                          model_ref.at  (0) ) << "call " << n_call << ", target " << n_target;
                ASSERT_EQ(version_ref.at( (is_right_used) ? 1 : 0),
                          model_ref.at  (1) ) << "call " << n_call << ", target " << n_target;
            }
        }
    }

    /* The test is only worth something if all of this comes up often. */
    EXPECT_GT(n_both_sizes,
              N_CALLS / 50);
    EXPECT_GT(n_conversions,
              N_CALLS / 10);
    EXPECT_GT(n_larger_reads,
              N_CALLS / 10);
}
