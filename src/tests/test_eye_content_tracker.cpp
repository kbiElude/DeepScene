/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for EyeContentTracker. The last one makes random calls the way the plans say, and compares what each eye gets with a model that keeps two pictures of everything.
 */
#include <gtest/gtest.h>
#include "stereo/core/eye_content_tracker.h"
#include <algorithm>
#include <array>
#include <random>

namespace
{
    constexpr auto EACH_EYE = Analysis::Recipe::EyeDrawMode::EACH_EYE;
    constexpr auto ONCE     = Analysis::Recipe::EyeDrawMode::ONCE;

    typedef std::vector<const void*> TargetVector;

    Stereo::Core::WrittenTarget make_written(const void* in_target_ptr,
                                             const bool& in_is_replaced)
    {
        Stereo::Core::WrittenTarget result;

        result.is_replaced = in_is_replaced;
        result.target_ptr  = in_target_ptr;

        return result;
    }

    Stereo::Core::WrittenTarget make_added(const void* in_target_ptr)
    {
        return make_written(in_target_ptr,
                            false /* in_is_replaced */);
    }

    Stereo::Core::WrittenTarget make_replaced(const void* in_target_ptr)
    {
        return make_written(in_target_ptr,
                            true /* in_is_replaced */);
    }

    class EyeContentTrackerTest : public ::testing::Test
    {
    protected:
        int                             m_color   = 0;
        int                             m_depth   = 0;
        int                             m_texture = 0;
        Stereo::Core::EyeContentTracker m_tracker;
    };
}

TEST_F(EyeContentTrackerTest, AStepOfASimulationIsMadeOnceAndBothEyesReadIt)
{
    for (uint32_t n_step = 0;
                  n_step < 3;
                ++n_step)
    {
        const auto plan = m_tracker.plan_draw(ONCE,
                                              {make_added(&m_texture)});

        EXPECT_FALSE(plan.is_made_twice);
        EXPECT_TRUE (plan.copied_target_vec.empty() );
        EXPECT_FALSE(m_tracker.is_right_copy_read(EACH_EYE,
                                                  &m_texture) );
    }
}

TEST_F(EyeContentTrackerTest, TheFirstDrawForEachEyeCopiesWhatWasThere)
{
    const auto first_plan = m_tracker.plan_draw(EACH_EYE,
                                                {make_added(&m_color), make_replaced(&m_texture)});

    EXPECT_TRUE(first_plan.is_made_twice);
    EXPECT_EQ  (first_plan.copied_target_vec,
                (TargetVector{&m_color}) );

    const auto second_plan = m_tracker.plan_draw(EACH_EYE,
                                                 {make_added(&m_color), make_added(&m_texture)});

    EXPECT_TRUE(second_plan.is_made_twice);
    EXPECT_TRUE(second_plan.copied_target_vec.empty() );
    EXPECT_TRUE(m_tracker.is_right_copy_read(EACH_EYE,
                                             &m_color) );

    /* A shared step works in the space of the left eye. */
    EXPECT_FALSE(m_tracker.is_right_copy_read(ONCE,
                                              &m_color) );
}

TEST_F(EyeContentTrackerTest, AClearNeedsNoCopyOnceThereAreTwo)
{
    EXPECT_FALSE(m_tracker.plan_clear({make_replaced(&m_color)}).is_made_twice);

    m_tracker.plan_draw(EACH_EYE,
                        {make_added(&m_color)});

    EXPECT_TRUE(m_tracker.plan_clear({make_replaced(&m_color)}).is_made_twice);
    EXPECT_EQ  (m_tracker.get_content(&m_color),
                Stereo::Core::EyeContent::SAME_PICTURE);
    EXPECT_TRUE(m_tracker.plan_draw(EACH_EYE,
                                    {make_added(&m_color)}).copied_target_vec.empty() );
}

TEST_F(EyeContentTrackerTest, AClearGoesToARightCopyThatWasMadeEarly)
{
    m_tracker.on_right_copy_made(&m_depth);

    EXPECT_EQ  (m_tracker.get_content(&m_depth),
                Stereo::Core::EyeContent::LEFT_ONLY);
    EXPECT_TRUE(m_tracker.plan_clear({make_replaced(&m_depth)}).is_made_twice);
    EXPECT_TRUE(m_tracker.plan_draw(EACH_EYE,
                                    {make_added(&m_depth)}).copied_target_vec.empty() );
}

TEST_F(EyeContentTrackerTest, APoolTextureCanBeSharedAgain)
{
    m_tracker.plan_draw(EACH_EYE,
                        {make_replaced(&m_texture)});

    EXPECT_FALSE(m_tracker.plan_draw(ONCE,
                                     {make_replaced(&m_texture)}).is_made_twice);
    EXPECT_FALSE(m_tracker.is_right_copy_read(EACH_EYE,
                                              &m_texture) );

    /* The right copy is out of date now. */
    EXPECT_EQ(m_tracker.plan_draw(EACH_EYE,
                                  {make_added(&m_texture)}).copied_target_vec,
              (TargetVector{&m_texture}) );
}

TEST_F(EyeContentTrackerTest, ASharedDrawKeepsWhatEachEyeHas)
{
    m_tracker.plan_draw(EACH_EYE,
                        {make_added(&m_depth)});

    /* The depth of each eye decides which pixels of the color are drawn, so the color is different for each, too. */
    const auto plan = m_tracker.plan_draw(ONCE,
                                          {make_added(&m_color), make_added(&m_depth)});

    EXPECT_TRUE(plan.is_made_twice);
    EXPECT_EQ  (plan.copied_target_vec,
                (TargetVector{&m_color}) );
    EXPECT_EQ  (m_tracker.get_content(&m_color),
                Stereo::Core::EyeContent::OWN_PICTURES);
}

TEST_F(EyeContentTrackerTest, ACopyIsLikeItsSource)
{
    EXPECT_FALSE(m_tracker.plan_copy(&m_color,
                                     make_replaced(&m_texture) ).is_made_twice);

    m_tracker.plan_draw(EACH_EYE,
                        {make_added(&m_color)});

    EXPECT_TRUE(m_tracker.plan_copy(&m_color,
                                    make_replaced(&m_texture) ).is_made_twice);
    EXPECT_EQ  (m_tracker.get_content(&m_texture),
                Stereo::Core::EyeContent::OWN_PICTURES);
}

TEST_F(EyeContentTrackerTest, ANewTargetAtTheAddressOfAReleasedOneHoldsOnePicture)
{
    m_tracker.plan_draw(EACH_EYE,
                        {make_added(&m_color), make_added(&m_texture)});
    m_tracker.forget   (&m_color);

    EXPECT_EQ(m_tracker.get_content(&m_color),
              Stereo::Core::EyeContent::LEFT_ONLY);
    EXPECT_EQ(m_tracker.get_content(&m_texture),
              Stereo::Core::EyeContent::OWN_PICTURES);

    m_tracker.clear();

    EXPECT_EQ(m_tracker.get_content(&m_texture),
              Stereo::Core::EyeContent::LEFT_ONLY);
}

TEST_F(EyeContentTrackerTest, RandomCallsGiveEachEyeThePictureItWouldHaveWithTwoOfEverything)
{
    constexpr uint32_t N_CALLS   = 200000;
    constexpr uint32_t N_TARGETS = 6;

    /* A picture is a number that depends on everything that went into it. The first is that of the left eye. */
    typedef std::array<uint64_t, 2> EyePictures;

    std::array<EyePictures, N_TARGETS> model_array   = {};
    uint32_t                           n_different   = 0;
    uint32_t                           n_made_once   = 0;
    uint32_t                           n_made_twice  = 0;
    std::mt19937                       random_engine(1234);
    std::array<EyePictures, N_TARGETS> tracked_array = {};
    uint64_t                           unique_number = 1;

    const auto mix_func = [](const uint64_t& in_a,
                             const uint64_t& in_b)
    {
        return (in_a ^ (in_b + 0x9e3779b97f4a7c15ull + (in_a << 6) + (in_a >> 2) ) ) * 0xff51afd7ed558ccdull;
    };
    const auto random_func = [&](const uint32_t& in_n_values)
    {
        return static_cast<uint32_t>(random_engine() % in_n_values);
    };

    /* What a right copy holds that nobody wrote to must never be seen. */
    for (auto& pictures : tracked_array)
    {
        pictures.at(1) = ++unique_number;
    }

    for (uint32_t n_call = 0;
                  n_call < N_CALLS;
                ++n_call)
    {
        const uint32_t                           kind           = random_func(8); /* 0: a clear, 1: a copy, 2: a release (and a new target), others: a draw */
        const auto                               draw_mode      = (random_func(2) == 0) ? EACH_EYE
                                                                                        : ONCE;
        std::array<uint32_t, N_TARGETS>          index_array    = {0, 1, 2, 3, 4, 5};
        const uint32_t                           n_written      = (kind == 1) ? 1
                                                                              : 1 + random_func(3);
        Stereo::Core::EyeWritePlan               plan;
        const uint64_t                           value          = ++unique_number;
        std::vector<Stereo::Core::WrittenTarget> written_vec;

        std::shuffle(index_array.begin(),
                     index_array.end  (),
                     random_engine);

        const uint32_t source_index = index_array.at(n_written); /* never one of the written */

        if (kind == 2)
        {
            const uint32_t released_index = index_array.at(0);

            m_tracker.forget(&model_array.at(released_index) );

            if (random_func(2) == 0)
            {
                m_tracker.on_right_copy_made(&model_array.at(released_index) );
            }

            model_array.at  (released_index) = {value, value};
            tracked_array.at(released_index) = {value, ++unique_number};

            continue;
        }

        for (uint32_t n_target = 0;
                      n_target < n_written;
                    ++n_target)
        {
            const bool        is_replaced = (random_func(2) == 0);
            const void* const target_ptr  = &model_array.at(index_array.at(n_target) );

            written_vec.push_back(make_written(target_ptr,
                                               is_replaced) );
        }

        const void* const source_ptr         = &model_array.at(source_index);
        const bool        is_source_per_eye  = (m_tracker.get_content(source_ptr) == Stereo::Core::EyeContent::OWN_PICTURES);
        const auto        read_mode          = (kind != 1)          ? draw_mode
                                             : (is_source_per_eye) ? EACH_EYE
                                                                   : ONCE;
        const bool        is_right_copy_read = m_tracker.is_right_copy_read(read_mode,
                                                                            source_ptr);

        if (kind == 0)
        {
            plan = m_tracker.plan_clear(written_vec);
        }
        else
        if (kind == 1)
        {
            plan = m_tracker.plan_copy(source_ptr,
                                       written_vec.at(0) );
        }
        else
        {
            plan = m_tracker.plan_draw(draw_mode,
                                       written_vec);
        }

        n_made_once  += (plan.is_made_twice) ? 0 : 1;
        n_made_twice += (plan.is_made_twice) ? 1 : 0;

        for (const void* copied_target_ptr : plan.copied_target_vec)
        {
            const auto n_target = static_cast<const EyePictures*>(copied_target_ptr) - model_array.data();

            tracked_array.at(n_target).at(1) = tracked_array.at(n_target).at(0);
        }

        /* A call adds to what a target held, and what it adds depends on what it reads and on all the targets that are not replaced (the depth test). */
        const auto write_func = [&](std::array<EyePictures, N_TARGETS>* inout_array_ptr,
                                    const uint32_t&                     in_n_copy,
                                    const uint64_t&                     in_read_picture)
        {
            /* A draw for each eye is not the same for both: the shift is another one. */
            const bool     is_shifted  = (kind      >= 2 &&
                                          draw_mode == EACH_EYE);
            const uint64_t drawn_value = (is_shifted) ? value + (static_cast<uint64_t>(in_n_copy) << 32)
                                                      : value;
            const uint64_t added_value = (kind == 0) ? value
                                                     : mix_func(drawn_value,
                                                                in_read_picture);
            uint64_t       kept_value  = 0;

            for (const auto& written : written_vec)
            {
                const auto n_target = static_cast<const EyePictures*>(written.target_ptr) - model_array.data();

                if (written.is_replaced == false &&
                    kind                != 0)
                {
                    kept_value = mix_func(kept_value,
                                          inout_array_ptr->at(n_target).at(in_n_copy) );
                }
            }

            for (uint32_t n_target = 0;
                          n_target < n_written;
                        ++n_target)
            {
                const auto& written     = written_vec.at(n_target);
                uint64_t&   picture_ref = inout_array_ptr->at(index_array.at(n_target) ).at(in_n_copy);

                if (written.is_replaced)
                {
                    picture_ref = added_value;
                }
                else
                {
                    const uint64_t added_to_value = mix_func(picture_ref,
                                                             added_value);

                    picture_ref = mix_func(added_to_value,
                                           kept_value);
                }
            }
        };

        /* The model makes every call for both eyes. A draw that is made once in the plan reads what the left eye has. */
        const EyePictures model_source   = model_array.at(source_index);
        const EyePictures tracked_source = tracked_array.at(source_index);
        const bool        is_read_shared = (kind      != 1 &&
                                            draw_mode == ONCE);

        write_func(&model_array,
                   0,
                   model_source.at(0) );
        write_func(&model_array,
                   1,
                   model_source.at( (is_read_shared) ? 0 : 1) );
        write_func(&tracked_array,
                   0,
                   tracked_source.at(0) );

        if (plan.is_made_twice)
        {
            write_func(&tracked_array,
                       1,
                       tracked_source.at( (is_right_copy_read) ? 1 : 0) );
        }

        for (uint32_t n_target = 0;
                      n_target < N_TARGETS;
                    ++n_target)
        {
            const bool is_right_read = m_tracker.is_right_copy_read(EACH_EYE,
                                                                    &model_array.at(n_target) );

            n_different += (model_array.at(n_target).at(0) != model_array.at(n_target).at(1) ) ? 1 : 0;

            ASSERT_EQ(tracked_array.at(n_target).at(0),
                      model_array.at  (n_target).at(0) ) << "call " << n_call << ", target " << n_target;
            ASSERT_EQ(tracked_array.at(n_target).at( (is_right_read) ? 1 : 0),
                      model_array.at  (n_target).at(1) ) << "call " << n_call << ", target " << n_target;
        }
    }

    /* The test is only worth something if both kinds come up often, and if the eyes see different things. */
    EXPECT_GT(n_made_once,
              N_CALLS / 10);
    EXPECT_GT(n_made_twice,
              N_CALLS / 10);
    EXPECT_GT(n_different,
              N_CALLS / 10);
}
