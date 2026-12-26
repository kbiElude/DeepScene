/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for D3D9RenderTargetEyeRenderer: the picture that each eye has when an application that draws into textures presents its frame, and what ends the application.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/shader_bytecode_patcher.h"
#include "common/callbacks.h"
#include "D3D9/d3d9_render_target_eye_renderer.h"
#include "fake_d3d9_picture_device.h"
#include <functional>
#include <stdexcept>
#include <vector>

namespace
{
    namespace D3D9 = Interception::Hooks::D3D9;

    constexpr uint32_t LARGER_EXTENT = 384;
    constexpr uint32_t TARGET_EXTENT = 256;

    typedef APIInterceptor::APIFunctionArgument Argument;
    typedef Tests::FakeD3D9::FakeDevice         FakeDevice;
    typedef Tests::FakeD3D9::FakeObject         FakeObject;

    const std::vector<uint32_t> EACH_EYE_CODE_VEC = {0xFFFF0300u, 1, 0x0000FFFFu};
    const std::vector<uint32_t> ONCE_CODE_VEC     = {0xFFFF0300u, 2, 0x0000FFFFu};

    Argument pointer(const void* in_ptr)
    {
        return Argument::create_void_ptr(in_ptr);
    }

    class D3D9RenderTargetEyeRendererTest : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            make_renderer(TARGET_EXTENT);
        }

        void make_renderer(const uint32_t& in_eye_extent)
        {
            Analysis::Recipe::Recipe recipe;

            m_device     = FakeDevice();
            m_eye_extent = in_eye_extent;

            Tests::FakeD3D9::fill_method_tables(&m_device);

            m_device.back_buffer_ptr = m_device.create_surface(TARGET_EXTENT, D3D9::D3DFMT_A8R8G8B8, D3D9::D3DUSAGE_RENDERTARGET);

            m_device.state_map[D3D9::D3DRS_COLORWRITEENABLE] = 0xF;
            m_device.render_target_array.at(0)               = m_device.back_buffer_ptr;
            m_device.depth_ptr                               = m_device.create_surface(TARGET_EXTENT, D3D9::D3DFMT_D24S8, D3D9::D3DUSAGE_DEPTHSTENCIL);

            recipe.picture_resolution.asked_height = TARGET_EXTENT;
            recipe.picture_resolution.asked_width  = TARGET_EXTENT;
            recipe.picture_resolution.is_enabled   = (in_eye_extent != TARGET_EXTENT);

            recipe.comfort.measures_depth                        = true;
            recipe.shader_edit_set.eye_shift_binding.index       = Tests::FakeD3D9::VERTEX_SHIFT_REGISTER;
            recipe.shader_edit_set.is_enabled                    = true;
            recipe.shader_edit_set.pixel_eye_shift_binding.index = Tests::FakeD3D9::PIXEL_SHIFT_REGISTER;

            for (const auto* code_vec_ptr : {&EACH_EYE_CODE_VEC, &ONCE_CODE_VEC})
            {
                Analysis::Recipe::EditedPixelShader shader;

                shader.code_hash       = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(*code_vec_ptr);
                shader.draw_mode       = (code_vec_ptr == &ONCE_CODE_VEC) ? Analysis::Recipe::EyeDrawMode::ONCE
                                                                          : Analysis::Recipe::EyeDrawMode::EACH_EYE;
                shader.resolution_mode = (code_vec_ptr == &ONCE_CODE_VEC) ? Analysis::Recipe::ResolutionMode::FIXED
                                                                          : Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;

                recipe.shader_edit_set.pixel_shader_vec.push_back(shader);
            }

            /* The converter ends the application here, so this does not return either. */
            const auto fail_func = [](const std::string& in_message)
            {
                throw std::runtime_error(in_message);
            };

            const auto log_func = [](const std::string&)
            {
            };

            m_renderer_ptr.reset(new Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer(recipe,
                                                                                       fail_func,
                                                                                       log_func) );

            if (recipe.picture_resolution.is_enabled)
            {
                m_renderer_ptr->set_target_eye_size(in_eye_extent,
                                                    in_eye_extent);
            }
        }

        /* Makes the call as the application would: the device gets it unless the renderer has made it. */
        void call(const APIInterceptor::APIFunction& in_function,
                  const std::vector<Argument>&       in_argument_vec,
                  const std::function<void()>&       in_device_func = []() {})
        {
            const bool is_passed = m_renderer_ptr->on_pre(in_function,
                                                          static_cast<uint32_t>(in_argument_vec.size() ),
                                                          in_argument_vec.data() );

            if (is_passed)
            {
                in_device_func();
            }

            if (m_renderer_ptr->is_followed_after_the_call(in_function) )
            {
                m_renderer_ptr->on_post(in_function,
                                        in_argument_vec.data(),
                                        0); /* in_hresult */
            }
        }

        void create_device()
        {
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE,
                 {pointer(nullptr), Argument::create_u32(0), Argument::create_u32(0), pointer(nullptr), Argument::create_u32(0), pointer(nullptr), pointer(&m_device)});
        }

        FakeObject* create_shader(const std::vector<uint32_t>& in_code_vec)
        {
            const auto  code_chunk_id = APIInterceptor::register_data_chunk(in_code_vec.data(),
                                                                            static_cast<uint32_t>(in_code_vec.size() * sizeof(uint32_t) ) );
            FakeObject* result_ptr    = nullptr;

            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEPIXELSHADER,
                 {pointer(&m_device), pointer(in_code_vec.data() ), pointer(&result_ptr), Argument::create_data_chunk_id(code_chunk_id)});

            APIInterceptor::release_data_chunk(code_chunk_id);

            return result_ptr;
        }

        FakeObject* create_target_texture()
        {
            FakeObject* const result_ptr = m_device.create_texture(TARGET_EXTENT, D3D9::D3DFMT_A8R8G8B8, D3D9::D3DUSAGE_RENDERTARGET);

            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATETEXTURE,
                 {pointer(&m_device), Argument::create_u32(TARGET_EXTENT), Argument::create_u32(TARGET_EXTENT), Argument::create_u32(1), Argument::create_u32(D3D9::D3DUSAGE_RENDERTARGET),
                  Argument::create_u32(D3D9::D3DFMT_A8R8G8B8), Argument::create_u32(0), pointer(result_ptr), pointer(nullptr)});

            return result_ptr;
        }

        void draw(const uint32_t& in_first_vertex)
        {
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVE,
                 {pointer(&m_device), Argument::create_u32(4), Argument::create_u32(in_first_vertex), Argument::create_u32(1)},
                 []()
                 {
                     FAIL() << "The draw of the application was passed on";
                 });
        }

        std::string get_failure(const std::function<void()>& in_func)
        {
            std::string result;

            try
            {
                in_func();
            }
            catch (const std::runtime_error& error)
            {
                result = error.what();
            }

            return result;
        }

        /* Returns the pictures of the left and of the right eye, as they are copied next to each other. */
        std::pair<uint64_t, uint64_t> present()
        {
            std::pair<uint64_t, uint64_t> result;

            m_device.copy_vec.clear();

            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_PRESENT,
                 {pointer(&m_device), pointer(nullptr), pointer(nullptr), pointer(nullptr), pointer(nullptr)});

            for (const auto& copy : m_device.copy_vec)
            {
                const bool is_eye = (reinterpret_cast<void*>(copy.destination_ptr) == reinterpret_cast<void*>(m_renderer_ptr->get_picture_surface_ptr() ) );

                if (is_eye)
                {
                    const bool is_left = (copy.destination_rect.left == 0);

                    EXPECT_EQ(copy.destination_rect.right - copy.destination_rect.left, static_cast<LONG>(m_eye_extent) );
                    EXPECT_EQ(copy.source_ptr->description.Width,                       m_source_extent);

                    ((is_left) ? result.first
                               : result.second) = copy.source_ptr->picture;
                }
            }

            return result;
        }

        void set_shader(FakeObject* in_shader_ptr)
        {
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADER,
                 {pointer(&m_device), pointer(in_shader_ptr)});
        }

        void set_target(FakeObject* in_surface_ptr)
        {
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERTARGET,
                 {pointer(&m_device), Argument::create_u32(0), pointer(in_surface_ptr)},
                 []()
                 {
                     FAIL() << "The renderer makes this call";
                 });
        }

        void set_texture(FakeObject* in_texture_ptr)
        {
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETTEXTURE,
                 {pointer(&m_device), Argument::create_u32(0), pointer(in_texture_ptr)},
                 [&]()
                 {
                     Tests::FakeD3D9::set_texture(&m_device, 0, in_texture_ptr);
                 });
        }

        FakeDevice                                                         m_device;
        uint32_t                                                           m_eye_extent    = TARGET_EXTENT;
        uint32_t                                                           m_source_extent = TARGET_EXTENT; /* of the picture of an eye that is presented */
        std::unique_ptr<Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer> m_renderer_ptr; /* after the device, whose objects it releases */
    };
}

TEST_F(D3D9RenderTargetEyeRendererTest, ADrawForEachEyeIsMadeTwiceAndOneOfASimulationOnce)
{
    create_device();

    FakeObject* const each_eye_ptr = create_shader(EACH_EYE_CODE_VEC);
    FakeObject* const once_ptr     = create_shader(ONCE_CODE_VEC);
    FakeObject* const texture_ptr  = create_target_texture();

    m_device.n_draws = 0;

    set_target(texture_ptr->surface_ptr);
    set_shader(once_ptr);
    draw      (1); /* in_first_vertex */

    EXPECT_EQ(m_device.n_draws, 1u);

    set_target (m_device.back_buffer_ptr);
    set_texture(texture_ptr);
    set_shader (each_eye_ptr);
    draw       (2); /* in_first_vertex */

    EXPECT_EQ(m_device.n_draws,                              3u);
    EXPECT_EQ(m_renderer_ptr->get_statistics().n_scene_draws,  1u);
    EXPECT_EQ(m_renderer_ptr->get_statistics().n_single_draws, 1u);
}

TEST_F(D3D9RenderTargetEyeRendererTest, BothEyesAreCopiedWhenTheApplicationPresents)
{
    create_device();

    FakeObject* const each_eye_ptr = create_shader(EACH_EYE_CODE_VEC);

    call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR,
         {pointer(&m_device), Argument::create_u32(0), pointer(nullptr), Argument::create_u32(1), Argument::create_u32(77), Argument::create_fp32(1.0f), Argument::create_u32(0)});

    set_shader(each_eye_ptr);
    draw      (3); /* in_first_vertex */

    const auto picture_pair = present();

    /* Nothing is shifted without a camera, so that both have the same. */
    EXPECT_NE(picture_pair.first, 0u);
    EXPECT_EQ(picture_pair.first, picture_pair.second);
}

TEST_F(D3D9RenderTargetEyeRendererTest, ALargerPictureIsDrawnAtItsSizeAndShownInTheWindow)
{
    make_renderer(LARGER_EXTENT);
    create_device();

    FakeObject* const each_eye_ptr = create_shader(EACH_EYE_CODE_VEC);

    set_shader(each_eye_ptr);
    draw      (7); /* in_first_vertex */

    m_source_extent = LARGER_EXTENT;

    const auto picture_pair = present();

    EXPECT_NE(picture_pair.first, 0u);
    EXPECT_EQ(picture_pair.first, picture_pair.second);

    const auto& last_copy = m_device.copy_vec.back();

    EXPECT_EQ(last_copy.destination_ptr,                           m_device.back_buffer_ptr);
    EXPECT_EQ(reinterpret_cast<const void*>(last_copy.source_ptr), reinterpret_cast<const void*>(m_renderer_ptr->get_picture_surface_ptr() ) );
}

TEST_F(D3D9RenderTargetEyeRendererTest, TheApplicationFindsItsOwnSizeAndCannotReadALargerPicture)
{
    make_renderer(LARGER_EXTENT);
    create_device();

    FakeObject* const each_eye_ptr = create_shader(EACH_EYE_CODE_VEC);
    int               image        = 0;

    set_shader(each_eye_ptr);
    draw      (9); /* in_first_vertex */

    EXPECT_EQ(m_device.viewport.Width, LARGER_EXTENT);

    call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVIEWPORT,
         {pointer(&m_device), pointer(nullptr)});

    EXPECT_EQ(m_device.render_target_array.at(0), m_device.back_buffer_ptr);
    EXPECT_EQ(m_device.viewport.Width,            TARGET_EXTENT);

    const std::string failure = get_failure([&]()
    {
        call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGETDATA,
             {pointer(&m_device), pointer(m_device.back_buffer_ptr), pointer(&image)});
    });

    EXPECT_NE(failure.find("larger than it asked for"), std::string::npos) << failure;
}

TEST_F(D3D9RenderTargetEyeRendererTest, APictureThatTheRecipeKeepsAtItsSizeIsStretched)
{
    make_renderer(LARGER_EXTENT);
    create_device();

    FakeObject* const once_ptr = create_shader(ONCE_CODE_VEC);

    set_shader(once_ptr);
    draw      (8); /* in_first_vertex */

    /* No draw at the larger size was made, so that the eyes are copied from the back buffer. */
    m_source_extent = TARGET_EXTENT;

    const auto picture_pair = present();

    EXPECT_NE(picture_pair.first, 0u);
    EXPECT_EQ(picture_pair.first, picture_pair.second);
}

TEST_F(D3D9RenderTargetEyeRendererTest, WhatTheDeviceRefusesIsNotFollowed)
{
    create_device();

    FakeObject* const each_eye_ptr = create_shader(EACH_EYE_CODE_VEC);
    FakeObject* const texture_ptr  = create_target_texture();

    m_device.is_target_refused = true;

    set_target(texture_ptr->surface_ptr);

    m_device.is_target_refused = false;

    /* The draw goes to the back buffer, which the device still has. */
    const uint64_t texture_picture = texture_ptr->surface_ptr->picture;

    set_shader(each_eye_ptr);
    draw      (4); /* in_first_vertex */

    const auto picture_pair = present();

    EXPECT_EQ(texture_ptr->surface_ptr->picture, texture_picture);
    EXPECT_EQ(picture_pair.first,                m_device.back_buffer_ptr->picture);
}

TEST_F(D3D9RenderTargetEyeRendererTest, ADrawThatTheDeviceRefusesIsCountedAndACopyEndsTheApplication)
{
    create_device();

    FakeObject* const each_eye_ptr = create_shader(EACH_EYE_CODE_VEC);
    FakeObject* const texture_ptr  = create_target_texture();

    m_device.is_draw_refused = true;

    set_shader(each_eye_ptr);
    draw      (5); /* in_first_vertex */

    EXPECT_GT(m_renderer_ptr->get_statistics().n_failed_draws, 0u);

    m_device.is_copy_refused = true;

    const std::string failure = get_failure([&]()
    {
        call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT,
             {pointer(&m_device), pointer(m_device.back_buffer_ptr), pointer(nullptr), pointer(texture_ptr->surface_ptr), pointer(nullptr), Argument::create_u32(0)});
    });

    EXPECT_FALSE(failure.empty() );
}

TEST_F(D3D9RenderTargetEyeRendererTest, WhatItCannotDoEndsTheApplication)
{
    create_device();

    EXPECT_NE(get_failure([&]() { create_device(); }).find("second"), std::string::npos);
    EXPECT_NE(get_failure([&]() { call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEADDITIONALSWAPCHAIN, {pointer(&m_device)}); }).find("does not support"), std::string::npos);
    EXPECT_NE(get_failure([&]() { create_shader({0xFFFF0300u, 3, 0x0000FFFFu}); set_shader(nullptr); draw(6); }), "");
}
