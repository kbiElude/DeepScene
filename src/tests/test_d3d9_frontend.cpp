/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Checks of what only the Direct3D 9 front end does: shaders and declarations that are objects, samplers, the scissor rectangle, and the ways to
 * copy between surfaces. What it has in common with Direct3D 8 is checked by the tests of that front end.
 */
#include <gtest/gtest.h>
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_frontend.h"
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_function_policy.h"
#include "common/fatal_error.h"
#include "d3d9_call_builder.h"
#include "frontend_harness.h"
#include "recording_access_sink.h"
#include <stdlib.h>
#include "utils/hashing/stable_hasher.h"

namespace
{
    typedef Analysis::APIDumpAnalysis::Frontends::D3D9FunctionPolicy D3D9FunctionPolicy;

    class D3D9FrontendTest : public ::testing::Test
    {
    protected:
        typedef Tests::FrontendHarness<Analysis::APIDumpAnalysis::Frontends::D3D9Frontend,
                                       Tests::D3D9CallBuilder>                              Harness;

        void SetUp() override
        {
            m_harness.get_builder().set_access_sink(&m_sink);

            m_builder.create_device();

            m_back_buffer   = m_builder.get_back_buffer     ();
            m_index_buffer  = m_builder.create_index_buffer (INDEX_BUFFER_N_BYTES);
            m_vertex_buffer = m_builder.create_vertex_buffer(VERTEX_BUFFER_N_BYTES);

            m_builder.set_fvf          (FVF_XYZ);
            m_builder.set_indices      (m_index_buffer);
            m_builder.set_render_target(0,
                                        m_back_buffer);
            m_builder.set_stream_source(0,
                                        m_vertex_buffer,
                                        0,
                                        STRIDE);
        }

        void draw()
        {
            m_builder.draw_indexed_primitive(0,
                                             0,
                                             2);
        }

        void expect_exit(const char* in_message_ptr)
        {
            /* The process has no console when the tests run from a tool, and would wait for somebody to close the box. */
            ::_putenv_s("APIINTERCEPTOR_NO_ERROR_DIALOG",
                        "1");

            EXPECT_EXIT(m_harness.feed(m_builder),
                        ::testing::ExitedWithCode(APIInterceptor::FatalError::get_exit_code() ),
                        in_message_ptr);
        }

        /* The writes that did not come from a draw, in order. */
        std::vector<Analysis::APIDumpAnalysis::AccessEvent> find_writes(const Analysis::APIDumpAnalysis::AccessRole& in_role) const
        {
            std::vector<Analysis::APIDumpAnalysis::AccessEvent> result_vec;

            for (const auto& event : m_sink.event_vec)
            {
                if (event.mode == Analysis::APIDumpAnalysis::AccessMode::WRITE &&
                    event.role == in_role)
                {
                    result_vec.push_back(event);
                }
            }

            return result_vec;
        }

        /* Ends the frame and runs the calls. Returns how many kinds of draws there are so far. */
        size_t get_n_draw_structures()
        {
            m_builder.present();
            m_harness.feed   (m_builder);

            return m_harness.get_model().draw_structure_map.size();
        }

        static constexpr uint32_t FVF_XYZ               = 0x2;
        static constexpr uint32_t INDEX_BUFFER_N_BYTES  = 12;
        static constexpr uint32_t STRIDE                = 12;
        static constexpr uint32_t VERTEX_BUFFER_N_BYTES = 480;

        uint64_t                   m_back_buffer   = 0;
        Tests::D3D9CallBuilder     m_builder;
        Harness                    m_harness;
        uint64_t                   m_index_buffer  = 0;
        Tests::RecordingAccessSink m_sink;
        uint64_t                   m_vertex_buffer = 0;
    };
}

TEST(D3D9FunctionPolicy, WhatIsInBothVersionsIsDecidedOnce)
{
    EXPECT_NE  (D3D9FunctionPolicy::get_unsupported_reason_ptr(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_BEGINSTATEBLOCK),
                nullptr);
    EXPECT_NE  (D3D9FunctionPolicy::get_unsupported_reason_ptr(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEADDITIONALSWAPCHAIN),
                nullptr);
    EXPECT_TRUE(D3D9FunctionPolicy::is_left_out_by_design     (APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_BEGINSCENE) );
    EXPECT_TRUE(D3D9FunctionPolicy::is_left_out_by_design     (APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETGAMMARAMP) );
}

TEST(D3D9FunctionPolicy, DrawingWithGDIIsNotAQueryThoughItsNameStartsWithGet)
{
    EXPECT_NE(D3D9FunctionPolicy::get_unsupported_reason_ptr(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_GETDC),
              nullptr);
    EXPECT_EQ(D3D9FunctionPolicy::get_unsupported_reason_ptr(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_GETDESC),
              nullptr);
}

TEST(D3D9FunctionPolicy, WhatTheFrontEndFollowsIsNotLeftOut)
{
    EXPECT_FALSE(D3D9FunctionPolicy::is_left_out_by_design(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT) );
    EXPECT_FALSE(D3D9FunctionPolicy::is_left_out_by_design(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT) );
}

TEST_F(D3D9FrontendTest, TheShaderAndTheDeclarationTellDrawsApart)
{
    const uint64_t declaration_a = m_builder.create_vertex_declaration({1, 2, 3, 4});
    const uint64_t declaration_b = m_builder.create_vertex_declaration({1, 2, 3, 5});
    const uint64_t shader        = m_builder.create_vertex_shader     ({6, 7, 8, 9});

    m_builder.set_vertex_shader     (shader);
    m_builder.set_vertex_declaration(declaration_a);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              1u);

    m_builder.set_vertex_declaration(declaration_b);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              2u);

    m_builder.set_vertex_shader(0);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              3u);

    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              0u);
}

TEST_F(D3D9FrontendTest, AShaderIsKnownByTheHashThatRecipesUse)
{
    const std::vector<uint8_t> function_u8_vec = {0, 2, 0xFE, 0xFF, 0xFF, 0xFF, 0, 0};
    bool                       is_found        = false;

    m_builder.create_vertex_shader(function_u8_vec);
    m_harness.feed                (m_builder);

    for (const auto& resource : m_harness.get_model().resource_vec)
    {
        is_found |= (resource.description.content_hash == Utils::Hashing::StableHasher::hash_bytes(function_u8_vec.data(),
                                                                                                    function_u8_vec.size() ));
    }

    EXPECT_TRUE(is_found);
}

TEST_F(D3D9FrontendTest, ASamplerStateTellsDrawsApartButTheColorOfABorderDoesNot)
{
    constexpr uint32_t ADDRESS_CLAMP = 3; /* D3DTADDRESS_CLAMP */

    const uint64_t texture = m_builder.create_target_texture(64,
                                                             64);

    m_builder.set_texture(0,
                          texture);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              1u);

    m_builder.set_sampler_state(0,
                                Interception::Hooks::D3D9::D3DSAMP_BORDERCOLOR,
                                0x12345678);
    draw();
    m_builder.set_sampler_state(0,
                                Interception::Hooks::D3D9::D3DSAMP_BORDERCOLOR,
                                0x87654321);
    draw();

    const size_t n_structures_with_border = get_n_draw_structures();

    m_builder.set_sampler_state(0,
                                Interception::Hooks::D3D9::D3DSAMP_ADDRESSU,
                                ADDRESS_CLAMP);
    draw();

    EXPECT_EQ(get_n_draw_structures(),
              n_structures_with_border + 1);
    EXPECT_LE(n_structures_with_border,
              2u);
}

TEST_F(D3D9FrontendTest, ASettingCountsOnlyWhileItsFeatureIsOn)
{
    struct FeatureCase
    {
        Interception::Hooks::D3D9::D3DRENDERSTATETYPE setting;
        Interception::Hooks::D3D9::D3DRENDERSTATETYPE switch_state;
    };

    const FeatureCase case_array[] =
    {
        {Interception::Hooks::D3D9::D3DRS_ALPHAFUNC,   Interception::Hooks::D3D9::D3DRS_ALPHATESTENABLE},
        {Interception::Hooks::D3D9::D3DRS_DESTBLEND,   Interception::Hooks::D3D9::D3DRS_ALPHABLENDENABLE},
        {Interception::Hooks::D3D9::D3DRS_STENCILFUNC, Interception::Hooks::D3D9::D3DRS_STENCILENABLE},
        {Interception::Hooks::D3D9::D3DRS_ZFUNC,       Interception::Hooks::D3D9::D3DRS_ZENABLE}
    };

    size_t n_structures = 0;

    for (const auto& feature : case_array)
    {
        m_builder.set_render_state(feature.switch_state,
                                   0);
        draw();
        n_structures = get_n_draw_structures();

        m_builder.set_render_state(feature.setting,
                                   2);
        draw();
        EXPECT_EQ(get_n_draw_structures(),
                  n_structures) << feature.setting;

        /* Both draws have the feature on, and differ in the setting. */
        m_builder.set_render_state(feature.switch_state,
                                   1);
        draw();
        m_builder.set_render_state(feature.setting,
                                   3);
        draw();
        EXPECT_EQ(get_n_draw_structures(),
                  n_structures + 2) << feature.setting;
    }
}

TEST_F(D3D9FrontendTest, TheBlendingOfAlphaByItselfNeedsBlending)
{
    m_builder.set_render_state(Interception::Hooks::D3D9::D3DRS_ALPHABLENDENABLE,
                               0);
    m_builder.set_render_state(Interception::Hooks::D3D9::D3DRS_SEPARATEALPHABLENDENABLE,
                               1);
    draw();
    m_builder.set_render_state(Interception::Hooks::D3D9::D3DRS_SRCBLENDALPHA,
                               5);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              1u);

    m_builder.set_render_state(Interception::Hooks::D3D9::D3DRS_ALPHABLENDENABLE,
                               1);
    draw();
    m_builder.set_render_state(Interception::Hooks::D3D9::D3DRS_SRCBLENDALPHA,
                               6);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              3u);
}

TEST_F(D3D9FrontendTest, ASamplerStateCountsOnlyWhileTheSamplerHasATexture)
{
    const uint64_t texture = m_builder.create_target_texture(64,
                                                             64);

    draw();
    m_builder.set_sampler_state(0,
                                Interception::Hooks::D3D9::D3DSAMP_ADDRESSU,
                                1);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              1u);

    /* The texture brings the state into the key, though no state is set after it. */
    m_builder.set_texture      (0,
                                texture);
    draw();
    m_builder.set_sampler_state(0,
                                Interception::Hooks::D3D9::D3DSAMP_ADDRESSU,
                                3);
    m_builder.set_sampler_state(0,
                                Interception::Hooks::D3D9::D3DSAMP_ADDRESSU,
                                1);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              2u);

    /* And without it the draw is the first one again. */
    m_builder.set_texture      (0,
                                0);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              2u);
}

TEST_F(D3D9FrontendTest, ATextureThatThePixelShaderDoesNotReadIsNotReadByTheDraw)
{
    /* ps_1_1 with "tex t1". */
    const std::vector<uint8_t> function_u8_vec = {0x01, 0x01, 0xFF, 0xFF,
                                                  0x42, 0,    0,    0,
                                                  0x01, 0,    0x0F, 0xB0,
                                                  0xFF, 0xFF, 0,    0};

    const uint64_t left_over_texture = m_builder.create_target_texture(64,
                                                                       64);
    const uint64_t read_texture      = m_builder.create_target_texture(32,
                                                                       32);
    const uint64_t shader            = m_builder.create_pixel_shader  (function_u8_vec);

    const auto count_texture_reads_func = [this]()
    {
        size_t result = 0;

        for (const auto& event : m_sink.event_vec)
        {
            if (event.mode == Analysis::APIDumpAnalysis::AccessMode::READ &&
                event.role == Analysis::APIDumpAnalysis::AccessRole::SAMPLED)
            {
                ++result;
            }
        }

        return result;
    };

    m_builder.set_texture(0,
                          left_over_texture);
    m_builder.set_texture(1,
                          read_texture);
    m_builder.set_pixel_shader(shader);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              1u);
    EXPECT_EQ(count_texture_reads_func(),
              1u);

    /* The state of the other sampler does not count either, nor does it matter that a texture is there. */
    m_builder.set_sampler_state(0,
                                Interception::Hooks::D3D9::D3DSAMP_ADDRESSU,
                                3);
    draw();
    m_builder.set_texture(0,
                          0);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              1u);
    EXPECT_EQ(count_texture_reads_func(),
              3u);

    /* The fixed-function pipeline can read them all. */
    m_builder.set_texture     (0,
                               left_over_texture);
    m_builder.set_pixel_shader(0);
    draw();
    EXPECT_EQ(get_n_draw_structures(),
              2u);
    EXPECT_EQ(count_texture_reads_func(),
              5u);
}

TEST_F(D3D9FrontendTest, APixelShaderThatCannotBeReadEndsTheProcess)
{
    m_builder.create_pixel_shader({1, 2, 3, 4});

    expect_exit("creates a pixel shader whose code the front end cannot read");
}

TEST_F(D3D9FrontendTest, AShaderWhoseMatrixIsKnownHasADepth)
{
    constexpr float    DEPTH           = 5.0f;
    constexpr uint32_t FIRST_CONSTANT  = 8;
    constexpr uint32_t POSITION_OFFSET = 4;
    constexpr uint32_t POSITION_STREAM = 1;
    constexpr uint32_t POSITION_STRIDE = 16;

    /* Stream, offset, type FLOAT3, method, usage POSITION, usage index; then the end. */
    const std::vector<uint8_t> declaration_u8_vec = {POSITION_STREAM, 0, POSITION_OFFSET, 0, 2, 0, 0, 0,
                                                     0xFF, 0, 0, 0, 17, 0, 0, 0};
    const std::vector<uint8_t> shader_u8_vec      = {1, 2, 3, 4};
    const uint64_t             shader_hash        = Utils::Hashing::StableHasher::hash_bytes(shader_u8_vec.data(),
                                                                                             shader_u8_vec.size() );

    const uint64_t declaration   = m_builder.create_vertex_declaration(declaration_u8_vec);
    const uint64_t shader        = m_builder.create_vertex_shader     (shader_u8_vec);
    const uint64_t vertex_buffer = m_builder.create_vertex_buffer     (VERTEX_BUFFER_N_BYTES);

    /* Every index is 0 (the buffer has no data yet). The first vertex is at (0, 0, 2), and a word in front of the position is not part of it. */
    const float          vertex_f32vec4[]   = {99.0f, 0.0f, 0.0f, 2.0f};
    const auto*          vertex_byte_ptr    = reinterpret_cast<const uint8_t*>(vertex_f32vec4);
    std::vector<uint8_t> vertex_data_u8_vec  (vertex_byte_ptr,
                                              vertex_byte_ptr + sizeof(vertex_f32vec4) );

    m_harness.get_frontend().set_shader_position_matrices({{shader_hash, {FIRST_CONSTANT}}});

    m_builder.lock_vertex_buffer  (vertex_buffer,
                                   0,
                                   static_cast<uint32_t>(vertex_data_u8_vec.size() ) );
    m_builder.unlock_vertex_buffer(vertex_buffer,
                                   vertex_data_u8_vec);

    m_builder.set_stream_source     (POSITION_STREAM,
                                     vertex_buffer,
                                     0,
                                     POSITION_STRIDE);
    m_builder.set_vertex_declaration(declaration);
    m_builder.set_vertex_shader     (shader);

    /* w is z + 3: the vertex is 5 away, and the origin of the object 3. */
    m_builder.set_vertex_shader_constant(FIRST_CONSTANT,
                                         {1.0f, 0.0f, 0.0f, 0.0f,
                                          0.0f, 1.0f, 0.0f, 0.0f,
                                          0.0f, 0.0f, 1.0f, 2.0f,
                                          0.0f, 0.0f, 1.0f, DEPTH - 2.0f});
    draw();
    m_builder.present();
    m_harness.feed   (m_builder);

    const auto& model = m_harness.get_model();

    ASSERT_EQ  (model.surface_depth_histogram_map.size(),
                1u);
    EXPECT_NEAR(model.surface_depth_histogram_map.begin()->second.get_depth_at_fraction(0.5),
                DEPTH,
                0.2f);
    ASSERT_EQ  (model.depth_histogram_map.size(),
                1u);
    EXPECT_NEAR(model.depth_histogram_map.begin()->second.get_depth_at_fraction(0.5),
                DEPTH - 2.0f,
                0.2f);
    EXPECT_EQ  (m_harness.get_frontend().get_n_unfollowed_calls(),
                0u);
}

TEST_F(D3D9FrontendTest, ConstantsThatNoDeviceHasAreNotFollowed)
{
    constexpr uint32_t LAST_CONSTANT = 255;

    m_harness.get_frontend().set_shader_position_matrices({{1, {0}}});

    m_builder.set_vertex_shader_constant(LAST_CONSTANT,
                                         {1.0f, 2.0f, 3.0f, 4.0f});
    m_harness.feed                      (m_builder);
    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              0u);

    m_builder.set_vertex_shader_constant(LAST_CONSTANT,
                                         {1.0f, 2.0f, 3.0f, 4.0f,
                                          5.0f, 6.0f, 7.0f, 8.0f});
    m_harness.feed                      (m_builder);
    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              1u);
}

TEST_F(D3D9FrontendTest, AShaderWhoseMatrixIsNotKnownHasNoDepth)
{
    const uint64_t known_shader   = m_builder.create_vertex_shader({1, 2, 3, 4});
    const uint64_t unknown_shader = m_builder.create_vertex_shader({5, 6, 7, 8});

    const std::vector<uint8_t> known_shader_u8_vec = {1, 2, 3, 4};
    const uint64_t             known_shader_hash   = Utils::Hashing::StableHasher::hash_bytes(known_shader_u8_vec.data(),
                                                                                              known_shader_u8_vec.size() );

    m_harness.get_frontend().set_shader_position_matrices({{known_shader_hash, {0}}});

    m_builder.set_vertex_shader_constant(0,
                                         {1.0f, 0.0f, 0.0f, 0.0f,
                                          0.0f, 1.0f, 0.0f, 0.0f,
                                          0.0f, 0.0f, 1.0f, 2.0f,
                                          0.0f, 0.0f, 1.0f, 5.0f});

    /* The matrix of the other shader is still in the constants. */
    m_builder.set_vertex_shader(known_shader);
    m_builder.set_vertex_shader(unknown_shader);
    draw();
    m_builder.present();
    m_harness.feed   (m_builder);

    EXPECT_TRUE(m_harness.get_model().depth_histogram_map.empty() );
    EXPECT_TRUE(m_harness.get_model().surface_depth_histogram_map.empty() );
}

TEST_F(D3D9FrontendTest, TheOffsetOfAStreamDoesNotTellDrawsApart)
{
    draw();
    m_builder.set_stream_source(0,
                                m_vertex_buffer,
                                STRIDE * 4,
                                STRIDE);
    draw();

    EXPECT_EQ(get_n_draw_structures(),
              1u);
}

TEST_F(D3D9FrontendTest, AClearIsWholeUnlessTheScissorCutsIt)
{
    const RECT part  = {100, 100, 200, 200};
    const RECT whole = {0,   0,   800, 600};

    m_builder.set_scissor_rect(part);
    m_builder.clear           (Interception::Hooks::D3D9::D3DCLEAR_TARGET);
    m_builder.set_render_state(Interception::Hooks::D3D9::D3DRS_SCISSORTESTENABLE,
                               1);
    m_builder.clear           (Interception::Hooks::D3D9::D3DCLEAR_TARGET);
    m_builder.set_scissor_rect(whole);
    m_builder.clear           (Interception::Hooks::D3D9::D3DCLEAR_TARGET);
    m_harness.feed            (m_builder);

    const auto write_vec = find_writes(Analysis::APIDumpAnalysis::AccessRole::CLEAR_TARGET);

    ASSERT_EQ(write_vec.size(),
              3u);
    EXPECT_EQ(write_vec.at(0).coverage,
              Analysis::APIDumpAnalysis::AccessCoverage::FULL);
    EXPECT_NE(write_vec.at(1).coverage,
              Analysis::APIDumpAnalysis::AccessCoverage::FULL);
    EXPECT_EQ(write_vec.at(2).coverage,
              Analysis::APIDumpAnalysis::AccessCoverage::FULL);
}

TEST_F(D3D9FrontendTest, ANewRenderTargetTakesTheScissorBackToAllOfIt)
{
    const RECT     part    = {100, 100, 110, 110};
    const uint64_t texture = m_builder.create_target_texture(256,
                                                             128);
    const uint64_t surface = m_builder.get_surface_level    (texture,
                                                             0);

    m_builder.set_render_state (Interception::Hooks::D3D9::D3DRS_SCISSORTESTENABLE,
                                1);
    m_builder.set_scissor_rect (part);
    m_builder.set_render_target(0,
                                surface);
    m_builder.clear            (Interception::Hooks::D3D9::D3DCLEAR_TARGET);
    m_harness.feed             (m_builder);

    const auto write_vec = find_writes(Analysis::APIDumpAnalysis::AccessRole::CLEAR_TARGET);

    ASSERT_EQ(write_vec.size(),
              1u);
    EXPECT_EQ(write_vec.at(0).coverage,
              Analysis::APIDumpAnalysis::AccessCoverage::FULL);
}

TEST_F(D3D9FrontendTest, AFillIsAnUploadThatKnowsItsRectangle)
{
    const RECT     part    = {16, 32, 48, 96};
    const uint64_t texture = m_builder.create_target_texture(256,
                                                             128);
    const uint64_t surface = m_builder.get_surface_level    (texture,
                                                             0);

    m_builder.color_fill(surface,
                         nullptr,
                         0);
    m_builder.color_fill(surface,
                        &part,
                         0);
    m_harness.feed      (m_builder);

    const auto write_vec = find_writes(Analysis::APIDumpAnalysis::AccessRole::UPLOAD_DESTINATION);

    ASSERT_EQ(write_vec.size(),
              2u);
    EXPECT_EQ(write_vec.at(0).coverage,
              Analysis::APIDumpAnalysis::AccessCoverage::FULL);
    EXPECT_EQ(write_vec.at(1).coverage,
              Analysis::APIDumpAnalysis::AccessCoverage::PARTIAL);
    EXPECT_EQ(write_vec.at(1).rectangle.x,
              16u);
    EXPECT_EQ(write_vec.at(1).rectangle.y,
              32u);
    EXPECT_EQ(write_vec.at(1).rectangle.width,
              32u);
    EXPECT_EQ(write_vec.at(1).rectangle.height,
              64u);
}

TEST_F(D3D9FrontendTest, AStretchedCopyWritesAllOfASurfaceIfNoRectangleIsGiven)
{
    const uint64_t texture = m_builder.create_target_texture(256,
                                                             128);
    const uint64_t surface = m_builder.get_surface_level    (texture,
                                                             0);

    draw();
    m_builder.stretch_rect(m_back_buffer,
                           surface,
                           nullptr);
    m_builder.present     ();
    m_harness.feed        (m_builder);

    const auto& model     = m_harness.get_model();
    const auto  entry_vec = model.representative_store.get_entry_ptr_vec(model.frame_record_vec.at(0).shape_id);
    const auto  write_vec = find_writes(Analysis::APIDumpAnalysis::AccessRole::TRANSFER_DESTINATION);

    ASSERT_EQ(entry_vec.at(0)->detail.transfer_record_vec.size(),
              1u);
    EXPECT_EQ(entry_vec.at(0)->detail.transfer_record_vec.at(0).kind,
              Analysis::APIDumpAnalysis::TransferKind::COPY);
    ASSERT_EQ(write_vec.size(),
              1u);
    EXPECT_EQ(write_vec.at(0).rectangle.width,
              256u);
    EXPECT_EQ(write_vec.at(0).rectangle.height,
              128u);
}

TEST_F(D3D9FrontendTest, TheSwapChainHasTheBackBufferOfTheDevice)
{
    const uint64_t                          swap_chain = m_builder.get_swap_chain            ();
    const uint64_t                          surface    = m_builder.get_swap_chain_back_buffer(swap_chain);
    Analysis::APIDumpAnalysis::ResourceView device_view;
    Analysis::APIDumpAnalysis::ResourceView swap_chain_view;

    m_harness.feed(m_builder);

    ASSERT_TRUE(m_harness.get_frontend().find_resource_view(m_back_buffer,
                                                           &device_view) );
    ASSERT_TRUE(m_harness.get_frontend().find_resource_view(surface,
                                                           &swap_chain_view) );
    EXPECT_EQ  (device_view.resource_id,
                swap_chain_view.resource_id);
}

TEST_F(D3D9FrontendTest, TakingTheDepthBufferAwayStartsAnotherPass)
{
    draw();
    m_builder.set_depth_stencil_surface(0);
    draw();
    m_builder.present                  ();
    m_harness.feed                     (m_builder);

    EXPECT_EQ(m_harness.get_model().frame_record_vec.at(0).n_passes,
              2u);
    EXPECT_EQ(m_harness.get_model().frame_record_vec.at(0).n_draws,
              2u);
}

TEST_F(D3D9FrontendTest, ASecondRenderTargetEndsTheProcess)
{
    m_builder.set_render_target(1,
                                0);
    m_harness.feed             (m_builder);
    m_builder.set_render_target(1,
                                m_back_buffer);

    expect_exit("SetRenderTarget.*more than one target");
}

TEST_F(D3D9FrontendTest, GeometryThatRepeatsEndsTheProcess)
{
    constexpr uint32_t TWO_INSTANCES = 0x40000002;

    m_builder.set_stream_source_freq(0,
                                     1);
    m_harness.feed                  (m_builder);
    m_builder.set_stream_source_freq(0,
                                     TWO_INSTANCES);

    expect_exit("SetStreamSourceFreq.*repeat");
}
