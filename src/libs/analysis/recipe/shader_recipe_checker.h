/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Says whether a recipe can be used where the draws of the application are known only by their shaders, because its calls are not analyzed: nothing can tell its passes, single
 * draws and scenes apart then.
 */
#ifndef RECIPE_SHADER_RECIPE_CHECKER_H
#define RECIPE_SHADER_RECIPE_CHECKER_H

#include "analysis/recipe/types.h"
#include <string>

namespace Analysis
{
    namespace Recipe
    {
        class ShaderRecipeChecker
        {
        public:
            /* Both of the following. */
            static bool check(const Recipe& in_recipe,
                              std::string*  out_error_ptr);

            /* Returns false, with the reason in the error, if the recipe is about certain matrices, passes or draws. */
            static bool check_draws(const Recipe& in_recipe,
                                    std::string*  out_error_ptr);

            /* Returns false, with the reason in the error, if the recipe is about certain scenes, or does not have the depth measured. */
            static bool check_scenes(const Comfort& in_comfort,
                                     std::string*   out_error_ptr);

        private:
            static bool has_draws(const DrawSelector& in_selector);
        };
    }
}

#endif /* RECIPE_SHADER_RECIPE_CHECKER_H */
