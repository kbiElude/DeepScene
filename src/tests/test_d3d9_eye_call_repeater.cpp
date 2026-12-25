/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for D3D9EyeCallRepeater: the picture that each eye gets when an application draws into textures, reads them and computes with them. A device stands for the one of
 * Direct3D 9 whose surfaces hold a number instead of a picture: it depends on every call that wrote to the surface and on all that the call read.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/shader_bytecode_patcher.h"
#include "stereo/core/eye_shift_planner.h"
#include "stereo/D3D9/d3d9_eye_call_repeater.h"
#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <random>
#include <vector>

namespace
{
    namespace D3D9 = Interception::Hooks::D3D9;

    constexpr uint32_t CAMERA_REGISTER       = 16;
    constexpr float    CONVERGENCE_DISTANCE  = 10.0f;
    constexpr uint32_t DEPTH_FORMAT          = D3D9::D3DFMT_D24S8;
    constexpr float    EYE_SEPARATION        = 2.0f;
    constexpr uint32_t FULL_CLEAR            = 0x7; /* D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL */
    constexpr uint32_t N_METHODS             = 128;
    constexpr uint32_t PIXEL_SHIFT_REGISTER  = 100;
    constexpr uint32_t SPECIAL_EXTENT        = 512; /* of the target that the recipe has an exception for */
    constexpr uint32_t TARGET_EXTENT         = 256;
    constexpr uint32_t VERTEX_SAMPLER        = 257;
    constexpr uint32_t VERTEX_SHIFT_REGISTER = 255;
    constexpr float    X_SCALE               = 1.0f;

    typedef std::array<void*, N_METHODS> MethodTable;

    uint64_t mix(const uint64_t& in_a,
                 const uint64_t& in_b)
    {
        return (in_a ^ (in_b + 0x9e3779b97f4a7c15ull + (in_a << 6) + (in_a >> 2) ) ) * 0xff51afd7ed558ccdull;
    }

    struct FakeDevice;

    /* A surface or a texture with one surface. */
    struct FakeObject
    {
        void**                vtable_ptr    = nullptr; /* must be the first member           */
        FakeObject*           container_ptr = nullptr; /* of a surface: its texture          */
        D3D9::D3DSURFACE_DESC description   = {};
        FakeDevice*           device_ptr    = nullptr;
        DWORD                 n_levels      = 1;       /* of a texture                       */
        long                  n_references  = 1;
        uint64_t              picture       = 0;       /* of a surface                       */
        FakeObject*           surface_ptr   = nullptr; /* of a texture                       */
    };

    struct FakeShader
    {
        bool is_edited         = false; /* reads the constant of the pixel shift */
        bool is_target_filled  = false;
    };

    struct FakeDevice
    {
        void**                                    vtable_ptr         = nullptr; /* must be the first member */
        FakeObject*                               depth_ptr          = nullptr;
        bool                                      is_copy_refused    = false;
        uint32_t                                  n_copies           = 0;
        uint32_t                                  n_draws            = 0;
        uint32_t                                  n_target_changes   = 0;
        std::vector<std::unique_ptr<FakeObject> > object_ptr_vec;
        float                                     pixel_shift        = 0.0f;
        std::array<FakeObject*, 4>                render_target_array = {};
        std::map<DWORD, DWORD>                    state_map;
        MethodTable                               surface_table      = {};
        std::map<DWORD, FakeObject*>              texture_map;
        MethodTable                               texture_table      = {};
        float                                     vertex_shift       = 0.0f;
        D3D9::D3DVIEWPORT9                        viewport           = {};

        FakeObject* create_surface(const uint32_t& in_extent,
                                   const uint32_t& in_format,
                                   const DWORD&    in_usage)
        {
            static uint64_t n_garbage = 0;

            std::unique_ptr<FakeObject> object_ptr(new FakeObject() );
            FakeObject* const           result_ptr = object_ptr.get();

            result_ptr->description.Format = static_cast<D3D9::D3DFORMAT>(in_format);
            result_ptr->description.Height = in_extent;
            result_ptr->description.Usage  = in_usage;
            result_ptr->description.Width  = in_extent;
            result_ptr->device_ptr         = this;
            result_ptr->picture            = mix(++n_garbage, 77); /* what a new surface holds must not be seen */
            result_ptr->vtable_ptr         = surface_table.data();

            object_ptr_vec.push_back(std::move(object_ptr) );

            return result_ptr;
        }

        FakeObject* create_texture(const uint32_t& in_extent,
                                   const uint32_t& in_format,
                                   const DWORD&    in_usage)
        {
            FakeObject* const surface_ptr = create_surface(in_extent, in_format, in_usage);
            FakeObject* const result_ptr  = create_surface(in_extent, in_format, in_usage);

            result_ptr->surface_ptr    = surface_ptr;
            result_ptr->vtable_ptr     = texture_table.data();
            surface_ptr->container_ptr = result_ptr;

            return result_ptr;
        }
    };

    /* A surface of a texture shares the references of the texture. */
    long* get_reference_counter_ptr(FakeObject* in_object_ptr)
    {
        return (in_object_ptr->container_ptr != nullptr) ? &in_object_ptr->container_ptr->n_references
                                                         : &in_object_ptr->n_references;
    }

    unsigned long __stdcall add_reference(FakeObject* in_object_ptr)
    {
        return ++*get_reference_counter_ptr(in_object_ptr);
    }

    unsigned long __stdcall release(FakeObject* in_object_ptr)
    {
        long* const counter_ptr = get_reference_counter_ptr(in_object_ptr);

        EXPECT_GT(*counter_ptr, 0);

        return --*counter_ptr;
    }

    HRESULT __stdcall create_depth_buffer(FakeDevice* self, UINT in_width, UINT, D3D9::D3DFORMAT in_format, D3D9::D3DMULTISAMPLE_TYPE, DWORD, BOOL, FakeObject** out_surface_ptr_ptr, HANDLE*)
    {
        *out_surface_ptr_ptr = self->create_surface(in_width, in_format, D3D9::D3DUSAGE_DEPTHSTENCIL);

        return 0;
    }

    HRESULT __stdcall create_render_target(FakeDevice* self, UINT in_width, UINT, D3D9::D3DFORMAT in_format, D3D9::D3DMULTISAMPLE_TYPE, DWORD, BOOL, FakeObject** out_surface_ptr_ptr, HANDLE*)
    {
        *out_surface_ptr_ptr = self->create_surface(in_width, in_format, D3D9::D3DUSAGE_RENDERTARGET);

        return 0;
    }

    HRESULT __stdcall create_texture(FakeDevice* self, UINT in_width, UINT, UINT, DWORD in_usage, D3D9::D3DFORMAT in_format, D3D9::D3DPOOL, FakeObject** out_texture_ptr_ptr, HANDLE*)
    {
        *out_texture_ptr_ptr = self->create_texture(in_width, in_format, in_usage);

        return 0;
    }

    HRESULT __stdcall get_container(FakeObject* self, REFIID in_interface_id, void** out_container_ptr_ptr)
    {
        /* The first number of IID_IDirect3DTexture9. */
        constexpr unsigned long TEXTURE_INTERFACE_ID_START = 0x85C31227;

        const bool is_found = (self->container_ptr   != nullptr                    &&
                               in_interface_id.Data1 == TEXTURE_INTERFACE_ID_START);

        if (is_found)
        {
            add_reference(self->container_ptr);

            *out_container_ptr_ptr = self->container_ptr;
        }

        return (is_found) ? 0
                          : E_NOINTERFACE;
    }

    HRESULT __stdcall get_depth_buffer(FakeDevice* self, FakeObject** out_surface_ptr_ptr)
    {
        *out_surface_ptr_ptr = self->depth_ptr;

        add_reference(self->depth_ptr);

        return 0;
    }

    HRESULT __stdcall get_description(FakeObject* self, D3D9::D3DSURFACE_DESC* out_description_ptr)
    {
        *out_description_ptr = self->description;

        return 0;
    }

    DWORD __stdcall get_level_count(FakeObject* self)
    {
        return self->n_levels;
    }

    HRESULT __stdcall get_render_state(FakeDevice* self, D3D9::D3DRENDERSTATETYPE in_state, DWORD* out_value_ptr)
    {
        *out_value_ptr = self->state_map[in_state];

        return 0;
    }

    HRESULT __stdcall get_render_target(FakeDevice* self, DWORD in_n_target, FakeObject** out_surface_ptr_ptr)
    {
        *out_surface_ptr_ptr = self->render_target_array.at(in_n_target);

        add_reference(*out_surface_ptr_ptr);

        return 0;
    }

    HRESULT __stdcall get_surface_level(FakeObject* self, UINT, FakeObject** out_surface_ptr_ptr)
    {
        add_reference(self);

        *out_surface_ptr_ptr = self->surface_ptr;

        return 0;
    }

    HRESULT __stdcall set_depth_buffer(FakeDevice* self, FakeObject* in_surface_ptr)
    {
        self->depth_ptr = in_surface_ptr;

        return 0;
    }

    HRESULT __stdcall set_pixel_constants(FakeDevice* self, UINT in_register, const float* in_data_ptr, UINT)
    {
        EXPECT_EQ(in_register, PIXEL_SHIFT_REGISTER);

        self->pixel_shift = in_data_ptr[0];

        return 0;
    }

    HRESULT __stdcall set_render_target(FakeDevice* self, DWORD in_n_target, FakeObject* in_surface_ptr)
    {
        self->render_target_array.at(in_n_target) = in_surface_ptr;

        self->n_target_changes++;

        if (in_n_target == 0)
        {
            self->viewport        = D3D9::D3DVIEWPORT9();
            self->viewport.Height = in_surface_ptr->description.Height;
            self->viewport.Width  = in_surface_ptr->description.Width;
        }

        return 0;
    }

    HRESULT __stdcall set_scissor(FakeDevice*, const RECT*)
    {
        return 0;
    }

    HRESULT __stdcall set_texture(FakeDevice* self, DWORD in_sampler, FakeObject* in_texture_ptr)
    {
        self->texture_map[in_sampler] = in_texture_ptr;

        return 0;
    }

    HRESULT __stdcall set_vertex_constants(FakeDevice* self, UINT in_register, const float* in_data_ptr, UINT)
    {
        EXPECT_EQ(in_register, VERTEX_SHIFT_REGISTER);

        self->vertex_shift = in_data_ptr[0];

        return 0;
    }

    HRESULT __stdcall set_viewport(FakeDevice* self, const D3D9::D3DVIEWPORT9* in_viewport_ptr)
    {
        self->viewport = *in_viewport_ptr;

        return 0;
    }

    HRESULT __stdcall stretch_rect(FakeDevice* self, FakeObject* in_source_ptr, const RECT*, FakeObject* in_destination_ptr, const RECT* in_rectangle_ptr, D3D9::D3DTEXTUREFILTERTYPE)
    {
        self->n_copies++;

        in_destination_ptr->picture = (in_rectangle_ptr == nullptr) ? in_source_ptr->picture
                                                                    : mix(in_destination_ptr->picture, in_source_ptr->picture);

        return (self->is_copy_refused) ? E_FAIL
                                       : 0;
    }

    /* The application, whose calls go through the class. */
    class D3D9EyeCallRepeaterTest : public ::testing::Test
    {
    protected:
        D3D9EyeCallRepeaterTest()
            :m_repeater(m_table)
        {
            const auto set_device_method_func = [this](const uint32_t& in_index, void* in_method_ptr)
            {
                m_device_table.at(in_index) = in_method_ptr;
            };

            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEDEPTHSTENCILSURFACE, reinterpret_cast<void*>(&create_depth_buffer) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATERENDERTARGET,        reinterpret_cast<void*>(&create_render_target) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATETEXTURE,             reinterpret_cast<void*>(&create_texture) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE,    reinterpret_cast<void*>(&get_depth_buffer) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETRENDERSTATE,            reinterpret_cast<void*>(&get_render_state) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETRENDERTARGET,           reinterpret_cast<void*>(&get_render_target) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE,    reinterpret_cast<void*>(&set_depth_buffer) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF,   reinterpret_cast<void*>(&set_pixel_constants) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETRENDERTARGET,           reinterpret_cast<void*>(&set_render_target) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETSCISSORRECT,            reinterpret_cast<void*>(&set_scissor) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETTEXTURE,                reinterpret_cast<void*>(&set_texture) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF,  reinterpret_cast<void*>(&set_vertex_constants) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVIEWPORT,               reinterpret_cast<void*>(&set_viewport) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_STRETCHRECT,               reinterpret_cast<void*>(&stretch_rect) );

            for (auto* table_ptr : {&m_device.surface_table, &m_device.texture_table})
            {
                table_ptr->at(1) = reinterpret_cast<void*>(&add_reference);
                table_ptr->at(2) = reinterpret_cast<void*>(&release);
            }

            m_device.surface_table.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETCONTAINER)    = reinterpret_cast<void*>(&get_container);
            m_device.surface_table.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)         = reinterpret_cast<void*>(&get_description);
            m_device.texture_table.at(D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETLEVELCOUNT)   = reinterpret_cast<void*>(&get_level_count);
            m_device.texture_table.at(D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL) = reinterpret_cast<void*>(&get_surface_level);
            m_device.vtable_ptr                                                             = m_device_table.data();

            m_back_buffer_ptr = m_device.create_surface(TARGET_EXTENT, D3D9::D3DFMT_A8R8G8B8, D3D9::D3DUSAGE_RENDERTARGET);
            m_depth_ptr       = m_device.create_surface(TARGET_EXTENT, DEPTH_FORMAT,          D3D9::D3DUSAGE_DEPTHSTENCIL);

            m_device.state_map[D3D9::D3DRS_COLORWRITEENABLE]  = 0xF;
            m_device.state_map[D3D9::D3DRS_COLORWRITEENABLE1] = 0xF;
            m_device.depth_ptr                                = m_depth_ptr;

            set_render_target(&m_device, 0, m_back_buffer_ptr);

            /* The shaders and what the recipe says about them. */
            m_each_eye_filling_shader.is_target_filled = true;
            m_edited_shader.is_edited                  = true;
            m_once_filling_shader.is_target_filled     = true;

            Analysis::Recipe::ShaderEditSet edit_set;
            Analysis::Recipe::EditedShader  vertex_shader;
            const std::vector<uint32_t>     vertex_code_vec = {0xFFFE0300u, 1, 0x0000FFFFu};

            vertex_shader.code_hash  = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(vertex_code_vec);
            vertex_shader.shift_mode = Analysis::Recipe::ShaderShiftMode::ALWAYS;

            edit_set.camera_matrix_map[vertex_shader.code_hash].first_constant = CAMERA_REGISTER;

            edit_set.eye_shift_binding.index       = VERTEX_SHIFT_REGISTER;
            edit_set.is_enabled                    = true;
            edit_set.pixel_eye_shift_binding.index = PIXEL_SHIFT_REGISTER;
            edit_set.shader_vec                    = {vertex_shader};

            const std::array<FakeShader*, 5> shader_ptr_array = {&m_each_eye_filling_shader, &m_each_eye_shader, &m_edited_shader, &m_once_filling_shader, &m_once_shader};

            for (const FakeShader* shader_ptr : shader_ptr_array)
            {
                Analysis::Recipe::EditedPixelShader listed_shader;
                const bool                          is_once = (shader_ptr == &m_once_filling_shader || shader_ptr == &m_once_shader);

                listed_shader.code_hash        = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(get_pixel_code(shader_ptr) );
                listed_shader.draw_mode        = (is_once) ? Analysis::Recipe::EyeDrawMode::ONCE
                                                           : Analysis::Recipe::EyeDrawMode::EACH_EYE;
                listed_shader.is_target_filled = shader_ptr->is_target_filled;

                if (shader_ptr->is_edited)
                {
                    listed_shader.edit_vec = {Analysis::Recipe::ShaderEdit()};
                }

                if (shader_ptr == &m_each_eye_shader)
                {
                    Analysis::Recipe::DrawTargetException exception;

                    exception.draw_mode           = Analysis::Recipe::EyeDrawMode::ONCE;
                    exception.is_shift_suppressed = true;
                    exception.target.format       = D3D9::D3DFMT_A8R8G8B8;
                    exception.target.height       = SPECIAL_EXTENT;
                    exception.target.width        = SPECIAL_EXTENT;

                    listed_shader.target_exception_vec = {exception};
                }

                edit_set.pixel_shader_vec.push_back(listed_shader);
            }

            m_table.set_edit_set     (edit_set);
            m_table.add_vertex_shader(&m_vertex_shader, vertex_code_vec);

            for (const FakeShader* shader_ptr : shader_ptr_array)
            {
                m_table.add_pixel_shader(shader_ptr, get_pixel_code(shader_ptr) );
            }

            m_table.add_pixel_shader(&m_unlisted_shader, {0xFFFF0300u, 99, 0x0000FFFFu});

            m_repeater.set_edit_set(edit_set);

            EXPECT_TRUE(m_repeater.on_device_reset(get_device_ptr(), &m_error) ) << m_error;

            m_shift_array = Stereo::Core::EyeShiftPlanner::plan_eyes(EYE_SEPARATION, CONVERGENCE_DISTANCE, X_SCALE);

            m_repeater.begin_frame         (EYE_SEPARATION, CONVERGENCE_DISTANCE);
            m_repeater.on_vertex_shader_set(&m_vertex_shader);

            draw_for_camera();
        }

        /* The first draw of the scene gives the camera, on which the shift depends. It is made to a texture that no test uses. */
        void draw_for_camera()
        {
            const std::array<float, 16>       matrix_f32vec = {X_SCALE, 0.0f, 0.0f, 0.0f,
                                                               0.0f,    1.0f, 0.0f, 0.0f,
                                                               0.0f,    0.0f, 1.0f, -1.0f,
                                                               0.0f,    0.0f, 1.0f, 0.0f};
            Analysis::Recipe::ShaderBinding   first_binding;

            first_binding.index = CAMERA_REGISTER;
            first_binding.kind  = Analysis::Recipe::ShaderBindingKind::VS_FLOAT_CONSTANT;

            m_repeater.on_constants_set(first_binding, 4, matrix_f32vec.data() );

            m_camera_texture_ptr = create_target_texture();

            bind_render_target(0, m_camera_texture_ptr->surface_ptr);
            bind_pixel_shader (&m_each_eye_filling_shader);

            EXPECT_TRUE(draw() ) << m_error;

            bind_render_target(0, m_back_buffer_ptr);

            EXPECT_TRUE(m_repeater.bind_left_copies(&m_error) ) << m_error;

            m_device.n_copies         = 0;
            m_device.n_draws          = 0;
            m_device.n_target_changes = 0;
        }

        ~D3D9EyeCallRepeaterTest()
        {
            m_repeater.release();
        }

        static D3D9::IDirect3DSurface9* as_surface_ptr(FakeObject* in_object_ptr)
        {
            return reinterpret_cast<D3D9::IDirect3DSurface9*>(in_object_ptr);
        }

        void bind_depth_buffer(FakeObject* in_surface_ptr)
        {
            set_depth_buffer(&m_device, in_surface_ptr);

            m_app.depth_ptr = in_surface_ptr;

            EXPECT_TRUE(m_repeater.on_depth_buffer_set(as_surface_ptr(in_surface_ptr), &m_error) ) << m_error;
        }

        void bind_pixel_shader(const FakeShader* in_shader_ptr)
        {
            m_shader_ptr = in_shader_ptr;

            m_repeater.on_pixel_shader_set(in_shader_ptr);
        }

        void bind_render_target(const uint32_t& in_n_target, FakeObject* in_surface_ptr)
        {
            /* Not both read and written. */
            for (auto& texture_pair : m_app.texture_map)
            {
                const bool is_read = (texture_pair.second              != nullptr        &&
                                      in_surface_ptr                   != nullptr        &&
                                      texture_pair.second->surface_ptr == in_surface_ptr);

                if (is_read)
                {
                    bind_texture(texture_pair.first, nullptr);
                }
            }

            if (in_surface_ptr != nullptr)
            {
                set_render_target(&m_device, in_n_target, in_surface_ptr);
            }
            else
            {
                m_device.render_target_array.at(in_n_target) = nullptr;
            }

            m_app.render_target_array.at(in_n_target) = in_surface_ptr;

            if (in_n_target == 0)
            {
                m_app.viewport = m_device.viewport;
            }

            m_repeater.on_render_target_set(in_n_target, as_surface_ptr(in_surface_ptr) );
        }

        void bind_texture(const DWORD& in_sampler, FakeObject* in_texture_ptr)
        {
            set_texture(&m_device, in_sampler, in_texture_ptr);

            m_app.texture_map[in_sampler] = in_texture_ptr;

            m_repeater.on_texture_set(in_sampler, reinterpret_cast<D3D9::IDirect3DBaseTexture9*>(in_texture_ptr) );
        }

        bool clear(const DWORD& in_flags)
        {
            const uint64_t value = ++m_n_calls;

            const auto call_func = [&]()
            {
                if ((in_flags & D3D9::D3DCLEAR_TARGET) != 0)
                {
                    for (auto* target_ptr : m_device.render_target_array)
                    {
                        if (target_ptr != nullptr)
                        {
                            target_ptr->picture = value;
                        }
                    }
                }

                if ((in_flags & D3D9::D3DCLEAR_ZBUFFER) != 0 &&
                    m_device.depth_ptr                  != nullptr)
                {
                    m_device.depth_ptr->picture = value;
                }

                return true;
            };

            return m_repeater.make_clear(call_func, 0, in_flags, &m_error);
        }

        bool copy(FakeObject* in_source_ptr, FakeObject* in_destination_ptr, const RECT* in_rectangle_ptr)
        {
            const auto call_func = [&]()
            {
                return stretch_rect(&m_device, in_source_ptr, nullptr, in_destination_ptr, in_rectangle_ptr, D3D9::D3DTEXF_NONE) == 0;
            };

            return m_repeater.make_copy(call_func,
                                        as_surface_ptr(in_source_ptr),
                                        nullptr,
                                        as_surface_ptr(in_destination_ptr),
                                        in_rectangle_ptr,
                                        D3D9::D3DTEXF_NONE,
                                        0,
                                        &m_error);
        }

        FakeObject* create_target_texture(const uint32_t& in_extent = TARGET_EXTENT)
        {
            return m_device.create_texture(in_extent, D3D9::D3DFMT_A8R8G8B8, D3D9::D3DUSAGE_RENDERTARGET);
        }

        /* What a draw makes of what it reads. Used for the device and for the model. */
        static uint64_t get_drawn_picture(const uint64_t&              in_value,
                                          const float&                 in_vertex_shift,
                                          const float&                 in_pixel_shift,
                                          const D3D9::D3DVIEWPORT9&    in_viewport,
                                          const std::vector<uint64_t>& in_read_picture_vec)
        {
            uint64_t result = mix(in_value, static_cast<uint64_t>(static_cast<int64_t>(in_vertex_shift * 16.0f) ) );

            result = mix(result, static_cast<uint64_t>(static_cast<int64_t>(in_pixel_shift * 16.0f) ) );
            result = mix(result, in_viewport.X * 4096ull + in_viewport.Width);

            for (const auto& picture : in_read_picture_vec)
            {
                result = mix(result, picture);
            }

            return result;
        }

        bool draw()
        {
            const uint64_t value = ++m_n_calls;

            const auto call_func = [&]()
            {
                std::vector<uint64_t> read_picture_vec;

                for (const auto& texture_pair : m_device.texture_map)
                {
                    read_picture_vec.push_back((texture_pair.second != nullptr) ? texture_pair.second->surface_ptr->picture
                                                                                : 0);
                }

                if (m_app.is_depth_tested)
                {
                    read_picture_vec.push_back(m_device.depth_ptr->picture);
                }

                const uint64_t picture     = get_drawn_picture(value,
                                                               m_device.vertex_shift,
                                                               (m_shader_ptr->is_edited) ? m_device.pixel_shift : 0.0f,
                                                               m_device.viewport,
                                                               read_picture_vec);
                const bool     is_replaced = is_draw_replacing();

                for (auto* target_ptr : m_device.render_target_array)
                {
                    if (target_ptr != nullptr)
                    {
                        target_ptr->picture = (is_replaced) ? picture
                                                            : mix(target_ptr->picture, picture);
                    }
                }

                if (m_app.is_depth_tested)
                {
                    m_device.depth_ptr->picture = mix(m_device.depth_ptr->picture, picture);
                }

                m_device.n_draws++;

                return true;
            };

            return m_repeater.make_draw(call_func, 5 /* in_n_frame */, &m_error);
        }

        D3D9::IDirect3DDevice9* get_device_ptr()
        {
            return reinterpret_cast<D3D9::IDirect3DDevice9*>(&m_device);
        }

        uint64_t get_picture(FakeObject* in_surface_ptr, const Analysis::Recipe::Eye& in_eye) const
        {
            return reinterpret_cast<const FakeObject*>(m_repeater.get_eye_surface_ptr(as_surface_ptr(in_surface_ptr), in_eye) )->picture;
        }

        std::vector<uint32_t> get_pixel_code(const FakeShader* in_shader_ptr) const
        {
            return {0xFFFF0300u, static_cast<uint32_t>(in_shader_ptr - &m_each_eye_filling_shader) + 10, 0x0000FFFFu};
        }

        bool is_draw_replacing() const
        {
            const bool is_viewport_full = (m_app.viewport.X     == 0                                                     &&
                                           m_app.viewport.Width == m_app.render_target_array.at(0)->description.Width);

            return (is_viewport_full               &&
                    m_app.is_blended      == false &&
                    m_app.is_depth_tested == false &&
                    m_shader_ptr->is_target_filled);
        }

        void set_blended(const bool& in_is_blended)
        {
            m_app.is_blended = in_is_blended;

            m_repeater.on_render_state_set(D3D9::D3DRS_ALPHABLENDENABLE, in_is_blended);
        }

        /* Depth is tested and written, or neither. */
        void set_depth_tested(const bool& in_is_depth_tested)
        {
            m_app.is_depth_tested = in_is_depth_tested;

            m_repeater.on_render_state_set(D3D9::D3DRS_ZENABLE,      in_is_depth_tested);
            m_repeater.on_render_state_set(D3D9::D3DRS_ZWRITEENABLE, in_is_depth_tested);
        }

        void set_app_viewport(const DWORD& in_x)
        {
            D3D9::D3DVIEWPORT9 viewport = m_app.viewport;

            viewport.Width = m_app.render_target_array.at(0)->description.Width - in_x;
            viewport.X     = in_x;

            set_viewport(&m_device, &viewport);

            m_app.viewport = viewport;

            m_repeater.on_viewport_set(viewport);
        }

        /* What the application believes to be bound. */
        struct AppState
        {
            FakeObject*                  depth_ptr           = nullptr;
            bool                         is_blended          = false;
            bool                         is_depth_tested     = false;
            std::array<FakeObject*, 4>   render_target_array = {};
            std::map<DWORD, FakeObject*> texture_map;
            D3D9::D3DVIEWPORT9           viewport            = {};
        };

        AppState                                           m_app;
        FakeObject*                                        m_back_buffer_ptr    = nullptr;
        FakeObject*                                        m_camera_texture_ptr = nullptr;
        FakeObject*                                        m_depth_ptr          = nullptr;
        FakeDevice                                         m_device;
        MethodTable                                        m_device_table       = {};
        FakeShader                                         m_each_eye_filling_shader; /* get_pixel_code() numbers the shaders by their places */
        FakeShader                                         m_each_eye_shader;
        FakeShader                                         m_edited_shader;
        std::string                                        m_error;
        uint64_t                                           m_n_calls            = 0;
        FakeShader                                         m_once_filling_shader;
        FakeShader                                         m_once_shader;
        const FakeShader*                                  m_shader_ptr         = nullptr;
        Stereo::Core::EyeShiftArray                        m_shift_array;
        Stereo::D3D9::D3D9EditedShaderTable                m_table;
        FakeShader                                         m_unlisted_shader;
        int                                                m_vertex_shader      = 0;
        Stereo::D3D9::D3D9EyeCallRepeater                  m_repeater;                /* after the table, which it reads */
    };
}

constexpr auto LEFT  = Analysis::Recipe::Eye::LEFT;
constexpr auto RIGHT = Analysis::Recipe::Eye::RIGHT;

TEST_F(D3D9EyeCallRepeaterTest, AStepOfASimulationIsMadeOnceAndHasNoSecondTexture)
{
    FakeObject* const texture_ptr = create_target_texture();
    const size_t      n_objects   = m_device.object_ptr_vec.size();

    bind_render_target(0, texture_ptr->surface_ptr);
    bind_pixel_shader (&m_once_shader);

    ASSERT_TRUE(draw() ) << m_error;

    EXPECT_EQ(m_device.n_draws, 1u);
    EXPECT_EQ(m_device.object_ptr_vec.size(), n_objects);
    EXPECT_EQ(m_repeater.get_eye_surface_ptr(as_surface_ptr(texture_ptr->surface_ptr), RIGHT), as_surface_ptr(texture_ptr->surface_ptr) );
}

TEST_F(D3D9EyeCallRepeaterTest, ADrawForEachEyeGivesTwoPictures)
{
    m_app.render_target_array.at(0) = m_back_buffer_ptr;
    m_app.depth_ptr                 = m_depth_ptr;
    m_app.viewport                  = m_device.viewport;

    ASSERT_TRUE(clear(FULL_CLEAR) ) << m_error;

    set_depth_tested (true);
    bind_pixel_shader(&m_each_eye_shader);

    ASSERT_TRUE(draw() ) << m_error;

    EXPECT_EQ(m_device.n_draws,                      2u);
    EXPECT_NE(get_picture(m_back_buffer_ptr, LEFT), get_picture(m_back_buffer_ptr, RIGHT) );
    EXPECT_NE(get_picture(m_depth_ptr,       LEFT), get_picture(m_depth_ptr,       RIGHT) );
}

TEST_F(D3D9EyeCallRepeaterTest, ADrawOfTheSceneIsTakenOnceWithItsCameraAndPlace)
{
    Stereo::Core::PixelRect                   picture;
    Analysis::APIDumpAnalysis::DrawProjection projection;

    /* That of draw_for_camera(). */
    EXPECT_TRUE (m_repeater.take_scene_draw(&projection, &picture) );
    EXPECT_FALSE(m_repeater.take_scene_draw(&projection, &picture) );
    EXPECT_NEAR (projection.x_scale, X_SCALE, 1.0e-5f);

    set_app_viewport (16);
    bind_pixel_shader(&m_each_eye_shader);

    ASSERT_TRUE(draw() ) << m_error;

    EXPECT_TRUE(m_repeater.take_scene_draw(&projection, &picture) );
    EXPECT_EQ  (picture.width, TARGET_EXTENT - 16);
    EXPECT_EQ  (picture.x,     16u);

    /* What is made once is not the scene that an eye sees. */
    bind_render_target(0, create_target_texture()->surface_ptr);
    bind_pixel_shader (&m_once_shader);

    ASSERT_TRUE(draw() ) << m_error;

    EXPECT_FALSE(m_repeater.take_scene_draw(&projection, &picture) );
}

TEST_F(D3D9EyeCallRepeaterTest, OnlyADepthBufferThatIsATextureCanBeRead)
{
    D3D9::D3DSURFACE_DESC description = {};
    FakeObject* const     texture_ptr = m_device.create_texture(TARGET_EXTENT, DEPTH_FORMAT, D3D9::D3DUSAGE_DEPTHSTENCIL);

    EXPECT_EQ(m_repeater.find_depth_texture_ptr(&description), nullptr);

    bind_depth_buffer(texture_ptr->surface_ptr);

    EXPECT_EQ(m_repeater.find_depth_texture_ptr(&description), reinterpret_cast<D3D9::IDirect3DTexture9*>(texture_ptr) );
    EXPECT_EQ(description.Width,                               TARGET_EXTENT);
}

TEST_F(D3D9EyeCallRepeaterTest, WithoutAShiftBothEyesHaveTheSamePicture)
{
    FakeObject* const texture_ptr = create_target_texture();

    m_repeater.begin_frame(0.0f, 0.0f);

    bind_render_target(0, texture_ptr->surface_ptr);
    bind_depth_buffer (m_depth_ptr);

    ASSERT_TRUE(clear(FULL_CLEAR) ) << m_error;

    set_depth_tested (true);
    bind_pixel_shader(&m_each_eye_shader);

    ASSERT_TRUE(draw() ) << m_error;

    set_depth_tested  (false);
    bind_render_target(0, m_back_buffer_ptr);
    bind_texture      (0, texture_ptr);
    bind_pixel_shader (&m_each_eye_filling_shader);

    ASSERT_TRUE(draw() ) << m_error;

    EXPECT_EQ(m_device.n_draws,                      4u);
    EXPECT_EQ(get_picture(m_back_buffer_ptr, LEFT), get_picture(m_back_buffer_ptr, RIGHT) );
}

TEST_F(D3D9EyeCallRepeaterTest, ATargetExceptionMakesTheDrawOnceWithoutAShift)
{
    FakeObject* const texture_ptr = create_target_texture(SPECIAL_EXTENT);

    set_render_target(&m_device, 0, texture_ptr->surface_ptr);

    m_repeater.on_render_target_set(0, as_surface_ptr(texture_ptr->surface_ptr) );
    m_repeater.on_depth_buffer_set (nullptr, &m_error);

    m_app.render_target_array.at(0) = texture_ptr->surface_ptr;

    bind_pixel_shader(&m_each_eye_shader);

    ASSERT_TRUE(draw() ) << m_error;

    EXPECT_EQ(m_device.n_draws,      1u);
    EXPECT_EQ(m_device.vertex_shift, 0.0f);
}

TEST_F(D3D9EyeCallRepeaterTest, WhatIsMadeOnceIsInTheSpaceOfTheLeftEye)
{
    FakeObject* const texture_ptr = create_target_texture();

    bind_render_target(0, texture_ptr->surface_ptr);
    bind_pixel_shader (&m_once_shader);

    ASSERT_TRUE(draw() ) << m_error;

    EXPECT_EQ(m_device.vertex_shift, 1.0f);
}

TEST_F(D3D9EyeCallRepeaterTest, TheApplicationGetsWhatItHasBound)
{
    FakeObject* const read_texture_ptr = create_target_texture();
    FakeObject* const texture_ptr      = create_target_texture();

    bind_render_target(0, read_texture_ptr->surface_ptr);
    bind_pixel_shader (&m_each_eye_shader);

    ASSERT_TRUE(draw() ) << m_error;

    bind_render_target(0, texture_ptr->surface_ptr);
    bind_texture      (VERTEX_SAMPLER, read_texture_ptr);
    set_app_viewport  (16);

    ASSERT_TRUE(draw() ) << m_error;

    /* The right eye is the last one that was drawn for. */
    EXPECT_NE(m_device.render_target_array.at(0),      texture_ptr->surface_ptr);
    EXPECT_NE(m_device.texture_map.at(VERTEX_SAMPLER), read_texture_ptr);

    ASSERT_TRUE(m_repeater.bind_left_copies(&m_error) ) << m_error;

    EXPECT_EQ(m_device.render_target_array.at(0),      texture_ptr->surface_ptr);
    EXPECT_EQ(m_device.texture_map.at(VERTEX_SAMPLER), read_texture_ptr);
    EXPECT_EQ(m_device.viewport.X,                     16u);
}

TEST_F(D3D9EyeCallRepeaterTest, TheNextDrawStartsWithTheEyeThatIsBound)
{
    FakeObject* const texture_ptr = create_target_texture();

    bind_render_target(0, texture_ptr->surface_ptr);
    bind_pixel_shader (&m_each_eye_shader);

    ASSERT_TRUE(draw() ) << m_error;

    m_device.n_target_changes = 0;

    ASSERT_TRUE(draw() ) << m_error;
    ASSERT_TRUE(draw() ) << m_error;

    EXPECT_EQ(m_device.n_target_changes, 2u);
}

TEST_F(D3D9EyeCallRepeaterTest, AnEffectThatChangesAPictureInPlaceFindsItForEachEye)
{
    FakeObject* const texture_ptr = create_target_texture();

    m_repeater.begin_frame(0.0f, 0.0f);

    bind_render_target(0, texture_ptr->surface_ptr);
    bind_pixel_shader (&m_once_shader);

    ASSERT_TRUE(draw() ) << m_error;

    /* The effect fills the target, which has one picture so far. */
    bind_texture     (0, texture_ptr);
    bind_pixel_shader(&m_each_eye_filling_shader);

    ASSERT_TRUE(draw() ) << m_error;

    EXPECT_EQ(m_device.n_copies,                           1u);
    EXPECT_EQ(get_picture(texture_ptr->surface_ptr, LEFT), get_picture(texture_ptr->surface_ptr, RIGHT) );
}

TEST_F(D3D9EyeCallRepeaterTest, WhatCannotBeDoneIsRefused)
{
    FakeObject* const texture_ptr = create_target_texture();

    bind_render_target(0, texture_ptr->surface_ptr);

    /* A shader that the recipe does not know, and none. */
    bind_pixel_shader(&m_unlisted_shader);

    EXPECT_FALSE(draw() );
    EXPECT_NE   (m_error.find("shader_edits.pixel_shaders"), std::string::npos) << m_error;

    bind_pixel_shader(nullptr);

    EXPECT_FALSE(draw() );
    EXPECT_NE   (m_error.find("no pixel shader"), std::string::npos) << m_error;

    /* The depth of a draw that is made once cannot be given to the right eye. */
    bind_depth_buffer(m_depth_ptr);

    ASSERT_TRUE(clear(FULL_CLEAR) ) << m_error;

    set_depth_tested (true);
    bind_pixel_shader(&m_once_shader);

    ASSERT_TRUE(draw() ) << m_error;

    bind_pixel_shader(&m_each_eye_shader);

    EXPECT_FALSE(draw() );
    EXPECT_NE   (m_error.find("cannot be copied"), std::string::npos) << m_error;

    /* A texture with two levels has no right copy. */
    FakeObject* const level_texture_ptr = create_target_texture();

    level_texture_ptr->n_levels = 2;

    set_depth_tested  (false);
    bind_render_target(0, level_texture_ptr->surface_ptr);

    EXPECT_FALSE(draw() );
    EXPECT_NE   (m_error.find("more than one level"), std::string::npos) << m_error;
}

TEST_F(D3D9EyeCallRepeaterTest, AWriteThatIsNotRepeatedIsRefusedWhereEachEyeHasAPicture)
{
    FakeObject* const texture_ptr = create_target_texture();

    bind_render_target(0, texture_ptr->surface_ptr);

    EXPECT_TRUE(m_repeater.check_unrepeated_write(texture_ptr, &m_error) );

    bind_pixel_shader(&m_each_eye_shader);

    ASSERT_TRUE (draw() ) << m_error;
    EXPECT_FALSE(m_repeater.check_unrepeated_write(texture_ptr,              &m_error) );
    EXPECT_FALSE(m_repeater.check_unrepeated_write(texture_ptr->surface_ptr, &m_error) );
}

TEST_F(D3D9EyeCallRepeaterTest, RandomCallsGiveEachEyeThePictureItWouldHaveWithTwoOfEverything)
{
    constexpr uint32_t N_CALLS    = 60000;
    constexpr uint32_t N_TEXTURES = 6;

    typedef std::array<uint64_t, 2> EyePictures; /* left, right */

    std::vector<FakeObject*>           depth_ptr_vec     = {m_depth_ptr, m_device.create_surface(TARGET_EXTENT, DEPTH_FORMAT, D3D9::D3DUSAGE_DEPTHSTENCIL)};
    std::map<FakeObject*, EyePictures> model_map;
    uint32_t                           n_different       = 0;
    uint32_t                           n_draws_made_once = 0;
    std::mt19937                       random_engine     (4321);
    const std::array<DWORD, 3>         sampler_array     = {0, 3, VERTEX_SAMPLER};
    std::vector<const FakeShader*>     shader_ptr_vec    = {&m_each_eye_filling_shader, &m_each_eye_shader, &m_edited_shader, &m_once_filling_shader, &m_once_shader};
    std::vector<FakeObject*>           texture_ptr_vec;

    const auto random_func = [&](const size_t& in_n_values)
    {
        return static_cast<uint32_t>(random_engine() % in_n_values);
    };

    for (uint32_t n_texture = 0;
                  n_texture < N_TEXTURES;
                ++n_texture)
    {
        texture_ptr_vec.push_back(create_target_texture() );

        model_map[texture_ptr_vec.back()->surface_ptr].fill(texture_ptr_vec.back()->surface_ptr->picture);
    }

    model_map[m_back_buffer_ptr].fill(m_back_buffer_ptr->picture);

    bind_render_target(0, m_back_buffer_ptr);

    for (FakeObject* depth_ptr : depth_ptr_vec)
    {
        bind_depth_buffer(depth_ptr);

        ASSERT_TRUE(clear(FULL_CLEAR) ) << m_error;

        model_map[depth_ptr].fill        (m_n_calls);
        model_map[m_back_buffer_ptr].fill(m_n_calls);
    }

    for (uint32_t n_call = 0;
                  n_call < N_CALLS;
                ++n_call)
    {
        const uint32_t kind = random_func(16);

        switch (kind)
        {
            case 0:
            {
                bind_depth_buffer(depth_ptr_vec.at(random_func(depth_ptr_vec.size() ) ) );

                break;
            }

            case 1:
            case 2:
            {
                const uint32_t    n_texture   = random_func(N_TEXTURES + 1);
                FakeObject* const surface_ptr = (n_texture == N_TEXTURES) ? m_back_buffer_ptr
                                                                          : texture_ptr_vec.at(n_texture)->surface_ptr;

                if (surface_ptr == m_app.render_target_array.at(1) )
                {
                    bind_render_target(1, nullptr);
                }

                bind_render_target(0, surface_ptr);

                break;
            }

            case 3:
            {
                FakeObject* const surface_ptr = texture_ptr_vec.at(random_func(N_TEXTURES) )->surface_ptr;

                bind_render_target(1, (surface_ptr == m_app.render_target_array.at(0) || random_func(2) == 0) ? nullptr
                                                                                                              : surface_ptr);

                break;
            }

            case 4:
            case 5:
            {
                FakeObject* const texture_ptr = texture_ptr_vec.at(random_func(N_TEXTURES) );
                const bool        is_written  = (texture_ptr->surface_ptr == m_app.render_target_array.at(0) ||
                                                 texture_ptr->surface_ptr == m_app.render_target_array.at(1) );

                bind_texture(sampler_array.at(random_func(sampler_array.size() ) ),
                             (is_written) ? nullptr
                                          : texture_ptr);

                break;
            }

            case 6:
            {
                set_app_viewport(random_func(2) * 8);

                break;
            }

            case 7:
            {
                const bool  is_depth_only = (random_func(2) == 0);
                const DWORD flags         = (is_depth_only) ? FULL_CLEAR & ~D3D9::D3DCLEAR_TARGET
                                                            : FULL_CLEAR;

                /* A part of a target is cleared in the tests of the tracker. */
                set_app_viewport(0);

                ASSERT_TRUE(clear(flags) ) << m_error;

                model_map[m_app.depth_ptr].fill(m_n_calls);

                for (FakeObject* target_ptr : m_app.render_target_array)
                {
                    if (target_ptr    != nullptr &&
                        is_depth_only == false)
                    {
                        model_map[target_ptr].fill(m_n_calls);
                    }
                }

                break;
            }

            case 8:
            {
                FakeObject* const destination_ptr = texture_ptr_vec.at(random_func(N_TEXTURES) )->surface_ptr;
                const bool        is_partial      = (random_func(3) == 0);
                const RECT        rectangle       = {0, 0, 10, 10};
                FakeObject* const source_ptr      = texture_ptr_vec.at(random_func(N_TEXTURES) )->surface_ptr;

                if (destination_ptr != source_ptr)
                {
                    ASSERT_TRUE(copy(source_ptr,
                                     destination_ptr,
                                     (is_partial) ? &rectangle
                                                  : nullptr) ) << m_error;

                    for (size_t n_eye = 0;
                                n_eye < 2;
                              ++n_eye)
                    {
                        const uint64_t source_picture = model_map[source_ptr].at(n_eye);
                        uint64_t&      picture        = model_map[destination_ptr].at(n_eye);

                        picture = (is_partial) ? mix(picture, source_picture)
                                               : source_picture;
                    }
                }

                break;
            }

            case 9:
            {
                ASSERT_TRUE(m_repeater.bind_left_copies(&m_error) ) << m_error;

                EXPECT_EQ(m_device.depth_ptr,           m_app.depth_ptr);
                EXPECT_EQ(m_device.render_target_array, m_app.render_target_array);
                EXPECT_EQ(m_device.texture_map,         m_app.texture_map);
                EXPECT_EQ(m_device.viewport.X,          m_app.viewport.X);

                break;
            }

            default:
            {
                const uint32_t n_draws_before = m_device.n_draws;

                bind_pixel_shader(shader_ptr_vec.at(random_func(shader_ptr_vec.size() ) ) );
                set_blended      (random_func(3) == 0);

                const bool is_once = (m_shader_ptr == &m_once_filling_shader ||
                                      m_shader_ptr == &m_once_shader);

                /* The depth of draws that are made once cannot be copied. */
                set_depth_tested(is_once        == false &&
                                 random_func(2) == 0);

                ASSERT_TRUE(draw() ) << m_error;

                n_draws_made_once += (m_device.n_draws - n_draws_before == 1) ? 1
                                                                              : 0;

                std::array<uint64_t, 2> drawn_picture_array = {};

                for (size_t n_eye = 0;
                            n_eye < 2;
                          ++n_eye)
                {
                    const size_t          n_space          = (is_once) ? 0
                                                                       : n_eye;
                    std::vector<uint64_t> read_picture_vec;
                    const float           shift            = m_shift_array.at(n_space).x_offset;

                    for (const auto& texture_pair : m_app.texture_map)
                    {
                        read_picture_vec.push_back((texture_pair.second != nullptr) ? model_map[texture_pair.second->surface_ptr].at(n_space)
                                                                                    : 0);
                    }

                    if (m_app.is_depth_tested)
                    {
                        read_picture_vec.push_back(model_map[m_app.depth_ptr].at(n_eye) );
                    }

                    drawn_picture_array.at(n_eye) = get_drawn_picture(m_n_calls,
                                                                      shift,
                                                                      (m_shader_ptr->is_edited) ? shift : 0.0f,
                                                                      m_app.viewport,
                                                                      read_picture_vec);
                }

                for (size_t n_eye = 0;
                            n_eye < 2;
                          ++n_eye)
                {
                    const uint64_t drawn_picture = drawn_picture_array.at(n_eye);

                    for (FakeObject* target_ptr : m_app.render_target_array)
                    {
                        if (target_ptr != nullptr)
                        {
                            uint64_t& picture = model_map[target_ptr].at(n_eye);

                            picture = (is_draw_replacing() ) ? drawn_picture
                                                             : mix(picture, drawn_picture);
                        }
                    }

                    if (m_app.is_depth_tested)
                    {
                        uint64_t& picture = model_map[m_app.depth_ptr].at(n_eye);

                        picture = mix(picture, drawn_picture);
                    }
                }

                break;
            }
        }

        for (const auto& model_pair : model_map)
        {
            ASSERT_EQ(get_picture(model_pair.first, LEFT),  model_pair.second.at(0) ) << "call " << n_call << " of kind " << kind;
            ASSERT_EQ(get_picture(model_pair.first, RIGHT), model_pair.second.at(1) ) << "call " << n_call << " of kind " << kind;

            n_different += (model_pair.second.at(0) != model_pair.second.at(1) ) ? 1
                                                                                 : 0;
        }
    }

    /* The calls are only worth something if both cases came up often. */
    EXPECT_GT(n_different,       N_CALLS);
    EXPECT_GT(n_draws_made_once, N_CALLS / 100);

    /* All references are given back: the application holds one to each of its own, and nobody holds the rest. */
    m_repeater.release();

    for (const auto& object_ptr : m_device.object_ptr_vec)
    {
        const bool is_of_application = (object_ptr->container_ptr != nullptr                                                                                ||
                                        object_ptr.get()          == m_camera_texture_ptr                                                                   ||
                                        model_map.count(object_ptr.get() ) != 0                                                                             ||
                                        std::find(texture_ptr_vec.begin(), texture_ptr_vec.end(), object_ptr.get() ) != texture_ptr_vec.end() );

        EXPECT_EQ(object_ptr->n_references, (is_of_application) ? 1
                                                                : 0);
    }
}
