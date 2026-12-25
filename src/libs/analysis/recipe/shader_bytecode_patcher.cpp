/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/recipe/shader_bytecode_patcher.h"

#include "utils/hashing/stable_hasher.h"
#include <algorithm>

uint64_t Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(const std::vector<uint32_t>& in_code_word_vec)
{
    const size_t code_n_bytes = in_code_word_vec.size() * sizeof(uint32_t);

    return Utils::Hashing::StableHasher::hash_bytes(in_code_word_vec.data(),
                                                    code_n_bytes);
}

const Analysis::Recipe::EditedPixelShader* Analysis::Recipe::ShaderBytecodePatcher::find_pixel_shader_ptr(const ShaderEditSet& in_edit_set,
                                                                                                          const uint64_t&      in_code_hash)
{
    const EditedPixelShader* result_ptr = nullptr;

    for (const auto& pixel_shader : in_edit_set.pixel_shader_vec)
    {
        if (pixel_shader.code_hash == in_code_hash)
        {
            result_ptr = &pixel_shader;

            break;
        }
    }

    return result_ptr;
}

const Analysis::Recipe::EditedShader* Analysis::Recipe::ShaderBytecodePatcher::find_shader_ptr(const ShaderEditSet& in_edit_set,
                                                                                               const uint64_t&      in_code_hash)
{
    const EditedShader* result_ptr = nullptr;

    for (const auto& shader : in_edit_set.shader_vec)
    {
        if (shader.code_hash == in_code_hash)
        {
            result_ptr = &shader;

            break;
        }
    }

    return result_ptr;
}

bool Analysis::Recipe::ShaderBytecodePatcher::patch(const std::vector<uint32_t>&   in_code_word_vec,
                                                    const std::vector<ShaderEdit>& in_edit_vec,
                                                    std::vector<uint32_t>*         out_code_word_vec_ptr,
                                                    std::string*                   out_error_ptr)
{
    const size_t n_code_words   = in_code_word_vec.size();
    size_t       n_copied_words = 0; /* words of the input that are in the output, or were replaced */
    bool         result         = false;

    out_code_word_vec_ptr->clear();

    for (const auto& edit : in_edit_vec)
    {
        const size_t      n_replaced_words = edit.expected_word_vec.size();
        const std::string position_text    = std::to_string(edit.position);

        if (edit.position < n_copied_words)
        {
            *out_error_ptr = "The edit at word "                                    +
                             position_text                                          +
                             " starts before the end of the edit that comes first";

            goto end;
        }

        if (edit.position + n_replaced_words > n_code_words)
        {
            *out_error_ptr = "The edit at word "            +
                             position_text                  +
                             " is past the end of code of " +
                             std::to_string(n_code_words)   +
                             " words";

            goto end;
        }

        {
            const auto edit_iterator = in_code_word_vec.begin() + edit.position;
            const bool is_expected   = std::equal(edit.expected_word_vec.begin(),
                                                  edit.expected_word_vec.end  (),
                                                  edit_iterator);

            if (is_expected == false)
            {
                *out_error_ptr = "The code does not have the words that the edit at word " +
                                 position_text                                             +
                                 " expects";

                goto end;
            }

            out_code_word_vec_ptr->insert(out_code_word_vec_ptr->end(),
                                          in_code_word_vec.begin() + n_copied_words,
                                          edit_iterator);
            out_code_word_vec_ptr->insert(out_code_word_vec_ptr->end(),
                                          edit.word_vec.begin       (),
                                          edit.word_vec.end         () );
        }

        n_copied_words = edit.position + n_replaced_words;
    }

    out_code_word_vec_ptr->insert(out_code_word_vec_ptr->end(),
                                  in_code_word_vec.begin() + n_copied_words,
                                  in_code_word_vec.end    () );

    result = true;

end:
    return result;
}
