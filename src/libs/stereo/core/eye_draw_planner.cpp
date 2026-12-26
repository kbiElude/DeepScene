/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/eye_draw_planner.h"

#include "analysis/api_dump_analysis/draw_measurer.h"
#include "analysis/recipe/draw_eye_decider.h"
#include "stereo/core/eye_shift_planner.h"
#include <array>

Stereo::Core::EyeDrawPlanner::EyeDrawPlanner()
    :m_convergence_distance(0.0f),
     m_eye_separation      (0.0f),
     m_is_camera_known     (false),
     m_picture_scale       (1.0f),
     m_projection_scale_x  (0.0f)
{
    /* Stub */
}

void Stereo::Core::EyeDrawPlanner::begin_frame(const float& in_eye_separation,
                                               const float& in_convergence_distance)
{
    m_convergence_distance = in_convergence_distance;
    m_eye_separation       = in_eye_separation;
    m_is_camera_known      = false;

    plan_shifts();
}

void Stereo::Core::EyeDrawPlanner::on_constants_set(const Analysis::Recipe::ShaderBinding& in_first_binding,
                                                    const uint32_t&                        in_n_constants,
                                                    const float*                           in_data_ptr)
{
    m_constant_table.set(in_first_binding,
                         in_n_constants,
                         in_data_ptr);

    m_resolution_input_scaler.on_constants_set(in_first_binding,
                                               in_n_constants);
}

bool Stereo::Core::EyeDrawPlanner::plan(const Draw&  in_draw,
                                        EyeDrawPlan* out_plan_ptr,
                                        std::string* out_error_ptr)
{
    const auto        decision             = Analysis::Recipe::DrawEyeDecider::decide(*in_draw.pixel_shader_ptr,
                                                                                      in_draw.target,
                                                                                      m_constant_table);
    float             flat_depth           = 0.0f;
    bool              is_flat              = false;
    const bool        is_shifted           = (in_draw.is_shifted           &&
                                              decision.is_shift_suppressed == false);
    const bool        is_of_scene          = (is_shifted                                                      &&
                                              in_draw.projection_matrix_ptr != nullptr                        &&
                                              decision.draw_mode            == Analysis::Recipe::EyeDrawMode::EACH_EYE);
    const bool        result               = m_flat_depth_finder.on_draw(*in_draw.pixel_shader_ptr,
                                                                         m_constant_table,
                                                                        &is_flat,
                                                                        &flat_depth,
                                                                         out_error_ptr);
    const float       target_scale         = (decision.resolution_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE) ? m_picture_scale
                                                                                                                             : 1.0f;
    const auto* const vertex_input_vec_ptr = (in_draw.vertex_shader_ptr != nullptr) ? &in_draw.vertex_shader_ptr->resolution_input_vec
                                                                                    : nullptr;

    *out_plan_ptr                 = EyeDrawPlan();
    out_plan_ptr->draw_mode       = decision.draw_mode;
    out_plan_ptr->resolution_mode = decision.resolution_mode;

    m_resolution_input_scaler.plan_draw(m_constant_table,
                                        target_scale,
                                       &in_draw.pixel_shader_ptr->resolution_input_vec,
                                        vertex_input_vec_ptr,
                                       &out_plan_ptr->constant_write_vec);

    if (is_shifted                           &&
        in_draw.vertex_shader_ptr != nullptr)
    {
        if (in_draw.vertex_shader_ptr->limits_near_parallax)
        {
            out_plan_ptr->constant_write_vec.push_back(m_near_limit_write);
        }

        out_plan_ptr->measures_unwritten_depth = (is_of_scene                                          &&
                                                  in_draw.vertex_shader_ptr->measures_unwritten_depth);
    }

    if (is_of_scene)
    {
        std::array<float, Analysis::APIDumpAnalysis::DrawMeasurer::N_MATRIX_COMPONENTS> constant_f32vec;
        Analysis::Recipe::ShaderBinding                                                 first_binding;

        first_binding.index = in_draw.projection_matrix_ptr->first_constant;
        first_binding.kind  = Analysis::Recipe::ShaderBindingKind::VS_FLOAT_CONSTANT;

        m_constant_table.read(first_binding,
                              Analysis::APIDumpAnalysis::DrawMeasurer::N_MATRIX_CONSTANTS,
                              constant_f32vec.data() );

        out_plan_ptr->has_projection = Analysis::APIDumpAnalysis::DrawMeasurer::find_projection(*in_draw.projection_matrix_ptr,
                                                                                                 constant_f32vec.data(),
                                                                                                &out_plan_ptr->projection);

        if (m_is_camera_known            == false &&
            out_plan_ptr->has_projection)
        {
            m_is_camera_known    = true;
            m_projection_scale_x = out_plan_ptr->projection.x_scale;

            plan_shifts();
        }
    }

    for (size_t n_eye = 0;
                n_eye < m_eye_shift_array.size();
              ++n_eye)
    {
        /* What is made once is in the space of the left eye, also where it is made a second time for the targets of the right one. */
        const size_t    n_space_eye = (decision.draw_mode == Analysis::Recipe::EyeDrawMode::EACH_EYE) ? n_eye
                                                                                                      : 0;
        const EyeShift& eye_shift   = m_eye_shift_array.at(n_space_eye);

        out_plan_ptr->pixel_shift_array.at(n_eye) = (is_flat) ? EyeShiftPlanner::flatten(eye_shift,
                                                                                         flat_depth)
                                                              : eye_shift;

        if (is_shifted)
        {
            out_plan_ptr->vertex_shift_array.at(n_eye) = eye_shift;
        }
    }

    return result;
}

void Stereo::Core::EyeDrawPlanner::plan_shifts()
{
    m_eye_shift_array = EyeShiftPlanner::plan_eyes(m_eye_separation,
                                                   m_convergence_distance,
                                                   m_projection_scale_x);
}

void Stereo::Core::EyeDrawPlanner::reset()
{
    m_constant_table.clear         ();
    m_flat_depth_finder.clear      ();
    m_resolution_input_scaler.clear();

    m_is_camera_known    = false;
    m_projection_scale_x = 0.0f;

    plan_shifts();
}

void Stereo::Core::EyeDrawPlanner::set_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set)
{
    m_flat_depth_finder.set_edit_set(in_edit_set);

    m_near_limit_write.binding  = in_edit_set.near_parallax_limit.binding;
    m_near_limit_write.constant = EyeShiftPlanner::plan_near_limit(in_edit_set.near_parallax_limit.parallax);
}

void Stereo::Core::EyeDrawPlanner::set_picture_scale(const float& in_scale)
{
    m_picture_scale = in_scale;
}

std::vector<Stereo::Core::ShaderConstantWrite> Stereo::Core::EyeDrawPlanner::take_application_constants()
{
    std::vector<ShaderConstantWrite> result;

    m_resolution_input_scaler.plan_restoration(m_constant_table,
                                              &result);

    return result;
}
