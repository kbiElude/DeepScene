/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for ShaderRecipeChecker.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/shader_recipe_checker.h"
#include <string>

namespace
{
    std::string get_refusal(const Analysis::Recipe::Recipe& in_recipe)
    {
        std::string result;
        const bool  is_taken = Analysis::Recipe::ShaderRecipeChecker::check(in_recipe,
                                                                           &result);

        EXPECT_EQ(is_taken,
                  result.empty() );

        return result;
    }

    Analysis::Recipe::Recipe make_recipe()
    {
        Analysis::Recipe::Recipe result;

        result.comfort.measures_depth = true;

        return result;
    }
}

TEST(ShaderRecipeChecker, ARecipeThatTellsScenesApartIsRefused)
{
    auto attached_recipe   = make_recipe();
    auto scene_recipe      = make_recipe();
    auto unmeasured_recipe = make_recipe();

    attached_recipe.comfort.camera_attached_depth = 1.0f;
    unmeasured_recipe.comfort.measures_depth      = false;

    scene_recipe.comfort.scene_override_vec.resize(1);

    EXPECT_EQ(get_refusal(make_recipe() ),
              "");

    for (const auto* recipe_ptr : {&attached_recipe, &scene_recipe, &unmeasured_recipe})
    {
        EXPECT_NE(get_refusal(*recipe_ptr).find("comfort.measure_depth"),
                  std::string::npos);
    }

    /* A scene that is named by what is measured in it needs no shape. */
    scene_recipe.comfort.scene_override_vec.at(0).nothing_nearer_than = 100.0f;

    EXPECT_EQ(get_refusal(scene_recipe),
              "");
}

TEST(ShaderRecipeChecker, ARecipeAboutCertainDrawsIsRefused)
{
    auto draw_recipe = make_recipe();
    auto pass_recipe = make_recipe();
    auto rule_recipe = make_recipe();

    draw_recipe.pushed.draw_key_vec     = {1};
    pass_recipe.unaffected.pass_key_vec = {1};

    rule_recipe.rule_vec.resize(1);

    for (const auto* recipe_ptr : {&draw_recipe, &pass_recipe, &rule_recipe})
    {
        EXPECT_NE(get_refusal(*recipe_ptr).find("rules or lists of draws"),
                  std::string::npos);
    }
}
