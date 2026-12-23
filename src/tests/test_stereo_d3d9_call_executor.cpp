/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for StereoD3D9CallExecutor: what it refuses before a call gets to the device. There is no device in these tests, so a call that is let through fails for
 * another reason.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/shader_bytecode_patcher.h"
#include "map_chunk_source.h"
#include "stereo_d3d9_call_executor.h"
#include <cstring>

namespace
{
    constexpr uint32_t CODE_CHUNK_ID  = 7;
    constexpr uint32_t SHIFT_REGISTER = 255;

    /* vs_2_0; dcl_position v0; m4x4 oPos, v0, c0 */
    const std::vector<uint32_t> CODE_WORD_VEC =
    {
        0xFFFE0200u,
        0x0200001Fu, 0x80000000u, 0x900F0000u,
        0x03000014u, 0xC00F0000u, 0x90E40000u, 0xA0E40000u,
        0x0000FFFFu
    };

    class StereoD3D9CallExecutorTest : public ::testing::Test
    {
    protected:
        StereoD3D9CallExecutorTest()
            :m_executor(&m_remapper)
        {
            m_chunk_source.pointer_n_bytes = sizeof(void*);
        }

        /* Returns why the call failed; empty if it did not. */
        std::string execute(const Capture::APIDumpLoader::DumpedAPICall& in_call)
        {
            std::string result;

            m_executor.execute(in_call,
                               m_chunk_source,
                              &result);

            return result;
        }

        Capture::APIDumpLoader::DumpedAPICall make_constant_write(const uint32_t& in_start_register,
                                                                  const uint32_t& in_n_registers) const
        {
            Capture::APIDumpLoader::DumpedAPICall result;

            result.func       = APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF;
            result.arg_in_vec = {APIInterceptor::APIFunctionArgument::create_void_ptr(reinterpret_cast<const void*>(0x1000) ),
                                 APIInterceptor::APIFunctionArgument::create_u32     (in_start_register),
                                 APIInterceptor::APIFunctionArgument::create_void_ptr(reinterpret_cast<const void*>(0x2000) ),
                                 APIInterceptor::APIFunctionArgument::create_u32     (in_n_registers)};

            return result;
        }

        Capture::APIDumpLoader::DumpedAPICall make_shader_creation(const APIInterceptor::APIFunction& in_function) const
        {
            Capture::APIDumpLoader::DumpedAPICall result;

            result.func       = in_function;
            result.arg_in_vec = {APIInterceptor::APIFunctionArgument::create_void_ptr     (reinterpret_cast<const void*>(0x1000) ),
                                 APIInterceptor::APIFunctionArgument::create_void_ptr     (reinterpret_cast<const void*>(0x2000) ),
                                 APIInterceptor::APIFunctionArgument::create_void_ptr     (reinterpret_cast<const void*>(0x3000) ),
                                 APIInterceptor::APIFunctionArgument::create_data_chunk_id(CODE_CHUNK_ID)};

            return result;
        }

        /* A recipe that lists CODE_WORD_VEC, with an edit that expects the word at the position. */
        void set_edits(const uint32_t& in_expected_word)
        {
            Analysis::Recipe::ShaderEditSet edit_set;
            Analysis::Recipe::EditedShader  shader;
            Analysis::Recipe::ShaderEdit    edit;

            edit.expected_word_vec = {in_expected_word};
            edit.kind              = Analysis::Recipe::ShaderEditKind::REPLACE;
            edit.position          = 5;
            edit.word_vec          = {0x800F000Bu};

            shader.code_hash = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(CODE_WORD_VEC);
            shader.edit_vec  = {edit};

            edit_set.eye_shift_binding.index = SHIFT_REGISTER;
            edit_set.is_enabled              = true;
            edit_set.shader_vec              = {shader};

            m_executor.set_shader_edit_set(edit_set);
        }

        void store_code()
        {
            const size_t code_n_bytes = CODE_WORD_VEC.size() * sizeof(uint32_t);
            auto&        chunk        = m_chunk_source.chunk_map[CODE_CHUNK_ID];

            chunk.resize(code_n_bytes);

            std::memcpy(chunk.data        (),
                        CODE_WORD_VEC.data(),
                        code_n_bytes);
        }

        Tests::MapChunkSource                            m_chunk_source;
        ::Replay::ReplayEngineDLL::ObjectRemapper        m_remapper;
        Stereo::Replay::EngineDLL::StereoD3D9CallExecutor m_executor;
    };
}

TEST_F(StereoD3D9CallExecutorTest, CodeThatTheEditsDoNotFitIsRefused)
{
    set_edits (0xE00F0000u);
    store_code();

    const std::string error = execute(make_shader_creation(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER) );

    EXPECT_NE(error.find("The vertex shader 0x808cf535a85e40a7 cannot be changed"),
              std::string::npos) << error;
    EXPECT_NE(error.find("word 5 expects"),
              std::string::npos) << error;
}

TEST_F(StereoD3D9CallExecutorTest, CodeThatTheEditsFitGetsToTheDevice)
{
    set_edits (0xC00F0000u);
    store_code();

    const std::string error = execute(make_shader_creation(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER) );

    EXPECT_FALSE(error.empty() );
    EXPECT_EQ   (error.find("cannot be changed"),
                 std::string::npos) << error;
}

TEST_F(StereoD3D9CallExecutorTest, AShaderWithoutCodeIsRefused)
{
    set_edits(0xC00F0000u);

    for (const auto& function : {APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEPIXELSHADER,
                                 APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER})
    {
        const std::string error = execute(make_shader_creation(function) );

        EXPECT_NE(error.find("does not have the code of a shader"),
                  std::string::npos) << error;
    }
}

TEST_F(StereoD3D9CallExecutorTest, TheRegisterOfTheShiftIsNotTheApplications)
{
    const std::string refusal = "The application writes the vertex shader constant c255";

    set_edits(0xC00F0000u);

    EXPECT_NE(execute(make_constant_write(255, 1) ).find  (refusal), std::string::npos);
    EXPECT_NE(execute(make_constant_write(250, 6) ).find  (refusal), std::string::npos);
    EXPECT_NE(execute(make_constant_write(0,   256) ).find(refusal), std::string::npos);
    EXPECT_EQ(execute(make_constant_write(250, 5) ).find  (refusal), std::string::npos);
    EXPECT_EQ(execute(make_constant_write(0,   255) ).find(refusal), std::string::npos);
    EXPECT_EQ(execute(make_constant_write(255, 0) ).find  (refusal), std::string::npos);
}

TEST_F(StereoD3D9CallExecutorTest, WithoutShaderEditsTheRegisterIsFree)
{
    EXPECT_EQ(execute(make_constant_write(255, 1) ).find("The application writes"),
              std::string::npos);
}

TEST_F(StereoD3D9CallExecutorTest, TheApplicationDoesNotGetTheDepthBufferOfTheReplay)
{
    Capture::APIDumpLoader::DumpedAPICall call;
    const std::string                     refusal = "The application asks for its depth buffer";

    call.func       = APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE;
    call.arg_in_vec = {APIInterceptor::APIFunctionArgument::create_void_ptr(reinterpret_cast<const void*>(0x1000) ),
                       APIInterceptor::APIFunctionArgument::create_void_ptr(reinterpret_cast<const void*>(0x2000) )};

    EXPECT_EQ(execute(call).find(refusal),
              std::string::npos);

    m_executor.set_is_depth_measured(true);

    EXPECT_NE(execute(call).find(refusal),
              std::string::npos);
}

TEST_F(StereoD3D9CallExecutorTest, WithoutADeviceThereIsNoDepthToRead)
{
    std::vector<float>      depth_f32_vec;
    std::string             error;
    Stereo::Core::PixelRect picture;

    m_executor.set_is_depth_measured(true);

    EXPECT_FALSE(m_executor.read_depth(picture,
                                      &depth_f32_vec,
                                      &error) );
    EXPECT_TRUE (error.empty() );
}
