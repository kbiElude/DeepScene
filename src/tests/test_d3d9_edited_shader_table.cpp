/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for D3D9EditedShaderTable and D3D9DrawShiftBinder: what is shifted by the shaders of a draw, and what the device is given. A device whose shaders the test sets, and
 * which keeps the shift, stands for the one of Direct3D 9.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/shader_bytecode_patcher.h"
#include "stereo/D3D9/d3d9_draw_shift_binder.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include <array>
#include <vector>

namespace
{
    constexpr uint32_t N_FRAME                  = 12;
    constexpr uint32_t POSITION_MATRIX_CONSTANT = 8;
    constexpr uint32_t SHIFT_REGISTER           = 255;

    const std::vector<uint32_t> ALWAYS_CODE_VEC          = {0xFFFE0200u, 1, 0x0000FFFFu};
    const std::vector<uint32_t> BY_PIXEL_SHADER_CODE_VEC = {0xFFFE0200u, 2, 0x0000FFFFu};
    const std::vector<uint32_t> FLAT_PIXEL_CODE_VEC      = {0xFFFF0200u, 3, 0x0000FFFFu};
    const std::vector<uint32_t> SCENE_PIXEL_CODE_VEC     = {0xFFFF0200u, 4, 0x0000FFFFu};
    const std::vector<uint32_t> UNLISTED_CODE_VEC        = {0xFFFE0200u, 5, 0x0000FFFFu};

    /* A COM object that only counts its references. */
    struct FakeShader
    {
        void**        vtable_ptr   = nullptr; /* must be the first member */
        unsigned long n_references = 1;
    };

    struct FakeDevice
    {
        void**               vtable_ptr        = nullptr; /* must be the first member */
        uint32_t             n_constant_writes = 0;
        uint32_t             n_shader_queries  = 0;
        FakeShader*          pixel_shader_ptr  = nullptr;
        std::array<float, 4> shift_fp32vec4    = {};
        FakeShader*          vertex_shader_ptr = nullptr;
    };

    HRESULT __stdcall get_pixel_shader(FakeDevice*  in_device_ptr,
                                       FakeShader** out_shader_ptr_ptr)
    {
        *out_shader_ptr_ptr = in_device_ptr->pixel_shader_ptr;

        if (*out_shader_ptr_ptr != nullptr)
        {
            (*out_shader_ptr_ptr)->n_references++;
        }

        return 0;
    }

    HRESULT __stdcall get_vertex_shader(FakeDevice*  in_device_ptr,
                                        FakeShader** out_shader_ptr_ptr)
    {
        *out_shader_ptr_ptr = in_device_ptr->vertex_shader_ptr;

        in_device_ptr->n_shader_queries++;

        if (*out_shader_ptr_ptr != nullptr)
        {
            (*out_shader_ptr_ptr)->n_references++;
        }

        return 0;
    }

    unsigned long __stdcall release_shader(FakeShader* in_shader_ptr)
    {
        return --in_shader_ptr->n_references;
    }

    HRESULT __stdcall set_constants(FakeDevice*  in_device_ptr,
                                    UINT         in_start_register,
                                    const float* in_data_ptr,
                                    UINT         in_n_registers)
    {
        EXPECT_EQ(in_start_register,
                  SHIFT_REGISTER);
        EXPECT_EQ(in_n_registers,
                  1u);

        in_device_ptr->shift_fp32vec4 = {in_data_ptr[0], in_data_ptr[1], in_data_ptr[2], in_data_ptr[3]};

        in_device_ptr->n_constant_writes++;

        return 0;
    }

    class D3D9EditedShaderTableTest : public ::testing::Test
    {
    protected:
        D3D9EditedShaderTableTest()
            :m_binder(m_table)
        {
            m_device_vtable_array.fill(nullptr);
            m_shader_vtable_array.fill(nullptr);

            m_device_vtable_array.at(Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETPIXELSHADER)           = reinterpret_cast<void*>(&get_pixel_shader);
            m_device_vtable_array.at(Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVERTEXSHADER)          = reinterpret_cast<void*>(&get_vertex_shader);
            m_device_vtable_array.at(Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF) = reinterpret_cast<void*>(&set_constants);

            m_shader_vtable_array.at(Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DVERTEXSHADER9_RELEASE) = reinterpret_cast<void*>(&release_shader);

            m_device.vtable_ptr = m_device_vtable_array.data();

            for (auto* shader_ptr : {&m_always_shader, &m_by_pixel_shader, &m_flat_pixel_shader, &m_scene_pixel_shader, &m_unlisted_shader})
            {
                shader_ptr->vtable_ptr = m_shader_vtable_array.data();
            }
        }

        /* Gives the device the shift (1, 2) for a draw with the shaders. */
        bool bind(FakeShader* in_vertex_shader_ptr,
                  FakeShader* in_pixel_shader_ptr)
        {
            Stereo::Core::EyeShift eye_shift;

            eye_shift.x_offset       = 1.0f;
            eye_shift.x_offset_per_w = 2.0f;

            m_device.pixel_shader_ptr  = in_pixel_shader_ptr;
            m_device.vertex_shader_ptr = in_vertex_shader_ptr;

            m_binder.on_shaders_changed();

            return m_binder.bind(reinterpret_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(&m_device),
                                 eye_shift,
                                 m_correction,
                                 N_FRAME,
                                &m_error);
        }

        /* A recipe that lists the vertex shader ALWAYS_CODE_VEC and, if asked, BY_PIXEL_SHADER_CODE_VEC, and the shaders of the application. */
        void set_up(const bool& in_has_shader_by_pixel_shader)
        {
            Analysis::Recipe::EditedShader  always_shader;
            Analysis::Recipe::ShaderEditSet edit_set;

            always_shader.code_hash = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(ALWAYS_CODE_VEC);

            edit_set.eye_shift_binding.index = SHIFT_REGISTER;
            edit_set.is_enabled              = true;
            edit_set.shader_vec              = {always_shader};

            edit_set.position_matrix_map[always_shader.code_hash].first_constant = POSITION_MATRIX_CONSTANT;

            if (in_has_shader_by_pixel_shader)
            {
                Analysis::Recipe::EditedShader by_pixel_shader;
                const uint64_t                 flat_hash       = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(FLAT_PIXEL_CODE_VEC);
                const uint64_t                 scene_hash      = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(SCENE_PIXEL_CODE_VEC);

                by_pixel_shader.code_hash              = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(BY_PIXEL_SHADER_CODE_VEC);
                by_pixel_shader.pixel_alignment_mode   = Analysis::Recipe::PixelAlignmentMode::UNSHIFTED_DRAWS;
                by_pixel_shader.pixel_shader_shift_map = {{flat_hash, false}, {scene_hash, true}};
                by_pixel_shader.shift_mode             = Analysis::Recipe::ShaderShiftMode::BY_PIXEL_SHADER;

                edit_set.shader_vec.push_back(by_pixel_shader);
            }

            m_table.set_edit_set     (edit_set);
            m_table.add_pixel_shader (&m_flat_pixel_shader,
                                      FLAT_PIXEL_CODE_VEC);
            m_table.add_pixel_shader (&m_scene_pixel_shader,
                                      SCENE_PIXEL_CODE_VEC);
            m_table.add_vertex_shader(&m_always_shader,
                                      ALWAYS_CODE_VEC);

            if (in_has_shader_by_pixel_shader)
            {
                m_table.add_vertex_shader(&m_by_pixel_shader,
                                          BY_PIXEL_SHADER_CODE_VEC);
            }
        }

        FakeShader                          m_always_shader;
        FakeShader                          m_by_pixel_shader;
        Stereo::Core::HalfPixelCorrection   m_correction;
        FakeDevice                          m_device;
        std::array<void*, 119>              m_device_vtable_array;
        std::string                         m_error;
        FakeShader                          m_flat_pixel_shader;
        FakeShader                          m_scene_pixel_shader;
        std::array<void*, 5>                m_shader_vtable_array;
        Stereo::D3D9::D3D9EditedShaderTable m_table;
        FakeShader                          m_unlisted_shader;
        Stereo::D3D9::D3D9DrawShiftBinder   m_binder; /* declared after the table, which it reads */
    };
}

TEST_F(D3D9EditedShaderTableTest, ThePixelShaderSaysWhetherADrawIsShiftedWhereTheRecipeAsksForIt)
{
    set_up(true /* in_has_shader_by_pixel_shader */);

    ASSERT_TRUE(bind(&m_by_pixel_shader,
                     &m_scene_pixel_shader) ) << m_error;
    EXPECT_EQ  (m_device.shift_fp32vec4.at(0),
                1.0f);
    EXPECT_EQ  (m_device.shift_fp32vec4.at(1),
                2.0f);

    ASSERT_TRUE(bind(&m_by_pixel_shader,
                     &m_flat_pixel_shader) ) << m_error;
    EXPECT_EQ  (m_device.shift_fp32vec4.at(0),
                0.0f);
    EXPECT_EQ  (m_device.shift_fp32vec4.at(1),
                0.0f);

    /* What the device hands out is given back. */
    EXPECT_EQ(m_by_pixel_shader.n_references,
              1u);
    EXPECT_EQ(m_flat_pixel_shader.n_references,
              1u);
    EXPECT_EQ(m_scene_pixel_shader.n_references,
              1u);
}

TEST_F(D3D9EditedShaderTableTest, AShaderThatAlignsItsUnshiftedDrawsGetsTheCorrectionOnlyForThose)
{
    m_correction.x = 0.25f;
    m_correction.y = 0.5f;

    set_up(true /* in_has_shader_by_pixel_shader */);

    ASSERT_TRUE(bind(&m_by_pixel_shader,
                     &m_scene_pixel_shader) ) << m_error;
    EXPECT_EQ  (m_device.shift_fp32vec4,
                (std::array<float, 4>{1.0f, 2.0f, 0.0f, 0.0f}) );

    ASSERT_TRUE(bind(&m_by_pixel_shader,
                     &m_flat_pixel_shader) ) << m_error;
    EXPECT_EQ  (m_device.shift_fp32vec4,
                (std::array<float, 4>{0.0f, 0.0f, 0.25f, 0.5f}) );

    /* What a shader without such draws makes of the correction is its own matter. */
    ASSERT_TRUE(bind(&m_always_shader,
                     nullptr) ) << m_error;
    EXPECT_EQ  (m_device.shift_fp32vec4,
                (std::array<float, 4>{1.0f, 2.0f, 0.25f, 0.5f}) );
}

TEST_F(D3D9EditedShaderTableTest, APixelShaderThatTheRecipeDoesNotListIsRefusedWhereTheShiftDependsOnIt)
{
    set_up(true /* in_has_shader_by_pixel_shader */);

    EXPECT_FALSE(bind(&m_by_pixel_shader,
                      nullptr) );
    EXPECT_NE   (m_error.find("A draw of frame 12 uses the vertex shader"),
                 std::string::npos) << m_error;
    EXPECT_NE   (m_error.find("not in the pixel_shaders list"),
                 std::string::npos) << m_error;
}

TEST_F(D3D9EditedShaderTableTest, AVertexShaderThatTheRecipeDoesNotListIsRefusedOnlyWhenItDraws)
{
    set_up(false /* in_has_shader_by_pixel_shader */);

    m_table.add_vertex_shader(&m_unlisted_shader,
                              UNLISTED_CODE_VEC);

    EXPECT_TRUE (bind(&m_always_shader,
                      nullptr) ) << m_error;
    EXPECT_FALSE(bind(&m_unlisted_shader,
                      nullptr) );
    EXPECT_NE   (m_error.find("not in the shader_edits list"),
                 std::string::npos) << m_error;
}

TEST_F(D3D9EditedShaderTableTest, ARecipeWithAListOfPixelShadersIsRefusedAtTheFirstDraw)
{
    Analysis::Recipe::ShaderEditSet edit_set;

    edit_set.is_enabled       = true;
    edit_set.pixel_shader_vec = {Analysis::Recipe::EditedPixelShader()};

    m_table.set_edit_set(edit_set);

    EXPECT_FALSE(bind(&m_always_shader,
                      nullptr) );
    EXPECT_NE   (m_error.find("shader_edits.pixel_shaders"),
                 std::string::npos) << m_error;
}

TEST_F(D3D9EditedShaderTableTest, TheDeviceIsNotAskedForItsShadersWhileEveryDrawIsShifted)
{
    set_up(false /* in_has_shader_by_pixel_shader */);

    ASSERT_TRUE(bind(&m_always_shader,
                     nullptr) ) << m_error;

    EXPECT_FALSE(m_table.needs_shaders_of_draws() );
    EXPECT_EQ   (m_device.n_shader_queries,
                 0u);
    EXPECT_EQ   (m_device.shift_fp32vec4.at(0),
                 1.0f);
}

TEST_F(D3D9EditedShaderTableTest, TheShiftIsWrittenAgainOnlyAfterTheStateWasReplaced)
{
    set_up(false /* in_has_shader_by_pixel_shader */);

    ASSERT_TRUE(bind(&m_always_shader,
                     nullptr) ) << m_error;
    ASSERT_TRUE(bind(&m_always_shader,
                     nullptr) ) << m_error;
    EXPECT_EQ  (m_device.n_constant_writes,
                1u);

    m_binder.on_state_replaced();

    ASSERT_TRUE(bind(&m_always_shader,
                     nullptr) ) << m_error;
    EXPECT_EQ  (m_device.n_constant_writes,
                2u);
}

TEST_F(D3D9EditedShaderTableTest, AShaderThatTheRecipeDoesNotListKeepsItsCode)
{
    std::vector<uint32_t> code_vec;

    set_up(false /* in_has_shader_by_pixel_shader */);

    ASSERT_TRUE(m_table.edit_vertex_shader(UNLISTED_CODE_VEC,
                                          &code_vec,
                                          &m_error) ) << m_error;
    EXPECT_EQ  (code_vec,
                UNLISTED_CODE_VEC);
}

TEST_F(D3D9EditedShaderTableTest, ThePositionMatrixIsKnownForTheShadersThatTheRecipeSaysItFor)
{
    set_up(true /* in_has_shader_by_pixel_shader */);

    const auto* const position_matrix_ptr = m_table.find_projection_matrix_ptr(&m_always_shader);

    ASSERT_NE(position_matrix_ptr,
              nullptr);
    EXPECT_EQ(position_matrix_ptr->first_constant,
              POSITION_MATRIX_CONSTANT);

    for (const auto* shader_ptr : {&m_by_pixel_shader, &m_unlisted_shader, static_cast<FakeShader*>(nullptr)})
    {
        EXPECT_EQ(m_table.find_projection_matrix_ptr(shader_ptr),
                  nullptr);
    }
}
