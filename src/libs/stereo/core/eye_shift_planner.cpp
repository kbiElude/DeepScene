/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/eye_shift_planner.h"

Stereo::Core::EyeShift Stereo::Core::EyeShiftPlanner::plan(const Analysis::Recipe::Eye& in_eye,
                                                           const float&                 in_eye_separation,
                                                           const float&                 in_convergence_distance,
                                                           const float&                 in_projection_scale_x)
{
    constexpr float HALF = 0.5f;

    EyeShift result;

    if (in_convergence_distance > 0.0f &&
        in_projection_scale_x   > 0.0f)
    {
        /* For the left eye the scene moves toward the right, because the camera is to the left. */
        const float half_separation = (in_eye == Analysis::Recipe::Eye::LEFT) ? in_eye_separation * HALF
                                                                              : -in_eye_separation * HALF;

        result.x_offset       = half_separation * in_projection_scale_x;
        result.x_offset_per_w = -result.x_offset / in_convergence_distance;
    }

    return result;
}
