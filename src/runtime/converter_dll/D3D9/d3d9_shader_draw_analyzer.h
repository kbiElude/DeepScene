/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_SHADER_DRAW_ANALYZER_H
#define STEREO_CONVERTERDLL_D3D9_SHADER_DRAW_ANALYZER_H

#include "i_live_draw_analyzer.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include <functional>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The analysis for a recipe whose shader edits say all there is to say (LiveAnalysisKind::SHADERS): every draw belongs to the scene, and its shaders decide whether it is
         * shifted (see Stereo::D3D9::D3D9DrawShiftBinder). The matrix that a shader has, by the recipe, tells the projection. It follows only the calls that set a vertex shader, so it is fast. It
         * does not tell scenes apart, so the depth of the frames has to be measured.
         */
        class D3D9ShaderDrawAnalyzer : public ILiveDrawAnalyzer
        {
        public:
            /* Reads vertex shader constants of the device, four floats each. */
            typedef std::function<void(const uint32_t& in_first_constant, const uint32_t& in_n_constants, float* out_data_ptr)> ReadConstantsFunc;

            /* The table must outlive the analyzer. */
            D3D9ShaderDrawAnalyzer(const Stereo::D3D9::D3D9EditedShaderTable& in_shader_table,
                                   const ReadConstantsFunc&                   in_read_constants_func);

            /* Returns false, with the reason in the error, if the recipe says things about draws that this analysis cannot tell apart. */
            static bool check_recipe(const Analysis::Recipe::Recipe& in_recipe,
                                     std::string*                    out_error_ptr);

            bool classify_draw(Analysis::Recipe::DrawClass* out_draw_class_ptr,
                               std::string*                 out_error_ptr) override;

            bool find_projection(Analysis::APIDumpAnalysis::DrawProjection* out_projection_ptr) override;

            uint64_t get_scene_key() const override;

            bool is_followed(const APIInterceptor::APIFunction& in_function) const override;

            void on_call(const APIInterceptor::APIFunction&         in_function,
                         const uint32_t&                            in_n_arguments,
                         const APIInterceptor::APIFunctionArgument* in_arguments_ptr) override;

        private:
            const Analysis::APIDumpAnalysis::ShaderPositionMatrix* m_position_matrix_ptr; /* of the vertex shader that the device has; nullptr if it is not known */
            ReadConstantsFunc                                      m_read_constants_func;
            const Stereo::D3D9::D3D9EditedShaderTable&             m_shader_table;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_SHADER_DRAW_ANALYZER_H */
