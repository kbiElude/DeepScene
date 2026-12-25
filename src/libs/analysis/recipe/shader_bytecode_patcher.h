/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Applies the edits of a recipe to the code of a shader. It knows nothing about shaders: code is a list of 32-bit words, and the edits say where to put which.
 */
#ifndef RECIPE_SHADER_BYTECODE_PATCHER_H
#define RECIPE_SHADER_BYTECODE_PATCHER_H

#include "analysis/recipe/types.h"
#include <stdint.h>
#include <string>
#include <vector>

namespace Analysis
{
    namespace Recipe
    {
        class ShaderBytecodePatcher
        {
        public:
            /* The hash that names a shader in a recipe, made from the whole code as the application gives it to the API. */
            static uint64_t compute_code_hash(const std::vector<uint32_t>& in_code_word_vec);

            /* The pixel shader of the section that has the hash; nullptr if none does. */
            static const EditedPixelShader* find_pixel_shader_ptr(const ShaderEditSet& in_edit_set,
                                                                  const uint64_t&      in_code_hash);

            /* The vertex shader of the section that has the hash; nullptr if none does. */
            static const EditedShader* find_shader_ptr(const ShaderEditSet& in_edit_set,
                                                       const uint64_t&      in_code_hash);

            /* Applies the edits, which must be in the order that a recipe has them in (see EditedShader). Returns false, with the reason in the error, if the
             * code is not what the edits expect; the output is not valid then. The output must not be the input.
             */
            static bool patch(const std::vector<uint32_t>&   in_code_word_vec,
                              const std::vector<ShaderEdit>& in_edit_vec,
                              std::vector<uint32_t>*         out_code_word_vec_ptr,
                              std::string*                   out_error_ptr);
        };
    }
}

#endif /* RECIPE_SHADER_BYTECODE_PATCHER_H */
