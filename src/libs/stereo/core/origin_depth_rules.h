/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CORE_ORIGIN_DEPTH_RULES_H
#define STEREO_CORE_ORIGIN_DEPTH_RULES_H

#include "analysis/recipe/recipe_applier.h"
#include <stdint.h>

namespace Stereo
{
    namespace Core
    {
        /* What the depth of a draw's origin (the z translation of its view matrix) says about the draw, for OpenGL, whose camera looks down
         * -z. The live converter and the replay use these rules, so that both treat such draws alike.
         */
        class OriginDepthRules
        {
        public:
            /* Half the distance between the eye pictures of a point at the view z in_origin_z, as a part of the picture width, for eyes with
             * this separation that converge at this distance: positive for a point that is nearer than that. 0 for a point that is not in
             * front of the camera (z of 0 or more) and without a distance.
             */
            static float get_eye_parallax(const float& in_origin_z,
                                          const float& in_projection_x_scale,
                                          const bool&  in_is_perspective,
                                          const float& in_eye_separation,
                                          const float& in_convergence_distance);

            /* Whether a draw of the scene is attached to the camera, and so is made the same for both eyes: its origin is nearer than
             * Comfort::camera_attached_depth of the convergence distance (a flat overlay, with its origin at the camera, is), and its vertices
             * are not already in the space of the camera.
             */
            static bool is_attached_to_camera(const float& in_origin_z,
                                              const float& in_camera_attached_depth,
                                              const float& in_convergence_distance,
                                              const bool&  in_is_eye_space);

            /* The sideways shift, in pixels, of a part that protrudes from an object and is drawn the same for both eyes: its push, plus what
             * the eyes would have given its origin (in_eye_parallax, see get_eye_parallax()), kept within the near and far limits of the
             * scene.
             */
            static float plan_part_shift(const Analysis::Recipe::RecipeApplier& in_applier,
                                         const uint64_t&                        in_shape_key,
                                         const Analysis::Recipe::Eye&           in_eye,
                                         const float&                           in_picture_width_pixels,
                                         const float&                           in_push_shift_pixels,
                                         const float&                           in_eye_parallax);
        };
    }
}

#endif /* STEREO_CORE_ORIGIN_DEPTH_RULES_H */
