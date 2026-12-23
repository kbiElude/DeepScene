/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_SHADER_DRAW_ANALYZER_H
#define STEREO_CONVERTERDLL_D3D9_SHADER_DRAW_ANALYZER_H

#include "i_live_draw_analyzer.h"

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The analysis for a recipe whose shader edits say all there is to say (LiveAnalysisKind::SHADERS): every draw belongs to the scene, and its shaders decide whether it is
         * shifted (see Stereo::D3D9::D3D9DrawShiftBinder). It follows no calls, so it is fast.
         */
        class D3D9ShaderDrawAnalyzer : public ILiveDrawAnalyzer
        {
        public:
            /* Returns false, with the reason in the error, if the recipe says things about draws that this analysis cannot tell apart. */
            static bool check_recipe(const Analysis::Recipe::Recipe& in_recipe,
                                     std::string*                    out_error_ptr);

            bool classify_draw(Analysis::Recipe::DrawClass* out_draw_class_ptr,
                               std::string*                 out_error_ptr) override;

            bool is_followed(const APIInterceptor::APIFunction& in_function) const override;

            void on_call(const APIInterceptor::APIFunction&         in_function,
                         const uint32_t&                            in_n_arguments,
                         const APIInterceptor::APIFunctionArgument* in_arguments_ptr) override;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_SHADER_DRAW_ANALYZER_H */
