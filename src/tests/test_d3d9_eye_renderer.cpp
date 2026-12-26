/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for D3D9EyeRenderer: which draws and copies the device is given for the calls of an application. A device that writes down what it is asked for stands for the one of
 * Direct3D 9; its back buffer has 1024x768 pixels, so the right eye starts at x 1024. What it draws is as far away as the test says.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/shader_bytecode_patcher.h"
#include "common/callbacks.h"
#include "D3D9/d3d9_eye_renderer.h"
#include "D3D9/d3d9_scene_depth_reader.h"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <vector>

namespace
{
    namespace D3D9 = Interception::Hooks::D3D9;

    constexpr UINT EYE_HEIGHT     = 768;
    constexpr UINT EYE_WIDTH      = 1024;
    constexpr UINT FIXED_HEIGHT   = 256; /* of the part of the picture that does not follow it */
    constexpr UINT FIXED_WIDTH    = 512;
    constexpr UINT LARGE_BAR_HEIGHT    = 256; /* of the bar above the picture, in the target of LARGE_TARGET_EXTENT */
    constexpr UINT LARGE_TARGET_EXTENT = 2048;
    constexpr UINT N_COMPONENTS   = 4;   /* of a shader constant */
    constexpr UINT N_CONSTANTS    = 256;
    constexpr UINT SHIFT_REGISTER = 255;

    /* The depth range of the camera, and how much farther than the nearest thing of the scene its farthest one is. */
    constexpr float FARTHEST_TO_NEAREST = 10.0f;
    constexpr float FAR_PLANE           = 1000.0f;
    constexpr float NEAR_PLANE          = 1.0f;
    constexpr float Z_SCALE             = FAR_PLANE / (FAR_PLANE - NEAR_PLANE);
    constexpr float Z_SHIFT             = -NEAR_PLANE * Z_SCALE;

    const std::vector<uint32_t> VERTEX_SHADER_CODE_VEC = {0xFFFE0200u, 1, 0x0000FFFFu};

    struct FakeDevice;

    /* A surface, a texture with one surface, a shader or a state block. */
    struct FakeObject
    {
        void**             vtable_ptr    = nullptr; /* must be the first member                       */
        FakeObject*        container_ptr = nullptr; /* of a surface: its texture                      */
        std::vector<float> depth_f32_vec;           /* of a surface in the memory of the processor    */
        FakeDevice*        device_ptr    = nullptr;
        UINT               height        = 0;
        FakeObject*        surface_ptr   = nullptr; /* of a texture                                   */
        UINT               width         = 0;
    };

    struct Copy
    {
        void* destination_ptr;
        RECT  destination_rect;
        void* source_ptr;
        RECT  source_rect;
    };

    struct Draw
    {
        void*                render_target_ptr;
        std::array<float, 4> shift_fp32vec4;
        void*                texture_ptr;
        D3D9::D3DVIEWPORT9   viewport;
    };

    struct Fill
    {
        void* surface_ptr;
        RECT  rect;
    };

    /* What a state block keeps. */
    struct State
    {
        RECT               scissor_rect = {};
        void*              texture_ptr  = nullptr; /* of sampler 0 */
        D3D9::D3DVIEWPORT9 viewport     = {};
    };

    struct FakeDevice
    {
        void**                                        vtable_ptr        = nullptr; /* must be the first member */
        FakeObject                                    back_buffer;
        std::array<float, N_CONSTANTS * N_COMPONENTS> constant_f32vec   = {};
        std::vector<Copy>                             copy_vec;
        std::vector<Draw>                             draw_vec;
        std::vector<Fill>                             fill_vec;
        float                                         nearest_distance  = 0.0f;    /* of what is in the depth buffer */
        std::vector<std::unique_ptr<FakeObject>>      object_ptr_vec;
        FakeObject*                                   render_target_ptr = nullptr;
        State                                         saved_state;
        State                                         state;
    };

    /* Built by the test. Surfaces in the memory of the processor and state blocks have the second table, all other objects the first one. */
    std::array<void*, 32> g_object_vtable_array;
    std::array<void*, 32> g_memory_vtable_array;

    FakeObject* make_object_ptr(FakeDevice* in_device_ptr,
                                const UINT& in_width,
                                const UINT& in_height)
    {
        in_device_ptr->object_ptr_vec.emplace_back(new FakeObject() );

        FakeObject* const result_ptr = in_device_ptr->object_ptr_vec.back().get();

        result_ptr->device_ptr = in_device_ptr;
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

    HRESULT __stdcall apply_state_block(FakeObject* in_state_block_ptr)
    {
        in_state_block_ptr->device_ptr->state = in_state_block_ptr->device_ptr->saved_state;

        return 0;
    }

    HRESULT __stdcall begin_or_end_scene(FakeDevice*)
    {
        return 0;
    }

    HRESULT __stdcall capture_state_block(FakeObject* in_state_block_ptr)
    {
        in_state_block_ptr->device_ptr->saved_state = in_state_block_ptr->device_ptr->state;

        return 0;
    }

    unsigned long __stdcall count_references(void* in_object_ptr)
    {
        (void) in_object_ptr;

        return 1;
    }

    HRESULT __stdcall color_fill(FakeDevice* in_device_ptr, void* in_surface_ptr, const RECT* in_rect_ptr, DWORD)
    {
        in_device_ptr->fill_vec.push_back({in_surface_ptr,
                                           (in_rect_ptr != nullptr) ? *in_rect_ptr : RECT()});

        return 0;
    }

    HRESULT __stdcall create_memory_surface(FakeDevice* in_device_ptr, UINT in_width, UINT in_height, DWORD, DWORD, FakeObject** out_surface_ptr_ptr, HANDLE*)
    {
        *out_surface_ptr_ptr = make_object_ptr(in_device_ptr,
                                               in_width,
                                               in_height);

        (*out_surface_ptr_ptr)->vtable_ptr = g_memory_vtable_array.data();

        return 0;
    }

    HRESULT __stdcall create_render_target(FakeDevice* in_device_ptr, UINT in_width, UINT in_height, DWORD, DWORD, DWORD, BOOL, FakeObject** out_surface_ptr_ptr, HANDLE*)
    {
        *out_surface_ptr_ptr = make_object_ptr(in_device_ptr,
                                               in_width,
                                               in_height);

        return 0;
    }

    HRESULT __stdcall create_shader(FakeDevice* in_device_ptr, const DWORD*, FakeObject** out_shader_ptr_ptr)
    {
        *out_shader_ptr_ptr = make_object_ptr(in_device_ptr,
                                              0,  /* in_width  */
                                              0); /* in_height */

        return 0;
    }

    HRESULT __stdcall create_state_block(FakeDevice* in_device_ptr, DWORD, FakeObject** out_state_block_ptr_ptr)
    {
        *out_state_block_ptr_ptr = make_object_ptr(in_device_ptr,
                                                   0,  /* in_width  */
                                                   0); /* in_height */

        (*out_state_block_ptr_ptr)->vtable_ptr = g_memory_vtable_array.data();

        return 0;
    }

    HRESULT __stdcall create_texture(FakeDevice* in_device_ptr, UINT in_width, UINT in_height, UINT, DWORD, DWORD, DWORD, FakeObject** out_texture_ptr_ptr, HANDLE*)
    {
        *out_texture_ptr_ptr = make_texture_ptr(in_device_ptr,
                                                in_width,
                                                in_height);

        return 0;
    }

    /* The renderer draws from memory only to make its small copy of the depth buffer. */
    HRESULT __stdcall draw_from_memory(FakeDevice*, DWORD, UINT, const void*, UINT)
    {
        return 0;
    }

    HRESULT __stdcall draw_indexed_primitive(FakeDevice* in_device_ptr, DWORD, INT, UINT, UINT, UINT, UINT)
    {
        const float* const shift_ptr = in_device_ptr->constant_f32vec.data() + SHIFT_REGISTER * N_COMPONENTS;

        in_device_ptr->draw_vec.push_back({in_device_ptr->render_target_ptr,
                                           {shift_ptr[0], shift_ptr[1], shift_ptr[2], shift_ptr[3]},
                                           in_device_ptr->state.texture_ptr,
                                           in_device_ptr->state.viewport});

        return 0;
    }

    HRESULT __stdcall get_back_buffer(FakeDevice* in_device_ptr, UINT, UINT, DWORD, FakeObject** out_surface_ptr_ptr)
    {
        *out_surface_ptr_ptr = &in_device_ptr->back_buffer;

        return 0;
    }

    HRESULT __stdcall get_constants(FakeDevice* in_device_ptr, UINT in_first_constant, float* out_data_ptr, UINT in_n_constants)
    {
        std::copy_n(in_device_ptr->constant_f32vec.data() + in_first_constant * N_COMPONENTS,
                    in_n_constants * N_COMPONENTS,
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

    HRESULT __stdcall get_device_capabilities(FakeDevice*, D3D9::D3DCAPS9* out_capabilities_ptr)
    {
        constexpr DWORD MAX_EXTENT = 16384;

        *out_capabilities_ptr                  = {};
        out_capabilities_ptr->MaxTextureHeight = MAX_EXTENT;
        out_capabilities_ptr->MaxTextureWidth  = MAX_EXTENT;

        return 0;
    }

    DWORD __stdcall get_level_count(FakeObject*)
    {
        return 1;
    }

    HRESULT __stdcall get_render_target(FakeDevice* in_device_ptr, DWORD in_n_target, FakeObject** out_surface_ptr_ptr)
    {
        *out_surface_ptr_ptr = (in_n_target == 0) ? in_device_ptr->render_target_ptr
                                                  : nullptr;

        return (*out_surface_ptr_ptr != nullptr) ? 0
                                                 : E_FAIL;
    }

    /* The only target that is read is the small copy of the depth buffer: the scene in it goes from the nearest to the farthest distance, pixel by pixel. */
    HRESULT __stdcall get_render_target_data(FakeDevice* in_device_ptr, FakeObject* in_target_ptr, FakeObject* in_memory_surface_ptr)
    {
        const size_t n_pixels = static_cast<size_t>(in_target_ptr->width) * in_target_ptr->height;

        in_memory_surface_ptr->depth_f32_vec.resize(n_pixels);

        for (size_t n_pixel = 0;
                    n_pixel < n_pixels;
                  ++n_pixel)
        {
            const float fraction = static_cast<float>(n_pixel) / static_cast<float>(n_pixels - 1);
            const float distance = in_device_ptr->nearest_distance * (1.0f + (FARTHEST_TO_NEAREST - 1.0f) * fraction);

            in_memory_surface_ptr->depth_f32_vec.at(n_pixel) = Z_SCALE + Z_SHIFT / distance;
        }

        return 0;
    }

    HRESULT __stdcall get_scissor_rect(FakeDevice* in_device_ptr, RECT* out_rect_ptr)
    {
        *out_rect_ptr = in_device_ptr->state.scissor_rect;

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
        *out_viewport_ptr = in_device_ptr->state.viewport;

        return 0;
    }

    HRESULT __stdcall lock_rect(FakeObject* in_surface_ptr, D3D9::D3DLOCKED_RECT* out_locked_rect_ptr, const RECT*, DWORD)
    {
        out_locked_rect_ptr->pBits = in_surface_ptr->depth_f32_vec.data();
        out_locked_rect_ptr->Pitch = static_cast<INT>(in_surface_ptr->width * sizeof(float) );

        return 0;
    }

    HRESULT __stdcall set_constants(FakeDevice* in_device_ptr, UINT in_first_constant, const float* in_data_ptr, UINT in_n_constants)
    {
        std::copy_n(in_data_ptr,
                    in_n_constants * N_COMPONENTS,
                    in_device_ptr->constant_f32vec.data() + in_first_constant * N_COMPONENTS);

        return 0;
    }

    HRESULT __stdcall set_depth_stencil_surface(FakeDevice*, FakeObject*)
    {
        return 0;
    }

    HRESULT __stdcall set_render_state(FakeDevice*, DWORD, DWORD)
    {
        return 0;
    }

    HRESULT __stdcall set_render_target(FakeDevice* in_device_ptr, DWORD in_n_target, FakeObject* in_surface_ptr)
    {
        if (in_n_target == 0)
        {
            /* As the real device does. */
            in_device_ptr->render_target_ptr  = in_surface_ptr;
            in_device_ptr->state.scissor_rect = {0, 0, static_cast<LONG>(in_surface_ptr->width), static_cast<LONG>(in_surface_ptr->height)};
            in_device_ptr->state.viewport     = {0, 0, in_surface_ptr->width, in_surface_ptr->height, 0.0f, 1.0f};
        }

        return 0;
    }

    HRESULT __stdcall set_sampler_state(FakeDevice*, DWORD, DWORD, DWORD)
    {
        return 0;
    }

    HRESULT __stdcall set_scissor_rect(FakeDevice* in_device_ptr, const RECT* in_rect_ptr)
    {
        in_device_ptr->state.scissor_rect = *in_rect_ptr;

        return 0;
    }

    HRESULT __stdcall set_shader(FakeDevice*, void*)
    {
        return 0;
    }

    HRESULT __stdcall set_stream_source_frequency(FakeDevice*, UINT, UINT)
    {
        return 0;
    }

    HRESULT __stdcall set_texture(FakeDevice* in_device_ptr, DWORD, void* in_texture_ptr)
    {
        in_device_ptr->state.texture_ptr = in_texture_ptr;

        return 0;
    }

    HRESULT __stdcall set_vertex_format(FakeDevice*, DWORD)
    {
        return 0;
    }

    HRESULT __stdcall set_viewport(FakeDevice* in_device_ptr, const D3D9::D3DVIEWPORT9* in_viewport_ptr)
    {
        in_device_ptr->state.viewport = *in_viewport_ptr;

        return 0;
    }

    HRESULT __stdcall stretch_rect(FakeDevice* in_device_ptr, void* in_source_ptr, const RECT* in_source_rect_ptr, void* in_destination_ptr, const RECT* in_destination_rect_ptr, DWORD)
    {
        in_device_ptr->copy_vec.push_back({in_destination_ptr,
                                           (in_destination_rect_ptr != nullptr) ? *in_destination_rect_ptr : RECT(),
                                           in_source_ptr,
                                           (in_source_rect_ptr != nullptr) ? *in_source_rect_ptr : RECT()});

        return 0;
    }

    HRESULT __stdcall unlock_rect(FakeObject*)
    {
        return 0;
    }

    class D3D9EyeRendererTest : public ::testing::Test
    {
    protected:
        typedef APIInterceptor::APIFunctionArgument Argument;

        void SetUp() override
        {
            g_memory_vtable_array.fill(nullptr);
            g_object_vtable_array.fill(nullptr);
            m_device_vtable_array.fill(nullptr);

            g_memory_vtable_array.at(1)                                               = reinterpret_cast<void*>(&count_references);
            g_memory_vtable_array.at(2)                                               = reinterpret_cast<void*>(&count_references);
            g_memory_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSTATEBLOCK9_APPLY)   = reinterpret_cast<void*>(&apply_state_block);
            g_memory_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSTATEBLOCK9_CAPTURE) = reinterpret_cast<void*>(&capture_state_block);
            g_memory_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_LOCKRECT)   = reinterpret_cast<void*>(&lock_rect);
            g_memory_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_UNLOCKRECT) = reinterpret_cast<void*>(&unlock_rect);

            /* The numbers of the methods of a surface and of a texture do not collide where both are used here. */
            g_object_vtable_array.at(1)                                                      = reinterpret_cast<void*>(&count_references);
            g_object_vtable_array.at(2)                                                      = reinterpret_cast<void*>(&count_references);
            g_object_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETCONTAINER)      = reinterpret_cast<void*>(&get_container);
            g_object_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)           = reinterpret_cast<void*>(&get_description);
            g_object_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETLEVELCOUNT)     = reinterpret_cast<void*>(&get_level_count);
            g_object_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL)   = reinterpret_cast<void*>(&get_surface_level);

            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_BEGINSCENE)                  = reinterpret_cast<void*>(&begin_or_end_scene);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_COLORFILL)                   = reinterpret_cast<void*>(&color_fill);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE) = reinterpret_cast<void*>(&create_memory_surface);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEPIXELSHADER)           = reinterpret_cast<void*>(&create_shader);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATERENDERTARGET)          = reinterpret_cast<void*>(&create_render_target);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATESTATEBLOCK)            = reinterpret_cast<void*>(&create_state_block);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATETEXTURE)               = reinterpret_cast<void*>(&create_texture);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEVERTEXSHADER)          = reinterpret_cast<void*>(&create_shader);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE)        = reinterpret_cast<void*>(&draw_indexed_primitive);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_DRAWPRIMITIVEUP)             = reinterpret_cast<void*>(&draw_from_memory);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_ENDSCENE)                    = reinterpret_cast<void*>(&begin_or_end_scene);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETBACKBUFFER)               = reinterpret_cast<void*>(&get_back_buffer);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE)      = reinterpret_cast<void*>(&get_depth_stencil_surface);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETDEVICECAPS)               = reinterpret_cast<void*>(&get_device_capabilities);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETPIXELSHADER)              = reinterpret_cast<void*>(&get_shader);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETRENDERTARGET)             = reinterpret_cast<void*>(&get_render_target);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETRENDERTARGETDATA)         = reinterpret_cast<void*>(&get_render_target_data);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETSCISSORRECT)              = reinterpret_cast<void*>(&get_scissor_rect);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVERTEXSHADER)             = reinterpret_cast<void*>(&get_shader);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF)    = reinterpret_cast<void*>(&get_constants);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVIEWPORT)                 = reinterpret_cast<void*>(&get_viewport);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE)      = reinterpret_cast<void*>(&set_depth_stencil_surface);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETFVF)                      = reinterpret_cast<void*>(&set_vertex_format);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETPIXELSHADER)              = reinterpret_cast<void*>(&set_shader);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETRENDERSTATE)              = reinterpret_cast<void*>(&set_render_state);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETRENDERTARGET)             = reinterpret_cast<void*>(&set_render_target);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETSAMPLERSTATE)             = reinterpret_cast<void*>(&set_sampler_state);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETSCISSORRECT)              = reinterpret_cast<void*>(&set_scissor_rect);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETSTREAMSOURCEFREQ)         = reinterpret_cast<void*>(&set_stream_source_frequency);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETTEXTURE)                  = reinterpret_cast<void*>(&set_texture);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADER)             = reinterpret_cast<void*>(&set_shader);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF)    = reinterpret_cast<void*>(&set_constants);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVIEWPORT)                 = reinterpret_cast<void*>(&set_viewport);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_STRETCHRECT)                 = reinterpret_cast<void*>(&stretch_rect);

            m_device.back_buffer.device_ptr = &m_device;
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

            if (m_renderer_ptr->is_followed_after_the_call(in_function) )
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
            Analysis::Recipe::PictureArea   area;
            Analysis::Recipe::Recipe        recipe;
            Analysis::Recipe::EditedShader  shader;
            Analysis::Recipe::RenderTexture texture;

            shader.code_hash = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(VERTEX_SHADER_CODE_VEC);

            /* The lists for a larger picture: all of it, a part that stays as it is, and a texture that gets larger. */
            area.height = EYE_HEIGHT;
            area.mode   = Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;
            area.width  = EYE_WIDTH;

            recipe.picture_resolution.area_vec.push_back(area);

            area.height = FIXED_HEIGHT;
            area.mode   = Analysis::Recipe::ResolutionMode::FIXED;
            area.width  = FIXED_WIDTH;

            recipe.picture_resolution.area_vec.push_back(area);

            texture.height = EYE_HEIGHT;
            texture.mode   = Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;
            texture.width  = EYE_WIDTH;

            recipe.picture_resolution.asked_height       = EYE_HEIGHT;
            recipe.picture_resolution.asked_width        = EYE_WIDTH;
            recipe.picture_resolution.is_enabled         = m_has_resolution_lists;
            recipe.picture_resolution.render_texture_vec = {texture};

            recipe.comfort.measures_depth                                = true;
            recipe.live_analysis_kind                                    = in_analysis_kind;
            recipe.shader_edit_set.eye_shift_binding.index               = SHIFT_REGISTER;
            recipe.shader_edit_set.is_enabled                            = true;
            recipe.shader_edit_set.position_matrix_map[shader.code_hash] = Analysis::APIDumpAnalysis::ShaderPositionMatrix();
            recipe.shader_edit_set.shader_vec                            = {shader};

            /* The converter ends the application here, so this does not return either. */
            const auto fail_func = [](const std::string& in_message)
            {
                throw std::runtime_error(in_message);
            };

            const auto log_func = [this](const std::string& in_message)
            {
                m_log_vec.push_back(in_message);
            };

            m_renderer_ptr.reset(new Stereo::ConverterDLL::D3D9EyeRenderer(recipe,
                                                                           fail_func,
                                                                           log_func) );
            m_renderer_ptr->set_target_eye_size(m_target_width,
                                                m_target_height);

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

        /* The camera has the horizontal scale, and the nearest thing that the following draws put into the depth buffer is at the distance. */
        void use_camera(const float& in_x_scale,
                        const float& in_nearest_distance)
        {
            /* What the constants 0 to 3 make of a position are the x, y, z and w of clip space. */
            const std::array<float, 16> matrix_f32vec = {in_x_scale, 0.0f, 0.0f,    0.0f,
                                                         0.0f,       1.0f, 0.0f,    0.0f,
                                                         0.0f,       0.0f, Z_SCALE, Z_SHIFT,
                                                         0.0f,       0.0f, 1.0f,    0.0f};

            std::copy(matrix_f32vec.begin(),
                      matrix_f32vec.end  (),
                      m_device.constant_f32vec.begin() );

            m_device.nearest_distance = in_nearest_distance;
        }

        void use_depth_buffer()
        {
            FakeObject* const surface_ptr = make_object_ptr(&m_device,
                                                            EYE_WIDTH,
                                                            EYE_HEIGHT);

            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE,
                 {pointer(&m_device), pointer(surface_ptr)},
                 []()
                 {
                 });
        }

        /* Makes the picture twice as large, in an image for the eye that has bars above and below it. */
        void use_large_target()
        {
            m_target_height = LARGE_TARGET_EXTENT;
            m_target_width  = LARGE_TARGET_EXTENT;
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

        /* Creates the shader that the recipe lists, and sets it. */
        void use_vertex_shader()
        {
            const auto  code_chunk_id = APIInterceptor::register_data_chunk(VERTEX_SHADER_CODE_VEC.data(),
                                                                            static_cast<uint32_t>(VERTEX_SHADER_CODE_VEC.size() * sizeof(uint32_t) ));
            FakeObject* shader_ptr    = nullptr;

            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER,
                 {pointer(&m_device), pointer(VERTEX_SHADER_CODE_VEC.data() ), pointer(&shader_ptr), Argument::create_data_chunk_id(code_chunk_id)},
                 []()
                 {
                 });
            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER,
                 {pointer(&m_device), pointer(shader_ptr)},
                 []()
                 {
                 });

            APIInterceptor::release_data_chunk(code_chunk_id);
        }

        void use_viewport(const DWORD& in_x,
                          const DWORD& in_y,
                          const DWORD& in_width,
                          const DWORD& in_height)
        {
            const D3D9::D3DVIEWPORT9 viewport = {in_x, in_y, in_width, in_height, 0.0f, 1.0f};

            call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT,
                 {pointer(&m_device), pointer(&viewport)},
                 [&]()
                 {
                     set_viewport(&m_device, &viewport);
                 });
        }

        static Argument pointer(const void* in_ptr)
        {
            return Argument::create_void_ptr(in_ptr);
        }

        FakeDevice                                             m_device;
        std::array<void*, 119>                                 m_device_vtable_array;
        bool                                                   m_has_resolution_lists = true;
        std::vector<std::string>                               m_log_vec;
        void*                                                  m_picture_ptr = nullptr; /* the surface of both eyes */
        std::unique_ptr<Stereo::ConverterDLL::D3D9EyeRenderer> m_renderer_ptr;
        uint32_t                                               m_target_height = 0;
        uint32_t                                               m_target_width  = 0;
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
        EXPECT_EQ(m_device.draw_vec.at(n_draw).viewport.X,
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
    EXPECT_EQ(m_device.copy_vec.at(1).source_rect.left,
              0);
    EXPECT_EQ(m_device.copy_vec.at(1).destination_ptr,
              static_cast<void*>(texture_ptr->surface_ptr) );
    EXPECT_EQ(m_device.copy_vec.at(2).source_rect.left,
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
    EXPECT_EQ(m_renderer_ptr->get_statistics().n_eye_textures,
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
    EXPECT_EQ(m_device.draw_vec.at(2).viewport.X,
              0u);
    EXPECT_EQ(m_device.draw_vec.at(3).render_target_ptr,
              m_picture_ptr);
    EXPECT_EQ(m_device.draw_vec.at(4).viewport.X,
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
    EXPECT_EQ(m_device.draw_vec.at(2).viewport.X,
              viewport.X);
    EXPECT_EQ(m_device.draw_vec.at(3).viewport.X,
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
    EXPECT_EQ(m_device.copy_vec.at(0).source_rect.left,
              0);
    EXPECT_EQ(m_device.copy_vec.at(0).destination_ptr,
              static_cast<void*>(&m_device.back_buffer) );
}

TEST_F(D3D9EyeRendererTest, TheEyesAreShiftedToOppositeSidesWithTheCameraOfTheFrameBefore)
{
    constexpr float CONVERGENCE_DISTANCE = 50.0f;
    constexpr float EYE_SEPARATION       = 2.0f;
    constexpr float NEAREST_DISTANCE     = 10.0f;
    constexpr float X_SCALE              = 1.5f;

    create_device    (Analysis::Recipe::LiveAnalysisKind::SHADERS);
    use_depth_buffer ();
    use_vertex_shader();

    FakeObject* const texture_ptr = make_texture_ptr(&m_device,
                                                     512,
                                                     512);

    use_camera(X_SCALE,
               NEAREST_DISTANCE);
    draw      ();
    present   ();

    m_device.draw_vec.clear();

    m_renderer_ptr->set_eye_placement(EYE_SEPARATION,
                                      CONVERGENCE_DISTANCE);

    /* The camera zooms, which counts only for the next frame: all draws of a frame need the same shift. */
    use_camera(X_SCALE * 2.0f,
               NEAREST_DISTANCE);
    draw      ();
    draw      ();

    ASSERT_EQ(m_device.draw_vec.size(),
              4u);

    for (const auto& draw : m_device.draw_vec)
    {
        const float half_separation = (draw.viewport.X == 0) ? EYE_SEPARATION * 0.5f
                                                             : -EYE_SEPARATION * 0.5f;

        EXPECT_NEAR(draw.shift_fp32vec4.at(0),
                    half_separation * X_SCALE,
                    1.0e-4f);
        EXPECT_NEAR(draw.shift_fp32vec4.at(1),
                    -half_separation * X_SCALE / CONVERGENCE_DISTANCE,
                    1.0e-5f);
    }

    set_target(texture_ptr->surface_ptr);
    draw      ();

    EXPECT_EQ(m_device.draw_vec.back().shift_fp32vec4.at(0),
              0.0f);
    EXPECT_EQ(m_device.draw_vec.back().shift_fp32vec4.at(1),
              0.0f);
}

TEST_F(D3D9EyeRendererTest, TheDepthComesWithTheCameraThatItWasMeasuredWith)
{
    constexpr float NEAREST_DISTANCE       = 10.0f;
    constexpr float X_SCALE_OF_OTHER_DRAWS = 1.0f;
    constexpr float X_SCALE_OF_SCENE       = 2.5f;

    Stereo::Core::DepthRange                   depth_range;
    std::string                                error;
    bool                                       has_depth          = false;
    Stereo::Core::PixelRect                    picture;
    Analysis::APIDumpAnalysis::DrawProjection  projection;
    float                                      projection_x_scale = 0.0f;
    Stereo::ConverterDLL::D3D9SceneDepthReader reader            (true,  /* in_is_measuring  */
                                                                  0.0f); /* in_near_fraction */

    create_device   (Analysis::Recipe::LiveAnalysisKind::SHADERS);
    use_depth_buffer();

    FakeObject* const texture_ptr = make_texture_ptr(&m_device,
                                                     EYE_WIDTH,
                                                     EYE_HEIGHT);

    m_device.nearest_distance = NEAREST_DISTANCE;
    picture.height            = EYE_HEIGHT;
    picture.width             = EYE_WIDTH;
    projection.x_scale        = X_SCALE_OF_SCENE;
    projection.z_scale        = Z_SCALE;
    projection.z_shift        = Z_SHIFT;

    reader.on_scene_draw(projection,
                         picture);

    /* The other cameras of the frame make more draws, but it is not their depth that is measured. */
    projection.x_scale = X_SCALE_OF_OTHER_DRAWS;

    reader.on_scene_draw(projection,
                         picture);
    reader.on_scene_draw(projection,
                         picture);

    ASSERT_TRUE(reader.end_pass(reinterpret_cast<D3D9::IDirect3DDevice9*>(&m_device),
                                reinterpret_cast<D3D9::IDirect3DTexture9*>(texture_ptr),
                                EYE_WIDTH,
                                EYE_HEIGHT,
                                false, /* in_is_depth_unwritten */
                               &error) ) << error;

    ASSERT_TRUE(reader.end_frame(&error) ) << error;
    ASSERT_TRUE(reader.end_frame(&error) ) << error;

    has_depth = reader.take_frame_depth(&depth_range,
                                        &projection_x_scale);

    ASSERT_TRUE(has_depth);
    EXPECT_NEAR(depth_range.near_depth,
                NEAREST_DISTANCE,
                NEAREST_DISTANCE * 0.05f);
    EXPECT_EQ  (projection_x_scale,
                X_SCALE_OF_SCENE);

    reader.release();
}

TEST_F(D3D9EyeRendererTest, TheDepthOfAFrameIsReportedOneFrameLaterWithItsOwnCamera)
{
    const std::array<float, 3> nearest_distance_fp32vec3 = {10.0f, 20.0f, 30.0f};
    const std::array<float, 3> x_scale_fp32vec3          = {1.0f, 1.5f, 2.0f};

    create_device    (Analysis::Recipe::LiveAnalysisKind::SHADERS);
    use_depth_buffer ();
    use_vertex_shader();

    for (size_t n_frame = 0;
                n_frame < x_scale_fp32vec3.size();
              ++n_frame)
    {
        use_camera(x_scale_fp32vec3.at(n_frame),
                   nearest_distance_fp32vec3.at(n_frame) );
        draw      ();
        present   ();

        const auto report = m_renderer_ptr->take_frame_report();

        EXPECT_EQ(report.has_depth,
                  n_frame > 0) << n_frame;

        if (report.has_depth)
        {
            const float nearest_distance = nearest_distance_fp32vec3.at(n_frame - 1);

            EXPECT_NEAR(report.depth_range.far_depth,
                        nearest_distance * FARTHEST_TO_NEAREST,
                        nearest_distance * 0.2f) << n_frame;
            EXPECT_NEAR(report.depth_range.near_depth,
                        nearest_distance,
                        nearest_distance * 0.05f) << n_frame;
            EXPECT_NEAR(report.projection_x_scale,
                        x_scale_fp32vec3.at(n_frame - 1),
                        1.0e-4f) << n_frame;
        }
    }

    /* The small copy is made with the state of the application changed, which has to be back for the next draw. */
    m_device.draw_vec.clear();

    draw();

    ASSERT_EQ(m_device.draw_vec.size(),
              2u);
    EXPECT_EQ(m_device.draw_vec.at(0).render_target_ptr,
              m_picture_ptr);
    EXPECT_EQ(m_device.draw_vec.at(0).viewport.X + m_device.draw_vec.at(1).viewport.X,
              EYE_WIDTH);
}

TEST_F(D3D9EyeRendererTest, ASceneWithoutADepthBufferEndsTheApplication)
{
    const auto present_func = [&]()
    {
        present();
    };

    create_device    (Analysis::Recipe::LiveAnalysisKind::SHADERS);
    use_vertex_shader();
    use_camera       (1.0f,   /* in_x_scale          */
                      10.0f); /* in_nearest_distance */
    draw             ();

    EXPECT_NE(get_failure(present_func).find("without a depth buffer"),
              std::string::npos);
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

    m_device.constant_f32vec.at(SHIFT_REGISTER * N_COMPONENTS) = 5.0f;

    EXPECT_NE(get_failure(present_func).find("vertex shader constant c255"),
              std::string::npos);
}

TEST_F(D3D9EyeRendererTest, ThePictureIsEnlargedForALargerTargetAndTheApplicationDoesNotSeeIt)
{
    D3D9::D3DVIEWPORT9 seen_viewport = {};

    use_large_target();
    create_device   (Analysis::Recipe::LiveAnalysisKind::SHADERS);
    draw            ();

    call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVIEWPORT,
         {pointer(&m_device), pointer(&seen_viewport)},
         []()
         {
             FAIL() << "The device was asked, which has another viewport";
         });

    present();

    const auto* const picture_ptr = static_cast<const FakeObject*>(m_picture_ptr);

    EXPECT_EQ(picture_ptr->height,
              LARGE_TARGET_EXTENT);
    EXPECT_EQ(picture_ptr->width,
              LARGE_TARGET_EXTENT * 2);
    EXPECT_EQ(seen_viewport.Height,
              EYE_HEIGHT);
    EXPECT_EQ(seen_viewport.Width,
              EYE_WIDTH);
    EXPECT_EQ(m_log_vec.size(),
              2u);

    ASSERT_EQ(m_device.draw_vec.size(),
              2u);
    EXPECT_EQ(m_device.draw_vec.at(0).viewport.Height,
              EYE_HEIGHT * 2);
    EXPECT_EQ(m_device.draw_vec.at(0).viewport.Width,
              EYE_WIDTH * 2);
    EXPECT_EQ(m_device.draw_vec.at(0).viewport.X,
              0u);
    EXPECT_EQ(m_device.draw_vec.at(0).viewport.Y,
              LARGE_BAR_HEIGHT);
    EXPECT_EQ(m_device.draw_vec.at(1).viewport.X,
              LARGE_TARGET_EXTENT);

    /* Half a pixel of the larger picture is half as far as the application has it. */
    EXPECT_FLOAT_EQ(m_device.draw_vec.at(0).shift_fp32vec4.at(2),
                    -0.25f / EYE_WIDTH);
    EXPECT_FLOAT_EQ(m_device.draw_vec.at(0).shift_fp32vec4.at(3),
                    -0.25f / EYE_HEIGHT);

    /* The bars are made black once. */
    ASSERT_EQ(m_device.fill_vec.size(),
              1u);
    EXPECT_EQ(m_device.fill_vec.at(0).surface_ptr,
              m_picture_ptr);

    /* The window gets the picture without the bars. */
    ASSERT_EQ(m_device.copy_vec.size(),
              1u);
    EXPECT_EQ(m_device.copy_vec.at(0).source_rect.top,
              static_cast<LONG>(LARGE_BAR_HEIGHT) );
    EXPECT_EQ(m_device.copy_vec.at(0).source_rect.bottom,
              static_cast<LONG>(LARGE_BAR_HEIGHT + EYE_HEIGHT * 2) );
}

TEST_F(D3D9EyeRendererTest, AFixedPartOfALargerPictureKeepsItsSizeInTheCornerOfThePicture)
{
    use_large_target();
    create_device   (Analysis::Recipe::LiveAnalysisKind::SHADERS);
    use_viewport    (0,
                     0,
                     FIXED_WIDTH,
                     FIXED_HEIGHT);
    draw            ();

    ASSERT_EQ(m_device.draw_vec.size(),
              2u);
    EXPECT_EQ(m_device.draw_vec.at(0).viewport.Height,
              FIXED_HEIGHT);
    EXPECT_EQ(m_device.draw_vec.at(0).viewport.Width,
              FIXED_WIDTH);
    EXPECT_EQ(m_device.draw_vec.at(0).viewport.Y,
              LARGE_BAR_HEIGHT);
    EXPECT_EQ(m_device.draw_vec.at(0).shift_fp32vec4.at(2),
              0.0f);
    EXPECT_EQ(m_device.draw_vec.at(1).viewport.X,
              LARGE_TARGET_EXTENT);
}

TEST_F(D3D9EyeRendererTest, BothEyesSampleALargerTextureIfTheTextureFollowsThePicture)
{
    void* seen_texture_ptr = nullptr;

    use_large_target();
    create_device   (Analysis::Recipe::LiveAnalysisKind::SHADERS);

    FakeObject* const texture_ptr = make_texture_ptr(&m_device,
                                                     EYE_WIDTH,
                                                     EYE_HEIGHT);

    use_texture(texture_ptr);
    copy       (&m_device.back_buffer,
                 texture_ptr->surface_ptr);
    draw       ();

    call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETTEXTURE,
         {pointer(&m_device), Argument::create_u32(0), pointer(&seen_texture_ptr)},
         [&]()
         {
             seen_texture_ptr = m_device.state.texture_ptr;
         });

    /* The content of the texture for each eye, and the picture of each eye. */
    ASSERT_EQ(m_device.copy_vec.size(),
              4u);

    for (const size_t n_copy : {2, 3})
    {
        const Copy& eye_copy = m_device.copy_vec.at(n_copy);

        EXPECT_NE(eye_copy.destination_ptr,
                  static_cast<void*>(texture_ptr->surface_ptr) );
        EXPECT_EQ(eye_copy.destination_rect.bottom,
                  static_cast<LONG>(EYE_HEIGHT * 2) );
        EXPECT_EQ(eye_copy.destination_rect.right,
                  static_cast<LONG>(EYE_WIDTH * 2) );
        EXPECT_EQ(eye_copy.source_rect.top,
                  static_cast<LONG>(LARGE_BAR_HEIGHT) );
    }

    ASSERT_EQ(m_device.draw_vec.size(),
              2u);

    for (const auto& eye_draw : m_device.draw_vec)
    {
        const auto* const eye_texture_ptr = static_cast<const FakeObject*>(eye_draw.texture_ptr);

        EXPECT_NE(eye_texture_ptr,
                  texture_ptr);
        EXPECT_EQ(eye_texture_ptr->width,
                  EYE_WIDTH * 2);
    }

    EXPECT_NE(m_device.draw_vec.at(0).texture_ptr,
              m_device.draw_vec.at(1).texture_ptr);
    EXPECT_EQ(seen_texture_ptr,
              static_cast<void*>(texture_ptr) );
}

TEST_F(D3D9EyeRendererTest, WhatTheRecipeDoesNotSayAboutALargerPictureEndsTheApplication)
{
    use_large_target();
    create_device   (Analysis::Recipe::LiveAnalysisKind::SHADERS);

    FakeObject* const texture_ptr = make_texture_ptr(&m_device,
                                                     100,
                                                     50);

    const std::string area_error    = get_failure([&]() { use_viewport(1, 2, 300, 400); });
    const std::string texture_error = get_failure([&]() { set_target  (texture_ptr->surface_ptr); });

    EXPECT_NE(area_error.find("the part of 300 x 400 pixels at 1, 2"),
              std::string::npos) << area_error;
    EXPECT_NE(texture_error.find("a render texture of 100 x 50 pixels"),
              std::string::npos) << texture_error;
}

TEST_F(D3D9EyeRendererTest, NothingIsEnlargedWithoutTheListsOfTheRecipe)
{
    m_has_resolution_lists = false;

    use_large_target();
    create_device   (Analysis::Recipe::LiveAnalysisKind::SHADERS);

    EXPECT_FALSE(m_renderer_ptr->get_placement().is_changed() );
    EXPECT_EQ   (static_cast<const FakeObject*>(m_picture_ptr)->width,
                 EYE_WIDTH * 2);
    ASSERT_EQ   (m_log_vec.size(),
                 1u);
    EXPECT_NE   (m_log_vec.at(0).find("no resolution section"),
                 std::string::npos);
}
