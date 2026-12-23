/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for D3D9ShaderDrawAnalyzer: which recipes it takes, and where it finds the camera of a draw.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/shader_bytecode_patcher.h"
#include "D3D9/d3d9_shader_draw_analyzer.h"
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace
{
    constexpr uint32_t FIRST_CONSTANT = 8;
    constexpr float    X_SCALE        = 1.5f;

    const std::vector<uint32_t> LISTED_CODE_VEC   = {0xFFFE0200u, 1, 0x0000FFFFu};
    const std::vector<uint32_t> UNLISTED_CODE_VEC = {0xFFFE0200u, 2, 0x0000FFFFu};

    class D3D9ShaderDrawAnalyzerTest : public ::testing::Test
    {
    protected:
        D3D9ShaderDrawAnalyzerTest()
        {
            Analysis::Recipe::ShaderEditSet edit_set;
            Analysis::Recipe::EditedShader  shader;

            shader.code_hash = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(LISTED_CODE_VEC);

            edit_set.is_enabled = true;
            edit_set.shader_vec = {shader};

            edit_set.position_matrix_map[shader.code_hash].first_constant = FIRST_CONSTANT;

            m_table.set_edit_set     (edit_set);
            m_table.add_vertex_shader(&m_listed_shader,
                                      LISTED_CODE_VEC);
            m_table.add_vertex_shader(&m_unlisted_shader,
                                      UNLISTED_CODE_VEC);
        }

        static Analysis::Recipe::Recipe make_recipe()
        {
            Analysis::Recipe::Recipe result;

            result.comfort.measures_depth = true;

            return result;
        }

        static std::string get_refusal(const Analysis::Recipe::Recipe& in_recipe)
        {
            std::string result;
            const bool  is_taken = Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer::check_recipe(in_recipe,
                                                                                             &result);

            EXPECT_EQ(is_taken,
                      result.empty() );

            return result;
        }

        int                                 m_listed_shader   = 0; /* only the addresses count */
        Stereo::D3D9::D3D9EditedShaderTable m_table;
        int                                 m_unlisted_shader = 0;
    };
}

TEST_F(D3D9ShaderDrawAnalyzerTest, ARecipeThatTellsScenesApartIsRefused)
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
}

TEST_F(D3D9ShaderDrawAnalyzerTest, TheCameraComesFromTheConstantsOfTheShaderThatTheDeviceHas)
{
    uint32_t   n_reads             = 0;
    const auto read_constants_func = [&](const uint32_t& in_first_constant, const uint32_t& in_n_constants, float* out_data_ptr)
    {
        const std::array<float, 16> matrix_f32vec = {X_SCALE, 0.0f, 0.0f, 0.0f,
                                                     0.0f,    1.0f, 0.0f, 0.0f,
                                                     0.0f,    0.0f, 1.0f, -1.0f,
                                                     0.0f,    0.0f, 1.0f, 0.0f};

        EXPECT_EQ(in_first_constant,
                  FIRST_CONSTANT);
        ASSERT_EQ(in_n_constants,
                  4u);

        std::copy(matrix_f32vec.begin(),
                  matrix_f32vec.end  (),
                  out_data_ptr);

        ++n_reads;
    };

    Stereo::ConverterDLL::D3D9ShaderDrawAnalyzer analyzer       (m_table,
                                                                 read_constants_func);
    const auto                                   call_func       = [&](const APIInterceptor::APIFunction& in_function, const void* in_shader_ptr)
    {
        const std::array<APIInterceptor::APIFunctionArgument, 2> argument_array = {APIInterceptor::APIFunctionArgument::create_void_ptr(nullptr),
                                                                                   APIInterceptor::APIFunctionArgument::create_void_ptr(in_shader_ptr)};

        EXPECT_TRUE(analyzer.is_followed(in_function) );

        analyzer.on_call(in_function,
                         static_cast<uint32_t>(argument_array.size() ),
                         argument_array.data() );
    };
    Analysis::APIDumpAnalysis::DrawProjection    projection;

    EXPECT_FALSE(analyzer.find_projection(&projection) );

    call_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER,
             &m_listed_shader);

    EXPECT_TRUE(analyzer.find_projection(&projection) );
    EXPECT_NEAR(projection.x_scale,
                X_SCALE,
                1.0e-5f);

    call_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER,
             &m_unlisted_shader);

    EXPECT_FALSE(analyzer.find_projection(&projection) );

    /* A device that was reset has no shader. */
    call_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER,
             &m_listed_shader);
    call_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET,
              nullptr);

    EXPECT_FALSE(analyzer.find_projection(&projection) );
    EXPECT_EQ   (n_reads,
                 1u);
}
