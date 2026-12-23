/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_shader_draw_analyzer.h"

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
    const bool result           = (in_recipe.fixed_depth_draw_vec.empty() == true  &&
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

    return result;
}

bool Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::classify_draw(Analysis::Recipe::DrawClass* out_draw_class_ptr,
                                                                 std::string*                 out_error_ptr)
{
    (void) out_error_ptr;

    *out_draw_class_ptr = Analysis::Recipe::DrawClass::AFFECTED;

    return true;
}

bool Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::is_followed(const APIInterceptor::APIFunction& in_function) const
{
    (void) in_function;

    return false;
}

void Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::on_call(const APIInterceptor::APIFunction&         in_function,
                                                           const uint32_t&                            in_n_arguments,
                                                           const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    (void) in_arguments_ptr;
    (void) in_function;
    (void) in_n_arguments;
}
