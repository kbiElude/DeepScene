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
    :m_has_edited_pixel_shader   (false),
     m_has_shift_by_pixel_shader (false),
     m_has_unlisted_vertex_shader(false)
{
    /* Stub */
}

void Stereo::D3D9::D3D9EditedShaderTable::add_pixel_shader(const void*                  in_shader_ptr,
                                                           const std::vector<uint32_t>& in_code_word_vec)
{
    CreatedPixelShader created_shader;

    created_shader.code_hash         = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash     (in_code_word_vec);
    created_shader.listed_shader_ptr = Analysis::Recipe::ShaderBytecodePatcher::find_pixel_shader_ptr(m_edit_set,
                                                                                                       created_shader.code_hash);

    m_pixel_shader_map[in_shader_ptr] = created_shader;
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

bool Stereo::D3D9::D3D9EditedShaderTable::apply_edits(const char*                                      in_kind_name,
                                                      const uint64_t&                                  in_code_hash,
                                                      const std::vector<uint32_t>&                     in_code_word_vec,
                                                      const std::vector<Analysis::Recipe::ShaderEdit>& in_edit_vec,
                                                      std::vector<uint32_t>*                           out_code_word_vec_ptr,
                                                      std::string*                                     out_error_ptr)
{
    std::string patch_error;
    const bool  result     = Analysis::Recipe::ShaderBytecodePatcher::patch(in_code_word_vec,
                                                                            in_edit_vec,
                                                                            out_code_word_vec_ptr,
                                                                           &patch_error);

    if (result == false)
    {
        *out_error_ptr = "The "                       +
                         std::string(in_kind_name)    +
                         " shader "                   +
                         get_hash_text(in_code_hash)  +
                         " cannot be changed: "       +
                         patch_error;
    }

    return result;
}

bool Stereo::D3D9::D3D9EditedShaderTable::check_constant_write(const uint32_t& in_start_register,
                                                               const uint32_t& in_n_registers,
                                                               const uint32_t& in_n_frame,
                                                               std::string*    out_error_ptr) const
{
    const uint32_t shift_register = get_shift_register();

    return check_shift_kept("vertex", /* in_kind_name */
                            shift_register,
                            in_start_register,
                            in_n_registers,
                            in_n_frame,
                            out_error_ptr);
}

bool Stereo::D3D9::D3D9EditedShaderTable::check_pixel_constant_write(const uint32_t& in_start_register,
                                                                     const uint32_t& in_n_registers,
                                                                     const uint32_t& in_n_frame,
                                                                     std::string*    out_error_ptr) const
{
    bool           result         = true;
    const uint32_t shift_register = get_pixel_shift_register();

    if (m_has_edited_pixel_shader)
    {
        result = check_shift_kept("pixel", /* in_kind_name */
                                  shift_register,
                                  in_start_register,
                                  in_n_registers,
                                  in_n_frame,
                                  out_error_ptr);
    }

    return result;
}

bool Stereo::D3D9::D3D9EditedShaderTable::check_shift_kept(const char*     in_kind_name,
                                                           const uint32_t& in_shift_register,
                                                           const uint32_t& in_start_register,
                                                           const uint32_t& in_n_registers,
                                                           const uint32_t& in_n_frame,
                                                           std::string*    out_error_ptr)
{
    const bool is_shift_written = (in_shift_register                     >= in_start_register &&
                                   in_shift_register - in_start_register <  in_n_registers);

    if (is_shift_written)
    {
        *out_error_ptr = "The application writes the "                                     +
                         std::string(in_kind_name)                                         +
                         " shader constant c"                                              +
                         std::to_string(in_shift_register)                                 +
                         " in frame "                                                      +
                         std::to_string(in_n_frame)                                        +
                         ". The recipe needs a register that the application does not use.";
    }

    return (is_shift_written == false);
}

void Stereo::D3D9::D3D9EditedShaderTable::clear()
{
    m_has_unlisted_vertex_shader = false;

    m_pixel_shader_map.clear ();
    m_vertex_shader_map.clear();
}

bool Stereo::D3D9::D3D9EditedShaderTable::decide_treatment(const void*     in_vertex_shader_ptr,
                                                           const void*     in_pixel_shader_ptr,
                                                           const uint32_t& in_n_frame,
                                                           DrawTreatment*  out_treatment_ptr,
                                                           std::string*    out_error_ptr) const
{
    uint64_t   pixel_shader_hash      = 0;
    const auto pixel_shader_iterator  = m_pixel_shader_map.find(in_pixel_shader_ptr);
    bool       result                 = false;
    const auto vertex_shader_iterator = m_vertex_shader_map.find(in_vertex_shader_ptr);

    *out_treatment_ptr = DrawTreatment();

    if (pixel_shader_iterator != m_pixel_shader_map.end() )
    {
        pixel_shader_hash = pixel_shader_iterator->second.code_hash;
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

bool Stereo::D3D9::D3D9EditedShaderTable::edit_pixel_shader(const std::vector<uint32_t>& in_code_word_vec,
                                                            std::vector<uint32_t>*       out_code_word_vec_ptr,
                                                            std::string*                 out_error_ptr) const
{
    const uint64_t    code_hash  = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash    (in_code_word_vec);
    bool              result     = true;
    const auto* const shader_ptr = Analysis::Recipe::ShaderBytecodePatcher::find_pixel_shader_ptr(m_edit_set,
                                                                                                  code_hash);

    if (shader_ptr == nullptr)
    {
        *out_code_word_vec_ptr = in_code_word_vec;
    }
    else
    {
        result = apply_edits("pixel", /* in_kind_name */
                             code_hash,
                             in_code_word_vec,
                             shader_ptr->edit_vec,
                             out_code_word_vec_ptr,
                             out_error_ptr);
    }

    return result;
}

bool Stereo::D3D9::D3D9EditedShaderTable::edit_vertex_shader(const std::vector<uint32_t>& in_code_word_vec,
                                                             std::vector<uint32_t>*       out_code_word_vec_ptr,
                                                             std::string*                 out_error_ptr) const
{
    const uint64_t    code_hash  = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(in_code_word_vec);
    bool              result     = true;
    const auto* const shader_ptr = Analysis::Recipe::ShaderBytecodePatcher::find_shader_ptr  (m_edit_set,
                                                                                              code_hash);

    if (shader_ptr == nullptr)
    {
        *out_code_word_vec_ptr = in_code_word_vec;
    }
    else
    {
        result = apply_edits("vertex", /* in_kind_name */
                             code_hash,
                             in_code_word_vec,
                             shader_ptr->edit_vec,
                             out_code_word_vec_ptr,
                             out_error_ptr);
    }

    return result;
}

const Analysis::Recipe::EditedShader* Stereo::D3D9::D3D9EditedShaderTable::find_edited_vertex_shader_ptr(const void* in_vertex_shader_ptr) const
{
    const Analysis::Recipe::EditedShader* result_ptr      = nullptr;
    const auto                            shader_iterator = m_vertex_shader_map.find(in_vertex_shader_ptr);

    if (shader_iterator != m_vertex_shader_map.end() )
    {
        result_ptr = shader_iterator->second.edited_shader_ptr;
    }

    return result_ptr;
}

bool Stereo::D3D9::D3D9EditedShaderTable::find_listed_pixel_shader(const void*                                 in_pixel_shader_ptr,
                                                                   const uint32_t&                             in_n_frame,
                                                                   const Analysis::Recipe::EditedPixelShader** out_shader_ptr_ptr,
                                                                   std::string*                                out_error_ptr) const
{
    const auto shader_iterator = m_pixel_shader_map.find(in_pixel_shader_ptr);

    *out_shader_ptr_ptr = nullptr;

    if (shader_iterator == m_pixel_shader_map.end() )
    {
        *out_error_ptr = "A draw of frame "                                                                                                         +
                         std::to_string(in_n_frame)                                                                                                 +
                         " uses no pixel shader, and the recipe says by the pixel shader which draws are made for each eye.";
    }
    else
    if (shader_iterator->second.listed_shader_ptr == nullptr)
    {
        *out_error_ptr = "A draw of frame "                                                   +
                         std::to_string(in_n_frame)                                           +
                         " uses the pixel shader "                                            +
                         get_hash_text(shader_iterator->second.code_hash)                     +
                         ", which is not in the shader_edits.pixel_shaders list of the recipe.";
    }
    else
    {
        *out_shader_ptr_ptr = shader_iterator->second.listed_shader_ptr;
    }

    return (*out_shader_ptr_ptr != nullptr);
}

const Analysis::APIDumpAnalysis::ShaderPositionMatrix* Stereo::D3D9::D3D9EditedShaderTable::find_projection_matrix_ptr(const void* in_vertex_shader_ptr) const
{
    const Analysis::APIDumpAnalysis::ShaderPositionMatrix* result_ptr      = nullptr;
    const auto                                             shader_iterator = m_vertex_shader_map.find(in_vertex_shader_ptr);

    if (shader_iterator != m_vertex_shader_map.end() )
    {
        for (const auto* matrix_map_ptr : {&m_edit_set.position_matrix_map, &m_edit_set.camera_matrix_map})
        {
            const auto matrix_iterator = matrix_map_ptr->find(shader_iterator->second.code_hash);

            if (matrix_iterator != matrix_map_ptr->end() )
            {
                result_ptr = &matrix_iterator->second;

                break;
            }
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

uint32_t Stereo::D3D9::D3D9EditedShaderTable::get_pixel_shift_register() const
{
    return m_edit_set.pixel_eye_shift_binding.index;
}

uint32_t Stereo::D3D9::D3D9EditedShaderTable::get_shift_register() const
{
    return m_edit_set.eye_shift_binding.index;
}

bool Stereo::D3D9::D3D9EditedShaderTable::has_pixel_shader_list() const
{
    return (m_edit_set.pixel_shader_vec.empty() == false);
}

bool Stereo::D3D9::D3D9EditedShaderTable::needs_shaders_of_draws() const
{
    return (m_has_shift_by_pixel_shader  ||
            m_has_unlisted_vertex_shader);
}

void Stereo::D3D9::D3D9EditedShaderTable::set_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set)
{
    m_edit_set                  = in_edit_set;
    m_has_edited_pixel_shader   = false;
    m_has_shift_by_pixel_shader = false;

    for (const auto& pixel_shader : m_edit_set.pixel_shader_vec)
    {
        m_has_edited_pixel_shader |= (pixel_shader.edit_vec.empty() == false);
    }

    for (const auto& shader : m_edit_set.shader_vec)
    {
        m_has_shift_by_pixel_shader |= (shader.shift_mode == Analysis::Recipe::ShaderShiftMode::BY_PIXEL_SHADER);
    }

    /* They point to the shaders of the section that is gone. */
    clear();
}
