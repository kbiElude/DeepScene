/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/recipe/shader_recipe_checker.h"

bool Analysis::Recipe::ShaderRecipeChecker::check(const Recipe& in_recipe,
                                                  std::string*  out_error_ptr)
{
    bool result = check_draws(in_recipe,
                              out_error_ptr);

    if (result)
    {
        result = check_scenes(in_recipe.comfort,
                              out_error_ptr);
    }

    return result;
}

bool Analysis::Recipe::ShaderRecipeChecker::check_draws(const Recipe& in_recipe,
                                                        std::string*  out_error_ptr)
{
    const bool names_affected   = has_draws(in_recipe.affected);
    const bool names_pushed     = has_draws(in_recipe.pushed);
    const bool names_skipped    = has_draws(in_recipe.skipped);
    const bool names_unaffected = has_draws(in_recipe.unaffected);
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
        *out_error_ptr = "The recipe has rules or lists of draws, which the analysis by shaders (live_analysis, or shader_edits.pixel_shaders) cannot tell apart";
    }

    return result;
}

bool Analysis::Recipe::ShaderRecipeChecker::check_scenes(const Comfort& in_comfort,
                                                         std::string*   out_error_ptr)
{
    bool names_shapes = false;

    for (const auto& scene_comfort : in_comfort.scene_override_vec)
    {
        if (scene_comfort.is_depth_unwritten  == false &&
            scene_comfort.nothing_nearer_than == 0.0f)
        {
            names_shapes = true;
        }
    }

    const bool result = (in_comfort.camera_attached_depth == 0.0f &&
                         in_comfort.measures_depth        == true &&
                         names_shapes                     == false);

    if (result == false)
    {
        *out_error_ptr = "The analysis by shaders (live_analysis, or shader_edits.pixel_shaders) does not know the shapes of scenes: the recipe needs comfort.measure_depth, and can have "
                         "neither settings for scenes that are named by a shape nor draws that are attached to the camera";
    }

    return result;
}

bool Analysis::Recipe::ShaderRecipeChecker::has_draws(const DrawSelector& in_selector)
{
    return (in_selector.cover_key_vec.empty     () == false ||
            in_selector.draw_key_vec.empty      () == false ||
            in_selector.part_cover_key_vec.empty() == false ||
            in_selector.pass_draw_vec.empty     () == false ||
            in_selector.pass_key_vec.empty      () == false);
}
