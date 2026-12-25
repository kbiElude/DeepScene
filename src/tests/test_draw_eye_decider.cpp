/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for DrawEyeDecider.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/draw_eye_decider.h"

namespace
{
    Analysis::Recipe::DrawTarget get_target()
    {
        Analysis::Recipe::DrawTarget result;

        result.depth_format = 75;
        result.format       = 21;
        result.height       = 720;
        result.width        = 1280;

        return result;
    }
}

TEST(DrawEyeDecider, TheEntryOfTheShaderDecidesWithoutAnException)
{
    Analysis::Recipe::EditedPixelShader pixel_shader;
    const auto                          target       = get_target();

    pixel_shader.draw_mode = Analysis::Recipe::EyeDrawMode::ONCE;

    const auto decision = Analysis::Recipe::DrawEyeDecider::decide(pixel_shader,
                                                                   target);

    EXPECT_EQ   (decision.draw_mode,
                 Analysis::Recipe::EyeDrawMode::ONCE);
    EXPECT_FALSE(decision.is_shift_suppressed);
}

TEST(DrawEyeDecider, AnExceptionIsOnlyForItsTarget)
{
    Analysis::Recipe::EditedPixelShader   pixel_shader;
    const auto                            target           = get_target();
    Analysis::Recipe::DrawTargetException target_exception;

    target_exception.draw_mode           = Analysis::Recipe::EyeDrawMode::ONCE;
    target_exception.is_shift_suppressed = true;
    target_exception.target              = target;

    pixel_shader.target_exception_vec = {target_exception};

    const auto exception_decision = Analysis::Recipe::DrawEyeDecider::decide(pixel_shader,
                                                                             target);

    EXPECT_EQ  (exception_decision.draw_mode,
                Analysis::Recipe::EyeDrawMode::ONCE);
    EXPECT_TRUE(exception_decision.is_shift_suppressed);

    /* A target that differs in any of the numbers is another one. */
    for (auto number_ptr : {&Analysis::Recipe::DrawTarget::depth_format, &Analysis::Recipe::DrawTarget::format, &Analysis::Recipe::DrawTarget::height, &Analysis::Recipe::DrawTarget::width})
    {
        auto other_target = target;

        (other_target.*number_ptr)++;

        const auto decision = Analysis::Recipe::DrawEyeDecider::decide(pixel_shader,
                                                                       other_target);

        EXPECT_EQ   (decision.draw_mode,
                     Analysis::Recipe::EyeDrawMode::EACH_EYE);
        EXPECT_FALSE(decision.is_shift_suppressed);
    }
}
