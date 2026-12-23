/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_shader_draw_analyzer.h"

#include "analysis/api_dump_analysis/draw_measurer.h"
#include <array>

Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::D3D9ShaderDrawAnalyzer(const Stereo::D3D9::D3D9EditedShaderTable& in_shader_table,
                                                                     const ReadConstantsFunc&                   in_read_constants_func)
    :m_position_matrix_ptr(nullptr),
     m_read_constants_func(in_read_constants_func),
     m_shader_table       (in_shader_table)
{
    /* Stub */
}

bool Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::check_recipe(const Analysis::Recipe::Recipe& in_recipe,
                                                                std::string*                    out_error_ptr)
{
    const auto has_draws_func = [](const Analysis::Recipe::DrawSelector& in_selector)
    {
        return (in_selector.cover_key_vec.empty     () == false ||
                in_selector.draw_key_vec.empty      () == false ||
                in_selector.part_cover_key_vec.empty() == false ||
                in_selector.pass_draw_vec.empty     () == false ||
                in_selector.pass_key_vec.empty      () == false);
    };

    const bool names_affected   = has_draws_func(in_recipe.affected);
    const bool names_pushed     = has_draws_func(in_recipe.pushed);
    const bool names_skipped    = has_draws_func(in_recipe.skipped);
    const bool names_unaffected = has_draws_func(in_recipe.unaffected);
    bool       result           = (in_recipe.fixed_depth_draw_vec.empty() == true  &&
                                   in_recipe.rule_vec.empty            () == true  &&
                                   in_recipe.screen_parallax.is_enabled   == false &&
                                   in_recipe.view_anchor_shift.is_enabled == false &&
                                   names_affected                         == false &&
                                   names_pushed                           == false &&
                                   names_skipped                          == false &&
                                   names_unaffected                       == false);

    if (result == false)
    {
        *out_error_ptr = "The recipe has rules or lists of draws, which the analysis by shaders (live_analysis) cannot tell apart";
    }

    if (result)
    {
        const auto& comfort = in_recipe.comfort;

        result = (comfort.camera_attached_depth      == 0.0f &&
                  comfort.measures_depth             == true &&
                  comfort.scene_override_vec.empty() == true);

        if (result == false)
        {
            *out_error_ptr = "The analysis by shaders (live_analysis) does not tell scenes apart: the recipe needs comfort.measure_depth, and can have neither settings for single scenes "
                             "nor draws that are attached to the camera";
        }
    }

    return result;
}

bool Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::classify_draw(Analysis::Recipe::DrawClass* out_draw_class_ptr,
                                                                 std::string*                 out_error_ptr)
{
    (void) out_error_ptr;

    *out_draw_class_ptr = Analysis::Recipe::DrawClass::AFFECTED;

    return true;
}

bool Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::find_projection(Analysis::APIDumpAnalysis::DrawProjection* out_projection_ptr)
{
    constexpr uint32_t N_COMPONENTS = 4;
    constexpr uint32_t N_CONSTANTS  = 4;

    bool result = false;

    if (m_position_matrix_ptr != nullptr)
    {
        std::array<float, N_COMPONENTS * N_CONSTANTS> constant_f32vec;

        m_read_constants_func(m_position_matrix_ptr->first_constant,
                              N_CONSTANTS,
                              constant_f32vec.data() );

        const auto position_f32mat = Analysis::APIDumpAnalysis::DrawMeasurer::make_position_matrix(m_position_matrix_ptr->layout,
                                                                                                   constant_f32vec.data() );

        result = Analysis::APIDumpAnalysis::DrawMeasurer::find_projection(position_f32mat,
                                                                          out_projection_ptr);
    }

    return result;
}

uint64_t Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::get_scene_key() const
{
    return 0;
}

bool Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::is_followed(const APIInterceptor::APIFunction& in_function) const
{
    return (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE          ||
            in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET           ||
            in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER);
}

void Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::on_call(const APIInterceptor::APIFunction&         in_function,
                                                           const uint32_t&                            in_n_arguments,
                                                           const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    (void) in_n_arguments;

    if (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER)
    {
        /* SetVertexShader(self, pShader) */
        m_position_matrix_ptr = m_shader_table.find_position_matrix_ptr(in_arguments_ptr[1].get_ptr() );
    }
    else
    {
        /* The device is new, or about to be reset: it has no shader. */
        m_position_matrix_ptr = nullptr;
    }
}
