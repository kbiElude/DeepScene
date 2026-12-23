/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for DrawShiftDecider.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/draw_shift_decider.h"

namespace
{
    constexpr uint64_t FLAT_SHADER_HASH     = 0xa2;
    constexpr uint64_t SHIFTED_SHADER_HASH  = 0xa1;
    constexpr uint64_t UNLISTED_SHADER_HASH = 0xa3;
}

TEST(DrawShiftDecider, AShaderWithOneAnswerDoesNotNeedThePixelShader)
{
    bool                           is_shifted = false;
    Analysis::Recipe::EditedShader shader;

    shader.shift_mode = Analysis::Recipe::ShaderShiftMode::ALWAYS;

    EXPECT_TRUE(Analysis::Recipe::DrawShiftDecider::decide(shader,
                                                           UNLISTED_SHADER_HASH,
                                                          &is_shifted) );
    EXPECT_TRUE(is_shifted);

    shader.shift_mode = Analysis::Recipe::ShaderShiftMode::NEVER;

    EXPECT_TRUE (Analysis::Recipe::DrawShiftDecider::decide(shader,
                                                            UNLISTED_SHADER_HASH,
                                                           &is_shifted) );
    EXPECT_FALSE(is_shifted);
}

TEST(DrawShiftDecider, ThePixelShaderDecidesAndMustBeInTheList)
{
    bool                           is_shifted = false;
    Analysis::Recipe::EditedShader shader;

    shader.pixel_shader_shift_map = {{SHIFTED_SHADER_HASH, true}, {FLAT_SHADER_HASH, false} };
    shader.shift_mode             = Analysis::Recipe::ShaderShiftMode::BY_PIXEL_SHADER;

    EXPECT_TRUE(Analysis::Recipe::DrawShiftDecider::decide(shader,
                                                           SHIFTED_SHADER_HASH,
                                                          &is_shifted) );
    EXPECT_TRUE(is_shifted);

    EXPECT_TRUE (Analysis::Recipe::DrawShiftDecider::decide(shader,
                                                            FLAT_SHADER_HASH,
                                                           &is_shifted) );
    EXPECT_FALSE(is_shifted);

    EXPECT_FALSE(Analysis::Recipe::DrawShiftDecider::decide(shader,
                                                            UNLISTED_SHADER_HASH,
                                                           &is_shifted) );

    /* A draw without a pixel shader. */
    EXPECT_FALSE(Analysis::Recipe::DrawShiftDecider::decide(shader,
                                                            0,
                                                           &is_shifted) );
}
