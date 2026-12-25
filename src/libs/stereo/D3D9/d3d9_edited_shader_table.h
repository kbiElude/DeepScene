/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_EDITED_SHADER_TABLE_H
#define STEREO_D3D9_D3D9_EDITED_SHADER_TABLE_H

#include "analysis/recipe/types.h"
#include <stdint.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace Stereo
{
    namespace D3D9
    {
        /* Knows the shaders of an application and what the recipe says about them (see Analysis::Recipe::ShaderEditSet): it makes the changed code of a vertex shader, and
         * says what a draw with two shaders is given (see DrawTreatment). It calls no device, and does not say which draws are of the scene: that is for the caller.
         */
        class D3D9EditedShaderTable
        {
        public:
            /* What the vertex shader of a draw is given. */
            struct DrawTreatment
            {
                bool is_pixel_aligned = true; /* the HalfPixelCorrection; a shader that has no use for it does not read it */
                bool is_shifted       = true; /* the EyeShift                                                              */
            };

            D3D9EditedShaderTable();

            /* To be called for each shader that the application creates, with the code that it gave. A new shader can be at the address of one that is gone. */
            void add_pixel_shader (const void*                  in_shader_ptr,
                                   const std::vector<uint32_t>& in_code_word_vec);
            void add_vertex_shader(const void*                  in_shader_ptr,
                                   const std::vector<uint32_t>& in_code_word_vec);

            /* Returns false, with the reason in the error, if the constants that the application is about to write include the one that the shift is in. */
            bool check_constant_write(const uint32_t& in_start_register,
                                      const uint32_t& in_n_registers,
                                      const uint32_t& in_n_frame,
                                      std::string*    out_error_ptr) const;

            /* Forgets the shaders, not what the recipe says. */
            void clear();

            /* What a draw with the shaders is given; a draw with a vertex shader that was not added is given everything. Returns false, with the reason in the error, if the recipe does
             * not list the vertex shader, or not the pixel shader where the shift depends on it, or if it has a list of pixel shaders, which nothing follows.
             */
            bool decide_treatment(const void*     in_vertex_shader_ptr,
                                  const void*     in_pixel_shader_ptr,
                                  const uint32_t& in_n_frame,
                                  DrawTreatment*  out_treatment_ptr,
                                  std::string*    out_error_ptr) const;

            /* The code to create a vertex shader with: changed as the recipe says, or as it is if the recipe does not list the shader (an application can create shaders that it never
             * draws with). Returns false, with the reason in the error, if the code is not what the edits expect.
             */
            bool edit_vertex_shader(const std::vector<uint32_t>& in_code_word_vec,
                                    std::vector<uint32_t>*       out_code_word_vec_ptr,
                                    std::string*                 out_error_ptr) const;

            /* Where the vertex shader finds the matrix that takes a position to clip space. nullptr if the recipe does not say, or if the shader was not added. */
            const Analysis::APIDumpAnalysis::ShaderPositionMatrix* find_position_matrix_ptr(const void* in_vertex_shader_ptr) const;

            /* The constant that the changed shaders read the shift from. */
            uint32_t get_shift_register() const;

            /* False while every draw is shifted, whatever its shaders are: the caller need not find them out then. */
            bool needs_shaders_of_draws() const;

            /* Forgets the shaders as well. */
            void set_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set);

        private:
            struct CreatedVertexShader
            {
                uint64_t                              code_hash         = 0;       /* of the code as the application gives it        */
                const Analysis::Recipe::EditedShader* edited_shader_ptr = nullptr; /* nullptr if the recipe does not list the shader */
            };

            /* The hash as a recipe has it. */
            static std::string get_hash_text(const uint64_t& in_hash);

            Analysis::Recipe::ShaderEditSet                      m_edit_set;
            bool                                                 m_has_shift_by_pixel_shader;
            bool                                                 m_has_unlisted_vertex_shader;
            std::unordered_map<const void*, uint64_t>            m_pixel_shader_hash_map; /* the hashes of the code, by shader */
            std::unordered_map<const void*, CreatedVertexShader> m_vertex_shader_map;     /* by shader                         */
        };
    }
}

#endif /* STEREO_D3D9_D3D9_EDITED_SHADER_TABLE_H */
