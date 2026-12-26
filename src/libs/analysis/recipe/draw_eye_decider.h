/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Decides how a draw is made for the two eyes, as the entry of its pixel shader in the recipe says: once or for each eye (see EyeDrawMode), and to targets of which size (see
 * ResolutionMode).
 */
#ifndef RECIPE_DRAW_EYE_DECIDER_H
#define RECIPE_DRAW_EYE_DECIDER_H

#include "analysis/recipe/shader_constant_table.h"
#include "analysis/recipe/types.h"

namespace Analysis
{
    namespace Recipe
    {
        class DrawEyeDecider
        {
        public:
            struct Decision
            {
                EyeDrawMode    draw_mode           = EyeDrawMode::EACH_EYE;
                bool           is_shift_suppressed = false;                           /* the draw is not shifted, whatever DrawShiftDecider says */
                ResolutionMode resolution_mode     = ResolutionMode::FOLLOWS_PICTURE;
            };

            /* The constants are those that the draw is made with. */
            static Decision decide(const EditedPixelShader&   in_pixel_shader,
                                   const DrawTarget&          in_target,
                                   const ShaderConstantTable& in_constant_table);

            /* Whether the two describe the same kind of target. */
            static bool is_same_target(const DrawTarget& in_a,
                                       const DrawTarget& in_b);

        private:
            /* Whether one of the conditions of the shader holds (see SamePictureCondition). */
            static bool is_picture_shared(const EditedPixelShader&   in_pixel_shader,
                                          const ShaderConstantTable& in_constant_table);
        };
    }
}

#endif /* RECIPE_DRAW_EYE_DECIDER_H */
