/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/recipe/draw_eye_decider.h"

Analysis::Recipe::DrawEyeDecider::Decision Analysis::Recipe::DrawEyeDecider::decide(const EditedPixelShader& in_pixel_shader,
                                                                                    const DrawTarget&        in_target)
{
    Decision result;

    result.draw_mode = in_pixel_shader.draw_mode;

    for (const auto& target_exception : in_pixel_shader.target_exception_vec)
    {
        if (is_same_target(target_exception.target,
                           in_target) )
        {
            result.draw_mode           = target_exception.draw_mode;
            result.is_shift_suppressed = target_exception.is_shift_suppressed;

            break;
        }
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
