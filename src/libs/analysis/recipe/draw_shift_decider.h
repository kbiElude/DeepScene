/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Decides whether a draw of an application that computes positions in shaders is shifted for an eye, as the recipe says (see ShaderShiftMode).
 */
#ifndef RECIPE_DRAW_SHIFT_DECIDER_H
#define RECIPE_DRAW_SHIFT_DECIDER_H

#include "analysis/recipe/types.h"
#include <stdint.h>

namespace Analysis
{
    namespace Recipe
    {
        class DrawShiftDecider
        {
        public:
            /* The hash is that of the code of the pixel shader that the draw is made with (see ShaderBytecodePatcher::compute_code_hash); 0 if it has none.
             * Returns false if the recipe does not say: the vertex shader is BY_PIXEL_SHADER, and its map does not have the pixel shader.
             */
            static bool decide(const EditedShader& in_vertex_shader,
                               const uint64_t&     in_pixel_shader_hash,
                               bool*               out_is_shifted_ptr);
        };
    }
}

#endif /* RECIPE_DRAW_SHIFT_DECIDER_H */
