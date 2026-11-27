/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for CallDrawClassCombiner: what is made of a call that makes several draws.
 */
#include <gtest/gtest.h>
#include "stereo/core/call_draw_class_combiner.h"

TEST(CallDrawClassCombiner, ACallWithoutDrawsIsSkippedAndNotPushed)
{
    const Stereo::Core::CallDrawClassCombiner combiner;

    EXPECT_EQ   (combiner.get_draw_class(),
                 Analysis::Recipe::DrawClass::SKIPPED);
    EXPECT_FALSE(combiner.has_draws       () );
    EXPECT_FALSE(combiner.has_many_classes() );
    EXPECT_FALSE(combiner.is_pushed       () );
}

TEST(CallDrawClassCombiner, OneAffectedDrawMakesTheCallAffected)
{
    Stereo::Core::CallDrawClassCombiner combiner;

    combiner.add(Analysis::Recipe::DrawClass::UNAFFECTED,
                 true /* in_is_pushed */);
    combiner.add(Analysis::Recipe::DrawClass::AFFECTED,
                 false /* in_is_pushed */);
    combiner.add(Analysis::Recipe::DrawClass::SKIPPED,
                 true /* in_is_pushed */);

    EXPECT_EQ   (combiner.get_draw_class(),
                 Analysis::Recipe::DrawClass::AFFECTED);
    EXPECT_TRUE (combiner.has_many_classes() );
    EXPECT_FALSE(combiner.is_pushed       () );
}

TEST(CallDrawClassCombiner, AnUnaffectedDrawWinsOverASkippedOne)
{
    Stereo::Core::CallDrawClassCombiner combiner;

    combiner.add(Analysis::Recipe::DrawClass::SKIPPED,
                 false /* in_is_pushed */);
    combiner.add(Analysis::Recipe::DrawClass::UNAFFECTED,
                 false /* in_is_pushed */);

    EXPECT_EQ(combiner.get_draw_class(),
              Analysis::Recipe::DrawClass::UNAFFECTED);
}

TEST(CallDrawClassCombiner, ACallIsPushedIfEveryDrawOfItIs)
{
    Stereo::Core::CallDrawClassCombiner combiner;

    combiner.add(Analysis::Recipe::DrawClass::UNAFFECTED,
                 true /* in_is_pushed */);
    combiner.add(Analysis::Recipe::DrawClass::UNAFFECTED,
                 true /* in_is_pushed */);

    EXPECT_TRUE (combiner.has_draws       () );
    EXPECT_FALSE(combiner.has_many_classes() );
    EXPECT_TRUE (combiner.is_pushed       () );
}
