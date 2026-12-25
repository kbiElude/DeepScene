/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_shader_draw_analyzer.h"

#include "analysis/api_dump_analysis/draw_measurer.h"
#include <array>

Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::D3D9ShaderDrawAnalyzer(const Stereo::D3D9::D3D9EditedShaderTable& in_shader_table,
                                                                     const ReadConstantsFunc&                   in_read_constants_func)
    :m_projection_matrix_ptr(nullptr),
     m_read_constants_func  (in_read_constants_func),
     m_shader_table         (in_shader_table)
{
    /* Stub */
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
    bool result = false;

    if (m_projection_matrix_ptr != nullptr)
    {
        std::array<float, Analysis::APIDumpAnalysis::DrawMeasurer::N_MATRIX_COMPONENTS> constant_f32vec;

        m_read_constants_func(m_projection_matrix_ptr->first_constant,
                              Analysis::APIDumpAnalysis::DrawMeasurer::N_MATRIX_CONSTANTS,
                              constant_f32vec.data() );

        result = Analysis::APIDumpAnalysis::DrawMeasurer::find_projection(*m_projection_matrix_ptr,
                                                                          constant_f32vec.data(),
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
        m_projection_matrix_ptr = m_shader_table.find_projection_matrix_ptr(in_arguments_ptr[1].get_ptr() );
    }
    else
    {
        /* The device is new, or about to be reset: it has no shader. */
        m_projection_matrix_ptr = nullptr;
    }
}
