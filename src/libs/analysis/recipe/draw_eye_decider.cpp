/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/recipe/draw_eye_decider.h"

Analysis::Recipe::DrawEyeDecider::Decision Analysis::Recipe::DrawEyeDecider::decide(const EditedPixelShader&   in_pixel_shader,
                                                                                    const DrawTarget&          in_target,
                                                                                    const ShaderConstantTable& in_constant_table)
{
    Decision result;

    result.draw_mode       = in_pixel_shader.draw_mode;
    result.resolution_mode = in_pixel_shader.resolution_mode;

    for (const auto& target_exception : in_pixel_shader.target_exception_vec)
    {
        if (is_same_target(target_exception.target,
                           in_target) )
        {
            result.draw_mode           = target_exception.draw_mode;
            result.is_shift_suppressed = target_exception.is_shift_suppressed;
            result.resolution_mode     = target_exception.resolution_mode;

            break;
        }
    }

    /* One picture for both eyes is still a part of the picture, so its size stays as it is. */
    if (is_picture_shared(in_pixel_shader,
                          in_constant_table) )
    {
        result.draw_mode = EyeDrawMode::ONCE;
    }

    return result;
}

bool Analysis::Recipe::DrawEyeDecider::is_picture_shared(const EditedPixelShader&   in_pixel_shader,
                                                         const ShaderConstantTable& in_constant_table)
{
    bool result = false;

    for (const auto& condition : in_pixel_shader.same_picture_condition_vec)
    {
        const float value = in_constant_table.get_component(condition.component);

        result |= (value < condition.limit);
    }

    return result;
}

bool Analysis::Recipe::DrawEyeDecider::is_same_target(const DrawTarget& in_a,
                                                      const DrawTarget& in_b)
{
    return (in_a.depth_format == in_b.depth_format &&
            in_a.format       == in_b.format       &&
            in_a.height       == in_b.height       &&
            in_a.width        == in_b.width);
}
