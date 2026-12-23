/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for D3D9EyeRenderer: which draws and copies the device is given for the calls of an application. A device that writes down what it is asked for stands for the one of
 * Direct3D 9; its back buffer has 1024x768 pixels, so the right eye starts at x 1024.
 */
#include <gtest/gtest.h>
#include "D3D9/d3d9_eye_renderer.h"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <vector>

namespace
{
    namespace D3D9 = Interception::Hooks::D3D9;

    constexpr UINT EYE_HEIGHT     = 768;
    constexpr UINT EYE_WIDTH      = 1024;
    constexpr UINT SHIFT_REGISTER = 255;

    struct FakeDevice;

    /* A surface, or a texture with one surface. */
    struct FakeObject
    {
        void**      vtable_ptr   = nullptr; /* must be the first member */
        FakeObject* container_ptr = nullptr; /* of a surface: its texture */
        UINT        height        = 0;
        FakeObject* surface_ptr   = nullptr; /* of a texture              */
        UINT        width         = 0;
    };

    struct Copy
    {
        void* destination_ptr;
        LONG  destination_x;
        void* source_ptr;
        LONG  source_x;
    };

    struct Draw
    {
        void* render_target_ptr;
        void* texture_ptr;
        DWORD viewport_x;
    };

    struct FakeDevice
    {
        void**                                   vtable_ptr        = nullptr; /* must be the first member */
        FakeObject                               back_buffer;
        std::array<float, 4>                     constant_fp32vec4 = {};
        std::vector<Copy>                        copy_vec;
        std::vector<Draw>                        draw_vec;
        std::vector<std::unique_ptr<FakeObject>> object_ptr_vec;
        void*                                    render_target_ptr = nullptr;
        RECT                                     scissor_rect      = {};
        void*                                    texture_ptr       = nullptr; /* of sampler 0 */
        D3D9::D3DVIEWPORT9                       viewport          = {};
    };

    /* Built by the test; every object has the one table. */
    std::array<void*, 32> g_object_vtable_array;

    FakeObject* make_object_ptr(FakeDevice* in_device_ptr,
                                const UINT& in_width,
                                const UINT& in_height)
    {
        in_device_ptr->object_ptr_vec.emplace_back(new FakeObject() );

        FakeObject* const result_ptr = in_device_ptr->object_ptr_vec.back().get();

        result_ptr->height     = in_height;
        result_ptr->vtable_ptr = g_object_vtable_array.data();
        result_ptr->width      = in_width;

        return result_ptr;
    }

    FakeObject* make_texture_ptr(FakeDevice* in_device_ptr,
                                 const UINT& in_width,
                                 const UINT& in_height)
    {
        FakeObject* const surface_ptr = make_object_ptr(in_device_ptr,
                                                        in_width,
                                                        in_height);
        FakeObject* const texture_ptr = make_object_ptr(in_device_ptr,
                                                        in_width,
                                                        in_height);

        surface_ptr->container_ptr = texture_ptr;
        texture_ptr->surface_ptr   = surface_ptr;

        return texture_ptr;
    }

    unsigned long __stdcall count_references(void* in_object_ptr)
    {
        (void) in_object_ptr;

        return 1;
    }

    HRESULT __stdcall create_render_target(FakeDevice* in_device_ptr, UINT in_width, UINT in_height, DWORD, DWORD, DWORD, BOOL, FakeObject** out_surface_ptr_ptr, HANDLE*)
    {
        *out_surface_ptr_ptr = make_object_ptr(in_device_ptr,
                                               in_width,
                                               in_height);

        return 0;
    }

    HRESULT __stdcall create_texture(FakeDevice* in_device_ptr, UINT in_width, UINT in_height, UINT, DWORD, DWORD, DWORD, FakeObject** out_texture_ptr_ptr, HANDLE*)
    {
        *out_texture_ptr_ptr = make_texture_ptr(in_device_ptr,
                                                in_width,
                                                in_height);

        return 0;
    }

    HRESULT __stdcall draw_indexed_primitive(FakeDevice* in_device_ptr, DWORD, INT, UINT, UINT, UINT, UINT)
    {
        in_device_ptr->draw_vec.push_back({in_device_ptr->render_target_ptr, in_device_ptr->texture_ptr, in_device_ptr->viewport.X});

        return 0;
    }

    HRESULT __stdcall get_back_buffer(FakeDevice* in_device_ptr, UINT, UINT, DWORD, FakeObject** out_surface_ptr_ptr)
    {
        *out_surface_ptr_ptr = &in_device_ptr->back_buffer;

        return 0;
    }

    HRESULT __stdcall get_constants(FakeDevice* in_device_ptr, UINT, float* out_data_ptr, UINT)
    {
        std::copy(in_device_ptr->constant_fp32vec4.begin(),
                  in_device_ptr->constant_fp32vec4.end  (),
                  out_data_ptr);

        return 0;
    }

    HRESULT __stdcall get_container(FakeObject* in_surface_ptr, const void*, void** out_container_ptr_ptr)
    {
        *out_container_ptr_ptr = in_surface_ptr->container_ptr;

        return (in_surface_ptr->container_ptr != nullptr) ? 0
                                                          : E_NOINTERFACE;
    }

    HRESULT __stdcall get_depth_stencil_surface(FakeDevice*, FakeObject** out_surface_ptr_ptr)
    {
        *out_surface_ptr_ptr = nullptr;

        return E_FAIL;
    }

    HRESULT __stdcall get_description(FakeObject* in_surface_ptr, D3D9::D3DSURFACE_DESC* out_description_ptr)
    {
        *out_description_ptr        = {};
        out_description_ptr->Height = in_surface_ptr->height;
        out_description_ptr->Width  = in_surface_ptr->width;

        return 0;
    }

    DWORD __stdcall get_level_count(FakeObject*)
    {
        return 1;
    }

    HRESULT __stdcall get_scissor_rect(FakeDevice* in_device_ptr, RECT* out_rect_ptr)
    {
        *out_rect_ptr = in_device_ptr->scissor_rect;

        return 0;
    }

    HRESULT __stdcall get_shader(FakeDevice*, void** out_shader_ptr_ptr)
    {
        *out_shader_ptr_ptr = nullptr;

        return 0;
    }

    HRESULT __stdcall get_surface_level(FakeObject* in_texture_ptr, UINT, FakeObject** out_surface_ptr_ptr)
    {
        *out_surface_ptr_ptr = in_texture_ptr->surface_ptr;

        return 0;
    }

    HRESULT __stdcall get_viewport(FakeDevice* in_device_ptr, D3D9::D3DVIEWPORT9* out_viewport_ptr)
    {
        *out_viewport_ptr = in_device_ptr->viewport;

        return 0;
    }

    HRESULT __stdcall set_constants(FakeDevice* in_device_ptr, UINT, const float* in_data_ptr, UINT)
    {
        std::copy(in_data_ptr,
                  in_data_ptr + in_device_ptr->constant_fp32vec4.size(),
                  in_device_ptr->constant_fp32vec4.begin() );

        return 0;
    }

    HRESULT __stdcall set_depth_stencil_surface(FakeDevice*, FakeObject*)
    {
        return 0;
    }

    HRESULT __stdcall set_render_target(FakeDevice* in_device_ptr, DWORD, FakeObject* in_surface_ptr)
    {
        /* As the real device does. */
        in_device_ptr->render_target_ptr = in_surface_ptr;
        in_device_ptr->scissor_rect      = {0, 0, static_cast<LONG>(in_surface_ptr->width), static_cast<LONG>(in_surface_ptr->height)};
        in_device_ptr->viewport          = {0, 0, in_surface_ptr->width, in_surface_ptr->height, 0.0f, 1.0f};

        return 0;
    }

    HRESULT __stdcall set_scissor_rect(FakeDevice* in_device_ptr, const RECT* in_rect_ptr)
    {
        in_device_ptr->scissor_rect = *in_rect_ptr;

        return 0;
    }

    HRESULT __stdcall set_texture(FakeDevice* in_device_ptr, DWORD, void* in_texture_ptr)
    {
        in_device_ptr->texture_ptr = in_texture_ptr;

        return 0;
    }

    HRESULT __stdcall set_viewport(FakeDevice* in_device_ptr, const D3D9::D3DVIEWPORT9* in_viewport_ptr)
    {
        in_device_ptr->viewport = *in_viewport_ptr;

        return 0;
    }

    HRESULT __stdcall stretch_rect(FakeDevice* in_device_ptr, void* in_source_ptr, const RECT* in_source_rect_ptr, void* in_destination_ptr, const RECT* in_destination_rect_ptr, DWORD)
    {
        in_device_ptr->copy_vec.push_back({in_destination_ptr,
                                           (in_destination_rect_ptr != nullptr) ? in_destination_rect_ptr->left : 0,
                                           in_source_ptr,
                                           (in_source_rect_ptr != nullptr) ? in_source_rect_ptr->left : 0});

        return 0;
    }

    class D3D9EyeRendererTest : public ::testing::Test
    {
    protected:
        typedef APIInterceptor::APIFunctionArgument Argument;

        void SetUp() override
        {
            g_object_vtable_array.fill(nullptr);
            m_device_vtable_array.fill(nullptr);

            /* The numbers of the methods of a surface and of a texture do not collide where both are used here. */
            g_object_vtable_array.at(1)                                                      = reinterpret_cast<void*>(&count_references);
            g_object_vtable_array.at(2)                                                      = reinterpret_cast<void*>(&count_references);
            g_object_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETCONTAINER)      = reinterpret_cast<void*>(&get_container);
            g_object_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)           = reinterpret_cast<void*>(&get_description);
            g_object_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETLEVELCOUNT)     = reinterpret_cast<void*>(&get_level_count);
            g_object_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL)   = reinterpret_cast<void*>(&get_surface_level);

            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATERENDERTARGET)       = reinterpret_cast<void*>(&create_render_target);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATETEXTURE)            = reinterpret_cast<void*>(&create_texture);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE)     = reinterpret_cast<void*>(&draw_indexed_primitive);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETBACKBUFFER)            = reinterpret_cast<void*>(&get_back_buffer);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE)   = reinterpret_cast<void*>(&get_depth_stencil_surface);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETPIXELSHADER)           = reinterpret_cast<void*>(&get_shader);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETSCISSORRECT)           = reinterpret_cast<void*>(&get_scissor_rect);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVERTEXSHADER)          = reinterpret_cast<void*>(&get_shader);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF) = reinterpret_cast<void*>(&get_constants);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVIEWPORT)              = reinterpret_cast<void*>(&get_viewport);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE)   = reinterpret_cast<void*>(&set_depth_stencil_surface);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETRENDERTARGET)          = reinterpret_cast<void*>(&set_render_target);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETSCISSORRECT)           = reinterpret_cast<void*>(&set_scissor_rect);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETTEXTURE)               = reinterpret_cast<void*>(&set_texture);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF) = reinterpret_cast<void*>(&set_constants);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVIEWPORT)              = reinterpret_cast<void*>(&set_viewport);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_STRETCHRECT)              = reinterpret_cast<void*>(&stretch_rect);

            m_device.back_buffer.height     = EYE_HEIGHT;
            m_device.back_buffer.vtable_ptr = g_object_vtable_array.data();
            m_device.back_buffer.width      = EYE_WIDTH;
            m_device.vtable_ptr             = m_device_vtable_array.data();
        }

        /* Makes the call as the application would: the device gets it unless the renderer has made it. */
        void call(const APIInterceptor::APIFunction& in_function,
                  const std::vector<Argument>&       in_argument_vec,
                  const std::function<void()>&       in_device_func)
        {
            const uint32_t n_arguments = static_cast<uint32_t>(in_argument_vec.size() );
            const bool     is_passed   = m_renderer_ptr->on_pre(in_function,
                                                                n_arguments,
                                                                in_argument_vec.data() );

            if (is_passed)
            {
                in_device_func();
            }

            if (Stereo::ConverterDLL::D3D9EyeRenderer::is_followed_after_the_call(in_function) )
            {
                m_renderer_ptr->on_post(in_function,
                                        in_argument_vec.data(),
                                        0); /* in_hresult */
            }
        }

        void copy(FakeObject* in_source_ptr,
                  FakeObject* in_destination_ptr)
        {
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT,
                 {pointer(&m_device), pointer(in_source_ptr), pointer(nullptr), pointer(in_destination_ptr), pointer(nullptr), Argument::create_u32(0)},
                 [&]()
                 {
                     stretch_rect(&m_device, in_source_ptr, nullptr, in_destination_ptr, nullptr, 0);
                 });
        }

        void create_device(const Analysis::Recipe::LiveAnalysisKind& in_analysis_kind)
        {
            Analysis::Recipe::Recipe recipe;

            recipe.live_analysis_kind                      = in_analysis_kind;
            recipe.shader_edit_set.eye_shift_binding.index = SHIFT_REGISTER;
            recipe.shader_edit_set.is_enabled              = true;

            /* The converter ends the application here, so this does not return either. */
            const auto fail_func = [](const std::string& in_message)
            {
                throw std::runtime_error(in_message);
            };

            m_renderer_ptr.reset(new Stereo::ConverterDLL::D3D9EyeRenderer(recipe,
                                                                           fail_func) );

            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE,
                 {pointer(nullptr), Argument::create_u32(0), Argument::create_u32(0), pointer(nullptr), Argument::create_u32(0), pointer(nullptr), pointer(&m_device)},
                 []()
                 {
                 });

            m_picture_ptr = m_device.render_target_ptr;
        }

        void draw()
        {
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE,
                 {pointer(&m_device), Argument::create_u32(4), Argument::create_i32(0), Argument::create_u32(0), Argument::create_u32(3), Argument::create_u32(0), Argument::create_u32(1)},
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

        void present()
        {
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_PRESENT,
                 {pointer(&m_device), pointer(nullptr), pointer(nullptr), pointer(nullptr), pointer(nullptr)},
                 []()
                 {
                 });
        }

        void set_target(FakeObject* in_surface_ptr)
        {
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERTARGET,
                 {pointer(&m_device), Argument::create_u32(0), pointer(in_surface_ptr)},
                 []()
                 {
                 });
        }

        void use_texture(FakeObject* in_texture_ptr)
        {
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETTEXTURE,
                 {pointer(&m_device), Argument::create_u32(0), pointer(in_texture_ptr)},
                 [&]()
                 {
                     set_texture(&m_device, 0, in_texture_ptr);
                 });
        }

        static Argument pointer(const void* in_ptr)
        {
            return Argument::create_void_ptr(in_ptr);
        }

        FakeDevice                                             m_device;
        std::array<void*, 119>                                 m_device_vtable_array;
        void*                                                  m_picture_ptr = nullptr; /* the surface of both eyes */
        std::unique_ptr<Stereo::ConverterDLL::D3D9EyeRenderer> m_renderer_ptr;
    };
}

TEST_F(D3D9EyeRendererTest, ADrawToTheBackBufferIsMadeForEachEyeAndTheNextOneStartsWithTheSameEye)
{
    create_device(Analysis::Recipe::LiveAnalysisKind::SHADERS);
    draw         ();
    draw         ();

    const std::array<DWORD, 4> expected_x_array = {0, EYE_WIDTH, EYE_WIDTH, 0};

    ASSERT_EQ(m_device.draw_vec.size(),
              expected_x_array.size() );

    for (size_t n_draw = 0;
                n_draw < expected_x_array.size();
              ++n_draw)
    {
        EXPECT_EQ(m_device.draw_vec.at(n_draw).render_target_ptr,
                  m_picture_ptr);
        EXPECT_EQ(m_device.draw_vec.at(n_draw).viewport_x,
                  expected_x_array.at(n_draw) );
    }

    EXPECT_NE(m_picture_ptr,
              static_cast<void*>(&m_device.back_buffer) );
}

TEST_F(D3D9EyeRendererTest, ACopyOfThePictureIsMadeForEachEyeAndEachEyeSamplesItsOwn)
{
    create_device(Analysis::Recipe::LiveAnalysisKind::SHADERS);

    FakeObject* const texture_ptr = make_texture_ptr(&m_device,
                                                     512,
                                                     512);

    use_texture(texture_ptr);
    copy       (&m_device.back_buffer,
                 texture_ptr->surface_ptr);
    draw       ();

    /* The first copy gives the new twin what the texture has. */
    ASSERT_EQ(m_device.copy_vec.size(),
              3u);
    EXPECT_EQ(m_device.copy_vec.at(1).source_ptr,
              m_picture_ptr);
    EXPECT_EQ(m_device.copy_vec.at(1).source_x,
              0);
    EXPECT_EQ(m_device.copy_vec.at(1).destination_ptr,
              static_cast<void*>(texture_ptr->surface_ptr) );
    EXPECT_EQ(m_device.copy_vec.at(2).source_x,
              static_cast<LONG>(EYE_WIDTH) );
    EXPECT_NE(m_device.copy_vec.at(2).destination_ptr,
              static_cast<void*>(texture_ptr->surface_ptr) );

    ASSERT_EQ(m_device.draw_vec.size(),
              2u);
    EXPECT_EQ(m_device.draw_vec.at(0).texture_ptr,
              static_cast<void*>(texture_ptr) );
    EXPECT_NE(m_device.draw_vec.at(1).texture_ptr,
              static_cast<void*>(texture_ptr) );
    EXPECT_NE(m_device.draw_vec.at(1).texture_ptr,
              nullptr);
    EXPECT_EQ(m_renderer_ptr->get_statistics().n_twins,
              1u);
}

TEST_F(D3D9EyeRendererTest, ADrawToAnotherTargetIsMadeOnce)
{
    create_device(Analysis::Recipe::LiveAnalysisKind::SHADERS);

    FakeObject* const texture_ptr = make_texture_ptr(&m_device,
                                                     512,
                                                     512);

    draw      ();
    set_target(texture_ptr->surface_ptr);
    draw      ();
    set_target(&m_device.back_buffer);
    draw      ();

    ASSERT_EQ(m_device.draw_vec.size(),
              5u);
    EXPECT_EQ(m_device.draw_vec.at(2).render_target_ptr,
              static_cast<void*>(texture_ptr->surface_ptr) );
    EXPECT_EQ(m_device.draw_vec.at(2).viewport_x,
              0u);
    EXPECT_EQ(m_device.draw_vec.at(3).render_target_ptr,
              m_picture_ptr);
    EXPECT_EQ(m_device.draw_vec.at(4).viewport_x,
              EYE_WIDTH);
}

TEST_F(D3D9EyeRendererTest, TheApplicationSeesItsOwnViewportAndTheRightEyeGetsItMoved)
{
    D3D9::D3DVIEWPORT9 seen_viewport = {};
    D3D9::D3DVIEWPORT9 viewport      = {100, 128, 200, 300, 0.0f, 1.0f};

    create_device(Analysis::Recipe::LiveAnalysisKind::SHADERS);
    draw         ();

    call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT,
         {pointer(&m_device), pointer(&viewport)},
         [&]()
         {
             set_viewport(&m_device, &viewport);
         });

    draw();

    /* The device has the viewport of the right eye now. */
    call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVIEWPORT,
         {pointer(&m_device), pointer(&seen_viewport)},
         [&]()
         {
             get_viewport(&m_device, &seen_viewport);
         });

    ASSERT_EQ(m_device.draw_vec.size(),
              4u);
    EXPECT_EQ(m_device.draw_vec.at(2).viewport_x,
              viewport.X);
    EXPECT_EQ(m_device.draw_vec.at(3).viewport_x,
              viewport.X + EYE_WIDTH);
    EXPECT_EQ(seen_viewport.X,
              viewport.X);
}

TEST_F(D3D9EyeRendererTest, ThePictureOfTheLeftEyeIsInTheWindow)
{
    create_device(Analysis::Recipe::LiveAnalysisKind::SHADERS);
    present      ();

    ASSERT_EQ(m_device.copy_vec.size(),
              1u);
    EXPECT_EQ(m_device.copy_vec.at(0).source_ptr,
              m_picture_ptr);
    EXPECT_EQ(m_device.copy_vec.at(0).source_x,
              0);
    EXPECT_EQ(m_device.copy_vec.at(0).destination_ptr,
              static_cast<void*>(&m_device.back_buffer) );
}

TEST_F(D3D9EyeRendererTest, WhatItCannotFollowEndsTheApplication)
{
    const auto create_with_calls_func = [&]()
    {
        create_device(Analysis::Recipe::LiveAnalysisKind::CALLS);
    };
    const auto draw_from_memory_func  = [&]()
    {
        call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVEUP,
             {pointer(&m_device)},
             []()
             {
             });
    };
    const auto present_func           = [&]()
    {
        present();
    };
    const auto update_texture_func    = [&]()
    {
        call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATETEXTURE,
             {pointer(&m_device), pointer(nullptr), pointer(m_device.object_ptr_vec.at(2).get() )},
             []()
             {
             });
    };

    EXPECT_NE(get_failure(create_with_calls_func).find("live_analysis"),
              std::string::npos);

    create_device(Analysis::Recipe::LiveAnalysisKind::SHADERS);

    EXPECT_NE(get_failure(draw_from_memory_func).find("DrawPrimitiveUP"),
              std::string::npos);

    /* Objects 1 and 2 are the surface and the texture: the picture of both eyes is object 0. */
    FakeObject* const texture_ptr = make_texture_ptr(&m_device,
                                                     512,
                                                     512);

    ASSERT_EQ(texture_ptr,
              m_device.object_ptr_vec.at(2).get() );
    EXPECT_EQ(get_failure(update_texture_func),
              "");

    copy(&m_device.back_buffer,
          texture_ptr->surface_ptr);

    EXPECT_NE(get_failure(update_texture_func).find("writes from memory to a copy of its picture"),
              std::string::npos);

    /* The application writes the constant that holds the shift. */
    draw();

    EXPECT_EQ(get_failure(present_func),
              "");

    m_device.constant_fp32vec4.at(0) = 5.0f;

    EXPECT_NE(get_failure(present_func).find("vertex shader constant c255"),
              std::string::npos);
}
