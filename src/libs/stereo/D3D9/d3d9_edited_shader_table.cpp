/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_edited_shader_table.h"

#include "analysis/recipe/draw_shift_decider.h"
#include "analysis/recipe/shader_bytecode_patcher.h"
#include <cinttypes>
#include <cstdio>

Stereo::D3D9::D3D9EditedShaderTable::D3D9EditedShaderTable()
    :m_has_shift_by_pixel_shader (false),
     m_has_unlisted_vertex_shader(false)
{
    /* Stub */
}

void Stereo::D3D9::D3D9EditedShaderTable::add_pixel_shader(const void*                  in_shader_ptr,
                                                           const std::vector<uint32_t>& in_code_word_vec)
{
    m_pixel_shader_hash_map[in_shader_ptr] = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(in_code_word_vec);
}

void Stereo::D3D9::D3D9EditedShaderTable::add_vertex_shader(const void*                  in_shader_ptr,
                                                            const std::vector<uint32_t>& in_code_word_vec)
{
    CreatedVertexShader created_shader;

    created_shader.code_hash         = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(in_code_word_vec);
    created_shader.edited_shader_ptr = Analysis::Recipe::ShaderBytecodePatcher::find_shader_ptr  (m_edit_set,
                                                                                                  created_shader.code_hash);

    m_has_unlisted_vertex_shader       = (m_has_unlisted_vertex_shader ||
                                          created_shader.edited_shader_ptr == nullptr);
    m_vertex_shader_map[in_shader_ptr] = created_shader;
}

bool Stereo::D3D9::D3D9EditedShaderTable::check_constant_write(const uint32_t& in_start_register,
                                                               const uint32_t& in_n_registers,
                                                               const uint32_t& in_n_frame,
                                                               std::string*    out_error_ptr) const
{
    const uint32_t shift_register   = get_shift_register();
    const bool     is_shift_written = (shift_register                     >= in_start_register &&
                                       shift_register - in_start_register <  in_n_registers);

    if (is_shift_written)
    {
        *out_error_ptr = "The application writes the vertex shader constant c"             +
                         std::to_string(shift_register)                                    +
                         " in frame "                                                      +
                         std::to_string(in_n_frame)                                        +
                         ". The recipe needs a register that the application does not use.";
    }

    return (is_shift_written == false);
}

void Stereo::D3D9::D3D9EditedShaderTable::clear()
{
    m_has_unlisted_vertex_shader = false;

    m_pixel_shader_hash_map.clear();
    m_vertex_shader_map.clear    ();
}

bool Stereo::D3D9::D3D9EditedShaderTable::decide_treatment(const void*     in_vertex_shader_ptr,
                                                           const void*     in_pixel_shader_ptr,
                                                           const uint32_t& in_n_frame,
                                                           DrawTreatment*  out_treatment_ptr,
                                                           std::string*    out_error_ptr) const
{
    uint64_t   pixel_shader_hash      = 0;
    const auto pixel_shader_iterator  = m_pixel_shader_hash_map.find(in_pixel_shader_ptr);
    bool       result                 = false;
    const auto vertex_shader_iterator = m_vertex_shader_map.find    (in_vertex_shader_ptr);

    *out_treatment_ptr = DrawTreatment();

    if (m_edit_set.pixel_shader_vec.empty() == false)
    {
        *out_error_ptr = "The recipe says with the list shader_edits.pixel_shaders which draws are made for each eye. Neither the replay nor the converter can do that.";

        goto end;
    }

    if (pixel_shader_iterator != m_pixel_shader_hash_map.end() )
    {
        pixel_shader_hash = pixel_shader_iterator->second;
    }

    if (vertex_shader_iterator != m_vertex_shader_map.end() )
    {
        const CreatedVertexShader& vertex_shader    = vertex_shader_iterator->second;
        const std::string          vertex_hash_text = get_hash_text(vertex_shader.code_hash);

        if (vertex_shader.edited_shader_ptr == nullptr)
        {
            *out_error_ptr = "A draw of frame "                                       +
                             std::to_string(in_n_frame)                               +
                             " uses the vertex shader "                               +
                             vertex_hash_text                                         +
                             ", which is not in the shader_edits list of the recipe.";

            goto end;
        }

        if (Analysis::Recipe::DrawShiftDecider::decide(*vertex_shader.edited_shader_ptr,
                                                       pixel_shader_hash,
                                                      &out_treatment_ptr->is_shifted) == false)
        {
            *out_error_ptr = "A draw of frame "                                                     +
                             std::to_string(in_n_frame)                                             +
                             " uses the vertex shader "                                             +
                             vertex_hash_text                                                       +
                             " with the pixel shader "                                              +
                             get_hash_text(pixel_shader_hash)                                       +
                             ", which is not in the pixel_shaders list of the shader in the recipe.";

            goto end;
        }

        if (vertex_shader.edited_shader_ptr->pixel_alignment_mode == Analysis::Recipe::PixelAlignmentMode::UNSHIFTED_DRAWS)
        {
            out_treatment_ptr->is_pixel_aligned = (out_treatment_ptr->is_shifted == false);
        }
    }

    result = true;

end:
    return result;
}

bool Stereo::D3D9::D3D9EditedShaderTable::edit_vertex_shader(const std::vector<uint32_t>& in_code_word_vec,
                                                             std::vector<uint32_t>*       out_code_word_vec_ptr,
                                                             std::string*                 out_error_ptr) const
{
    const uint64_t    code_hash  = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(in_code_word_vec);
    std::string       patch_error;
    bool              result     = true;
    const auto* const shader_ptr = Analysis::Recipe::ShaderBytecodePatcher::find_shader_ptr  (m_edit_set,
                                                                                              code_hash);

    if (shader_ptr == nullptr)
    {
        *out_code_word_vec_ptr = in_code_word_vec;
    }
    else
    {
        result = Analysis::Recipe::ShaderBytecodePatcher::patch(in_code_word_vec,
                                                                shader_ptr->edit_vec,
                                                                out_code_word_vec_ptr,
                                                               &patch_error);

        if (result == false)
        {
            *out_error_ptr = "The vertex shader "     +
                             get_hash_text(code_hash) +
                             " cannot be changed: "   +
                             patch_error;
        }
    }

    return result;
}

const Analysis::APIDumpAnalysis::ShaderPositionMatrix* Stereo::D3D9::D3D9EditedShaderTable::find_position_matrix_ptr(const void* in_vertex_shader_ptr) const
{
    const Analysis::APIDumpAnalysis::ShaderPositionMatrix* result_ptr      = nullptr;
    const auto                                             shader_iterator = m_vertex_shader_map.find(in_vertex_shader_ptr);

    if (shader_iterator != m_vertex_shader_map.end() )
    {
        const auto matrix_iterator = m_edit_set.position_matrix_map.find(shader_iterator->second.code_hash);

        if (matrix_iterator != m_edit_set.position_matrix_map.end() )
        {
            result_ptr = &matrix_iterator->second;
        }
    }

    return result_ptr;
}

std::string Stereo::D3D9::D3D9EditedShaderTable::get_hash_text(const uint64_t& in_hash)
{
    char text[sizeof("0x0123456789abcdef")];

    std::snprintf(text,
                  sizeof(text),
                  "0x%016" PRIx64,
                  in_hash);

    return text;
}

uint32_t Stereo::D3D9::D3D9EditedShaderTable::get_shift_register() const
{
    return m_edit_set.eye_shift_binding.index;
}

bool Stereo::D3D9::D3D9EditedShaderTable::needs_shaders_of_draws() const
{
    return (m_edit_set.pixel_shader_vec.empty() == false ||
            m_has_shift_by_pixel_shader                  ||
            m_has_unlisted_vertex_shader);
}

void Stereo::D3D9::D3D9EditedShaderTable::set_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set)
{
    m_edit_set                  = in_edit_set;
    m_has_shift_by_pixel_shader = false;

    for (const auto& shader : m_edit_set.shader_vec)
    {
        m_has_shift_by_pixel_shader |= (shader.shift_mode == Analysis::Recipe::ShaderShiftMode::BY_PIXEL_SHADER);
    }

    /* They point to the shaders of the section that is gone. */
    clear();
}
