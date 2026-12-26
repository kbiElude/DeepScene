/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Says what each draw of an application that computes positions in shaders is given for the two eyes: how often it is made, and what its shaders move its picture by. It needs
 * nothing of an API but the constants of the shaders, the kind of target, and which shaders a draw has.
 */
#ifndef STEREO_CORE_EYE_DRAW_PLANNER_H
#define STEREO_CORE_EYE_DRAW_PLANNER_H

#include "analysis/recipe/shader_constant_table.h"
#include "analysis/recipe/types.h"
#include "stereo/core/flat_draw_depth_finder.h"
#include "stereo/core/resolution_input_scaler.h"
#include "stereo/core/types.h"
#include <stdint.h>
#include <string>
#include <vector>

namespace Stereo
{
    namespace Core
    {
        class EyeDrawPlanner
        {
        public:
            /* What the application draws with. */
            struct Draw
            {
                bool                                                   is_shifted           = false;   /* whether the vertex shader is one that is given the shift                   */
                const Analysis::Recipe::EditedPixelShader*             pixel_shader_ptr     = nullptr;
                const Analysis::APIDumpAnalysis::ShaderPositionMatrix* projection_matrix_ptr = nullptr; /* where the vertex shader has the projection of the camera; nullptr: unknown */
                Analysis::Recipe::DrawTarget                           target;
                const Analysis::Recipe::EditedShader*                  vertex_shader_ptr     = nullptr; /* nullptr if the recipe does not list it                                     */
            };

            EyeDrawPlanner();

            /* Where the eyes are for the draws that follow, in the units of the camera. The projection that turns this into a shift is that of the first draw of the scene; until it
             * comes, the one of the frame before is used.
             */
            void begin_frame(const float& in_eye_separation,
                             const float& in_convergence_distance);

            /* To be called for each call that sets constants. */
            void on_constants_set(const Analysis::Recipe::ShaderBinding& in_first_binding,
                                  const uint32_t&                        in_n_constants,
                                  const float*                           in_data_ptr);

            /* To be called for each draw, before it is made. The device has what the plan says about constants after that. Returns false, with the reason in the error, if the recipe does not
             * say enough.
             */
            bool plan(const Draw&  in_draw,
                      EyeDrawPlan* out_plan_ptr,
                      std::string* out_error_ptr);

            /* To be called for a new device: forgets all that was set and drawn, not what the recipe says. */
            void reset();

            void set_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set);

            /* How much larger than the application asks the targets are that follow the picture. */
            void set_picture_scale(const float& in_scale);

            /* To be called before the application asks the device for its constants: what to write for it to find its own values. */
            std::vector<ShaderConstantWrite> take_application_constants();

        private:
            /* Computes m_eye_shift_array. */
            void plan_shifts();

            Analysis::Recipe::ShaderConstantTable m_constant_table;
            float                                 m_convergence_distance;
            float                                 m_eye_separation;
            EyeShiftArray                         m_eye_shift_array;
            FlatDrawDepthFinder                   m_flat_depth_finder;
            bool                                  m_is_camera_known;    /* whether a draw of this frame gave the projection */
            ShaderConstantWrite                   m_near_limit_write;   /* for EditedShader::limits_near_parallax           */
            float                                 m_picture_scale;
            float                                 m_projection_scale_x; /* 0: no draw gave one yet                          */
            ResolutionInputScaler                 m_resolution_input_scaler;
        };
    }
}

#endif /* STEREO_CORE_EYE_DRAW_PLANNER_H */
