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
    const Analysis::Recipe::ShaderConstantTable constant_table;
    Analysis::Recipe::EditedPixelShader         pixel_shader;
    const auto                                  target         = get_target();

    pixel_shader.draw_mode = Analysis::Recipe::EyeDrawMode::ONCE;

    const auto decision = Analysis::Recipe::DrawEyeDecider::decide(pixel_shader,
                                                                   target,
                                                                   constant_table);

    EXPECT_EQ   (decision.draw_mode,
                 Analysis::Recipe::EyeDrawMode::ONCE);
    EXPECT_FALSE(decision.is_shift_suppressed);
}

TEST(DrawEyeDecider, AnExceptionIsOnlyForItsTarget)
{
    const Analysis::Recipe::ShaderConstantTable constant_table;
    Analysis::Recipe::EditedPixelShader         pixel_shader;
    const auto                                  target           = get_target();
    Analysis::Recipe::DrawTargetException       target_exception;

    target_exception.draw_mode           = Analysis::Recipe::EyeDrawMode::ONCE;
    target_exception.is_shift_suppressed = true;
    target_exception.target              = target;

    pixel_shader.target_exception_vec = {target_exception};

    const auto exception_decision = Analysis::Recipe::DrawEyeDecider::decide(pixel_shader,
                                                                             target,
                                                                             constant_table);

    EXPECT_EQ  (exception_decision.draw_mode,
                Analysis::Recipe::EyeDrawMode::ONCE);
    EXPECT_TRUE(exception_decision.is_shift_suppressed);

    /* A target that differs in any of the numbers is another one. */
    for (auto number_ptr : {&Analysis::Recipe::DrawTarget::depth_format, &Analysis::Recipe::DrawTarget::format, &Analysis::Recipe::DrawTarget::height, &Analysis::Recipe::DrawTarget::width})
    {
        auto other_target = target;

        (other_target.*number_ptr)++;

        const auto decision = Analysis::Recipe::DrawEyeDecider::decide(pixel_shader,
                                                                       other_target,
                                                                       constant_table);

        EXPECT_EQ   (decision.draw_mode,
                     Analysis::Recipe::EyeDrawMode::EACH_EYE);
        EXPECT_FALSE(decision.is_shift_suppressed);
    }
}

TEST(DrawEyeDecider, TheSizeOfTheTargetsIsAnotherQuestionThanTheEyes)
{
    Analysis::Recipe::SamePictureCondition      condition;
    const Analysis::Recipe::ShaderConstantTable constant_table;
    auto                                        other_target     = get_target();
    Analysis::Recipe::EditedPixelShader         pixel_shader;
    const auto                                  target           = get_target();
    Analysis::Recipe::DrawTargetException       target_exception;

    condition.limit                  = 1.0f; /* holds: no constant is set, so all are 0 */
    other_target.width               = 640;
    target_exception.resolution_mode = Analysis::Recipe::ResolutionMode::FIXED;
    target_exception.target          = other_target;

    pixel_shader.same_picture_condition_vec = {condition};
    pixel_shader.target_exception_vec       = {target_exception};

    const auto decision       = Analysis::Recipe::DrawEyeDecider::decide(pixel_shader,
                                                                         target,
                                                                         constant_table);
    const auto other_decision = Analysis::Recipe::DrawEyeDecider::decide(pixel_shader,
                                                                         other_target,
                                                                         constant_table);

    EXPECT_EQ(decision.draw_mode,
              Analysis::Recipe::EyeDrawMode::ONCE);
    EXPECT_EQ(decision.resolution_mode,
              Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    EXPECT_EQ(other_decision.resolution_mode,
              Analysis::Recipe::ResolutionMode::FIXED);
}

TEST(DrawEyeDecider, WhileAConditionHoldsBothEyesHaveOnePicture)
{
    constexpr uint32_t COMPONENT = 1;
    constexpr float    LIMIT     = 0.5f;
    constexpr uint32_t REGISTER  = 14;

    Analysis::Recipe::SamePictureCondition condition;
    Analysis::Recipe::ShaderConstantTable  constant_table;
    Analysis::Recipe::EditedPixelShader    pixel_shader;

    condition.component.binding.index = REGISTER;
    condition.component.binding.kind  = Analysis::Recipe::ShaderBindingKind::PS_FLOAT_CONSTANT;
    condition.component.component     = COMPONENT;
    condition.limit                   = LIMIT;

    pixel_shader.same_picture_condition_vec = {condition};

    for (const float value : {0.4f, 0.5f, 1.0f, -1.0f})
    {
        const Analysis::Recipe::ShaderConstantTable::Constant constant = {-9.0f, value, -9.0f, -9.0f};

        constant_table.set(condition.component.binding,
                           1, /* in_n_constants */
                           constant.data() );

        const auto decision = Analysis::Recipe::DrawEyeDecider::decide(pixel_shader,
                                                                       get_target(),
                                                                       constant_table);

        EXPECT_EQ(decision.draw_mode,
                  (value < LIMIT) ? Analysis::Recipe::EyeDrawMode::ONCE
                                  : Analysis::Recipe::EyeDrawMode::EACH_EYE) << value;
    }
}
