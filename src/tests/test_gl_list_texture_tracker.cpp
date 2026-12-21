/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The textures that a display list of an OpenGL application leaves bound, which no call of the application shows when the list is called.
 */
#include <gtest/gtest.h>
#include "OpenGL/gl_list_texture_tracker.h"

TEST(GLListTextureTracker, AListThatWasNeverCompiledBindsNothing)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 99;

    EXPECT_FALSE(tracker.find_bound_texture(5,
                                           &texture) );
    EXPECT_FALSE(tracker.has_items() );
}

TEST(GLListTextureTracker, TheLastTextureThatAListBindsIsTheOneItLeavesBound)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 0;

    tracker.begin_list(5);
    tracker.add_texture(10);
    tracker.add_texture(11);
    tracker.end_list();

    ASSERT_TRUE(tracker.find_bound_texture(5,
                                          &texture) );
    EXPECT_EQ   (texture,
                 11u);
    EXPECT_TRUE (tracker.has_items() );
}

TEST(GLListTextureTracker, AListThatBindsNothingLeavesTheTextureAlone)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 99;

    tracker.begin_list(5);
    tracker.end_list();

    EXPECT_FALSE(tracker.find_bound_texture(5,
                                           &texture) );
    EXPECT_EQ   (texture,
                 99u);
}

TEST(GLListTextureTracker, AListThatCallsAnotherListLeavesWhatTheLastOfThemBound)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 0;

    tracker.begin_list(1);
    tracker.add_texture(10);
    tracker.end_list();

    tracker.begin_list(2);
    tracker.add_texture(20);
    tracker.add_call(1);
    tracker.end_list();

    ASSERT_TRUE(tracker.find_bound_texture(2,
                                          &texture) );
    EXPECT_EQ   (texture,
                 10u);

    tracker.begin_list(3);
    tracker.add_call(1);
    tracker.add_texture(30);
    tracker.end_list();

    ASSERT_TRUE(tracker.find_bound_texture(3,
                                          &texture) );
    EXPECT_EQ   (texture,
                 30u);
}

TEST(GLListTextureTracker, ACallOfAListThatBindsNothingFallsBackToTheEarlierBind)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 0;

    tracker.begin_list(1);
    tracker.end_list();

    tracker.begin_list(2);
    tracker.add_texture(20);
    tracker.add_call(1);
    tracker.add_call(77);
    tracker.end_list();

    ASSERT_TRUE(tracker.find_bound_texture(2,
                                          &texture) );
    EXPECT_EQ   (texture,
                 20u);
}

TEST(GLListTextureTracker, CompilingAListAgainReplacesWhatItHeld)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 0;

    tracker.begin_list(5);
    tracker.add_texture(10);
    tracker.end_list();

    tracker.begin_list(5);
    tracker.add_texture(12);
    tracker.end_list();

    ASSERT_TRUE(tracker.find_bound_texture(5,
                                          &texture) );
    EXPECT_EQ   (texture,
                 12u);

    tracker.begin_list(5);
    tracker.end_list();

    EXPECT_FALSE(tracker.find_bound_texture(5,
                                           &texture) );
}

TEST(GLListTextureTracker, DeletingListsForgetsExactlyTheLists)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 0;

    for (uint32_t list = 1;
                  list <= 4;
                ++list)
    {
        tracker.begin_list(list);
        tracker.add_texture(list * 10);
        tracker.end_list();
    }

    tracker.erase(2,
                  2);

    EXPECT_TRUE (tracker.find_bound_texture(1,
                                           &texture) );
    EXPECT_FALSE(tracker.find_bound_texture(2,
                                           &texture) );
    EXPECT_FALSE(tracker.find_bound_texture(3,
                                           &texture) );
    EXPECT_TRUE (tracker.find_bound_texture(4,
                                           &texture) );
}

TEST(GLListTextureTracker, ListsThatCallThemselvesEndAtTheLimitOfTheNesting)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 0;

    tracker.begin_list(1);
    tracker.add_call(1);
    tracker.end_list();

    EXPECT_FALSE(tracker.find_bound_texture(1,
                                           &texture) );
}

TEST(GLListTextureTracker, AListThatPopsWhatItPushedTakesBackTheBindsMadeBetween)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 0;

    tracker.begin_list(1);
    tracker.add_texture(10);
    tracker.begin_scope(true /* in_has_texture */);
    tracker.add_texture(11);
    EXPECT_TRUE(tracker.end_scope() );
    EXPECT_TRUE(tracker.end_list() );

    ASSERT_TRUE(tracker.find_bound_texture(1,
                                          &texture) );
    EXPECT_EQ   (texture,
                 10u);
}

TEST(GLListTextureTracker, APushThatDoesNotSaveTheTexturesKeepsTheBindsMadeBetween)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 0;

    tracker.begin_list(1);
    tracker.add_texture(10);
    tracker.begin_scope(false /* in_has_texture */);
    tracker.add_texture(11);
    EXPECT_TRUE(tracker.end_scope() );
    EXPECT_TRUE(tracker.end_list() );

    ASSERT_TRUE(tracker.find_bound_texture(1,
                                          &texture) );
    EXPECT_EQ   (texture,
                 11u);
}

TEST(GLListTextureTracker, AnEmptyPairOfPushesAroundNothingChangesNothing)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;
    uint32_t                                   texture = 0;

    tracker.begin_list(1);
    tracker.begin_scope(false /* in_has_texture */);
    tracker.begin_scope(true  /* in_has_texture */);
    EXPECT_TRUE(tracker.end_scope() );
    EXPECT_TRUE(tracker.end_scope() );
    tracker.add_texture(12);
    EXPECT_TRUE(tracker.end_list() );

    ASSERT_TRUE(tracker.find_bound_texture(1,
                                          &texture) );
    EXPECT_EQ   (texture,
                 12u);
}

TEST(GLListTextureTracker, AListThatPopsWhatItDidNotPushIsToldSo)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;

    tracker.begin_list(1);

    EXPECT_FALSE(tracker.end_scope() );
    EXPECT_TRUE (tracker.end_list() );
}

TEST(GLListTextureTracker, AListThatPushesWithoutPoppingIsToldSoAtItsEnd)
{
    Stereo::ConverterDLL::GLListTextureTracker tracker;

    tracker.begin_list(1);
    tracker.begin_scope(true /* in_has_texture */);

    EXPECT_FALSE(tracker.end_list() );

    /* The next list starts clean. */
    tracker.begin_list(2);

    EXPECT_TRUE(tracker.end_list() );
}
