/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/recipe/draw_shift_decider.h"

#include "common/macros.h"

bool Analysis::Recipe::DrawShiftDecider::decide(const EditedShader& in_vertex_shader,
                                                const uint64_t&     in_pixel_shader_hash,
                                                bool*               out_is_shifted_ptr)
{
    bool result = true;

    *out_is_shifted_ptr = false;

    switch (in_vertex_shader.shift_mode)
    {
        case ShaderShiftMode::ALWAYS:
        {
            *out_is_shifted_ptr = true;

            break;
        }

        case ShaderShiftMode::BY_PIXEL_SHADER:
        {
            const auto shift_iterator = in_vertex_shader.pixel_shader_shift_map.find(in_pixel_shader_hash);

            result = (shift_iterator != in_vertex_shader.pixel_shader_shift_map.end() );

            if (result)
            {
                *out_is_shifted_ptr = shift_iterator->second;
            }

            break;
        }

        case ShaderShiftMode::NEVER:
        {
            break;
        }

        default:
        {
            AI_FAIL_UNSUPPORTED(in_vertex_shader.shift_mode);
        }
    }

    return result;
}
