/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CORE_EYE_SHIFT_PLANNER_H
#define STEREO_CORE_EYE_SHIFT_PLANNER_H

#include "analysis/recipe/shader_constant_table.h"
#include "analysis/recipe/types.h"
#include "stereo/core/types.h"

namespace Stereo
{
    namespace Core
    {
        /* Computes the shift that the vertex shaders give the scene for an eye. It does what moving the camera by half the separation does, with a shear that keeps what is
         * at the convergence distance in place: a point at the depth w is in_projection_scale_x * separation * (1 / w - 1 / distance) / 2 of the picture width apart in the two
         * images.
         */
        class EyeShiftPlanner
        {
        public:
            /* What the shift does to a picture that is at one depth all over: the x offset is that of the whole picture, for a w of 1. */
            static EyeShift flatten(const EyeShift& in_eye_shift,
                                    const float&    in_depth);

            /* The separation and the distance are in the units of the camera. No shift without a distance or a projection scale: the eyes would have nothing to converge at. */
            static EyeShift plan(const Analysis::Recipe::Eye& in_eye,
                                 const float&                 in_eye_separation,
                                 const float&                 in_convergence_distance,
                                 const float&                 in_projection_scale_x);

            /* The same for both eyes. */
            static EyeShiftArray plan_eyes(const float& in_eye_separation,
                                           const float& in_convergence_distance,
                                           const float& in_projection_scale_x);

            /* The numbers that a shader holds a vertex to a limit with (see Analysis::Recipe::NearParallaxLimit), for a limit L: x is L, y is L * L / 4, z is L / 2. A parallax p toward the
             * viewer becomes min(p, x - y / max(p, z) ), which leaves it as it is up to z, goes on without a bend there, and never gets to x.
             */
            static Analysis::Recipe::ShaderConstantTable::Constant plan_near_limit(const float& in_max_parallax);
        };
    }
}

#endif /* STEREO_CORE_EYE_SHIFT_PLANNER_H */
