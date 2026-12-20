/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/origin_depth_rules.h"

float Stereo::Core::OriginDepthRules::get_eye_parallax(const float& in_origin_z,
                                                       const float& in_projection_x_scale,
                                                       const bool&  in_is_perspective,
                                                       const float& in_eye_separation,
                                                       const float& in_convergence_distance)
{
    constexpr float HALF = 0.5f;

    float result = 0.0f;

    if (in_origin_z             < 0.0f &&
        in_convergence_distance > 0.0f)
    {
        /* Left-eye shift: half the separation, reduced by the convergence. The normalized picture is 2 wide, so this equals the eye-image
         * distance as a fraction of the picture width.
         */
        const float shift_in_units = in_eye_separation * HALF * (1.0f + in_origin_z / in_convergence_distance);

        result = (in_is_perspective) ? shift_in_units * in_projection_x_scale / -in_origin_z
                                     : shift_in_units * in_projection_x_scale;
    }

    return result;
}

bool Stereo::Core::OriginDepthRules::is_attached_to_camera(const float& in_origin_z,
                                                           const float& in_camera_attached_depth,
                                                           const float& in_convergence_distance,
                                                           const bool&  in_is_eye_space)
{
    const float attached_depth = in_camera_attached_depth * in_convergence_distance;

    return (attached_depth  >  0.0f           &&
            -in_origin_z    <  attached_depth &&
            in_is_eye_space == false);
}

float Stereo::Core::OriginDepthRules::plan_part_shift(const Analysis::Recipe::RecipeApplier& in_applier,
                                                      const uint64_t&                        in_shape_key,
                                                      const Analysis::Recipe::Eye&           in_eye,
                                                      const float&                           in_picture_width_pixels,
                                                      const float&                           in_push_shift_pixels,
                                                      const float&                           in_eye_parallax)
{
    constexpr float HALF = 0.5f;

    const auto& comfort    = in_applier.get_comfort           ();
    const auto* scene_ptr  = in_applier.find_scene_comfort_ptr(in_shape_key);
    const float near_limit = (scene_ptr != nullptr && scene_ptr->max_near_parallax > 0.0f) ? scene_ptr->max_near_parallax
                                                                                           : comfort.max_near_parallax;
    const float far_limit  = (scene_ptr != nullptr && scene_ptr->max_far_parallax  > 0.0f) ? scene_ptr->max_far_parallax
                                                                                           : comfort.max_far_parallax;

    /* The two pictures of the part are apart by twice the shift; the left one goes to the right for a part that is nearer than the screen. */
    const float sign         = (in_eye == Analysis::Recipe::Eye::LEFT) ? 1.0f
                                                                       : -1.0f;
    const float follow_shift = sign * in_eye_parallax * in_picture_width_pixels * HALF;
    float       parallax     = sign * (in_push_shift_pixels + follow_shift) / (HALF * in_picture_width_pixels);

    if (near_limit > 0.0f &&
        parallax   > near_limit)
    {
        parallax = near_limit;
    }

    if (far_limit > 0.0f &&
        parallax  < -far_limit)
    {
        parallax = -far_limit;
    }

    return sign * parallax * HALF * in_picture_width_pixels;
}
