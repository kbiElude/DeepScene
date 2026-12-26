/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * A Direct3D 9 device for tests, whose surfaces hold a number instead of a picture: it depends on every call that wrote to the surface and on all that the call read.
 */
#ifndef TESTS_FAKE_D3D9_PICTURE_DEVICE_H
#define TESTS_FAKE_D3D9_PICTURE_DEVICE_H

#include <gtest/gtest.h>
#include "interception/hooks/D3D9/types.h"
#include <array>
#include <map>
#include <memory>
#include <stdint.h>
#include <vector>

namespace Tests
{
    namespace FakeD3D9
    {
        namespace D3D9 = Interception::Hooks::D3D9;

        constexpr uint32_t N_METHODS             = 128;
        constexpr uint32_t PIXEL_SHIFT_REGISTER  = 100;
        constexpr uint32_t VERTEX_SHIFT_REGISTER = 255;

        typedef std::array<void*, N_METHODS> MethodTable;

        inline uint64_t mix(const uint64_t& in_a,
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

        struct Copy
        {
            FakeObject* source_ptr;
            FakeObject* destination_ptr;
            RECT        destination_rect; /* empty: all of it */
        };

        /* By register. */
        typedef std::map<UINT, std::array<float, 4> > ConstantMap;

        struct FakeDevice
        {
            void**                                    vtable_ptr         = nullptr; /* must be the first member */
            FakeObject*                               back_buffer_ptr    = nullptr;
            std::vector<Copy>                         copy_vec;
            FakeObject*                               depth_ptr          = nullptr;
            MethodTable                               device_table       = {};
            bool                                      is_copy_refused    = false;
            bool                                      is_draw_refused    = false;
            bool                                      is_target_refused  = false;
            uint32_t                                  n_clears           = 0;
            uint32_t                                  n_copies           = 0;
            uint32_t                                  n_draws            = 0;
            uint32_t                                  n_target_changes   = 0;
            std::vector<std::unique_ptr<FakeObject> > object_ptr_vec;
            ConstantMap                               pixel_constant_map;           /* without the shift */
            float                                     pixel_shift        = 0.0f;
            std::array<FakeObject*, 4>                render_target_array = {};
            std::map<DWORD, DWORD>                    state_map;
            MethodTable                               surface_table      = {};
            std::map<DWORD, FakeObject*>              texture_map;
            MethodTable                               texture_table      = {};
            ConstantMap                               vertex_constant_map;          /* without the shift */
            std::array<float, 2>                      vertex_correction  = {};      /* the half pixel, in x and y */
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
        inline long* get_reference_counter_ptr(FakeObject* in_object_ptr)
        {
            return (in_object_ptr->container_ptr != nullptr) ? &in_object_ptr->container_ptr->n_references
                                                             : &in_object_ptr->n_references;
        }

        inline unsigned long __stdcall add_reference(FakeObject* in_object_ptr)
        {
            return ++*get_reference_counter_ptr(in_object_ptr);
        }

        inline unsigned long __stdcall release(FakeObject* in_object_ptr)
        {
            long* const counter_ptr = get_reference_counter_ptr(in_object_ptr);

            EXPECT_GT(*counter_ptr, 0);

            return --*counter_ptr;
        }

        /* Each clear leaves another number, so that it is seen if the eyes are not cleared alike. */
        inline HRESULT __stdcall clear(FakeDevice* self, DWORD, const void*, DWORD in_flags, DWORD in_color, float, DWORD)
        {
            self->n_clears++;

            if ((in_flags & D3D9::D3DCLEAR_TARGET) != 0)
            {
                for (auto* target_ptr : self->render_target_array)
                {
                    if (target_ptr != nullptr)
                    {
                        target_ptr->picture = in_color;
                    }
                }
            }

            return 0;
        }

        inline HRESULT __stdcall color_fill(FakeDevice*, FakeObject* in_surface_ptr, const RECT*, D3D9::D3DCOLOR in_color)
        {
            in_surface_ptr->picture = in_color;

            return 0;
        }

        inline HRESULT __stdcall create_depth_buffer(FakeDevice* self, UINT in_width, UINT, D3D9::D3DFORMAT in_format, D3D9::D3DMULTISAMPLE_TYPE, DWORD, BOOL, FakeObject** out_surface_ptr_ptr, HANDLE*)
        {
            *out_surface_ptr_ptr = self->create_surface(in_width, in_format, D3D9::D3DUSAGE_DEPTHSTENCIL);

            return 0;
        }

        inline HRESULT __stdcall create_render_target(FakeDevice* self, UINT in_width, UINT, D3D9::D3DFORMAT in_format, D3D9::D3DMULTISAMPLE_TYPE, DWORD, BOOL, FakeObject** out_surface_ptr_ptr, HANDLE*)
        {
            *out_surface_ptr_ptr = self->create_surface(in_width, in_format, D3D9::D3DUSAGE_RENDERTARGET);

            return 0;
        }

        inline HRESULT __stdcall create_shader(FakeDevice* self, const DWORD*, FakeObject** out_shader_ptr_ptr)
        {
            *out_shader_ptr_ptr = self->create_surface(1, 0, 0);

            return 0;
        }

        inline HRESULT __stdcall create_texture(FakeDevice* self, UINT in_width, UINT, UINT, DWORD in_usage, D3D9::D3DFORMAT in_format, D3D9::D3DPOOL, FakeObject** out_texture_ptr_ptr, HANDLE*)
        {
            *out_texture_ptr_ptr = self->create_texture(in_width, in_format, in_usage);

            return 0;
        }

        /* What is drawn depends on the number of the first vertex, on the shifts and on the textures. */
        inline HRESULT __stdcall draw_primitive(FakeDevice* self, DWORD, UINT in_first_vertex, UINT)
        {
            uint64_t picture = mix(in_first_vertex, static_cast<uint64_t>(static_cast<int64_t>(self->vertex_shift * 16.0f) ) );

            for (const auto& texture_pair : self->texture_map)
            {
                if (texture_pair.second != nullptr)
                {
                    picture = mix(picture, texture_pair.second->surface_ptr->picture);
                }
            }

            for (auto* target_ptr : self->render_target_array)
            {
                if (target_ptr != nullptr)
                {
                    target_ptr->picture = mix(target_ptr->picture, picture);
                }
            }

            self->n_draws++;

            return (self->is_draw_refused) ? E_FAIL
                                           : 0;
        }

        inline HRESULT __stdcall get_back_buffer(FakeDevice* self, UINT, UINT, DWORD, FakeObject** out_surface_ptr_ptr)
        {
            add_reference(self->back_buffer_ptr);

            *out_surface_ptr_ptr = self->back_buffer_ptr;

            return 0;
        }

        inline HRESULT __stdcall get_container(FakeObject* self, REFIID in_interface_id, void** out_container_ptr_ptr)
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

        inline HRESULT __stdcall get_depth_buffer(FakeDevice* self, FakeObject** out_surface_ptr_ptr)
        {
            *out_surface_ptr_ptr = self->depth_ptr;

            add_reference(self->depth_ptr);

            return 0;
        }

        inline HRESULT __stdcall get_description(FakeObject* self, D3D9::D3DSURFACE_DESC* out_description_ptr)
        {
            *out_description_ptr = self->description;

            return 0;
        }

        inline HRESULT __stdcall get_device_capabilities(FakeDevice*, D3D9::D3DCAPS9* out_capabilities_ptr)
        {
            constexpr DWORD MAX_EXTENT = 16384;

            out_capabilities_ptr->MaxTextureHeight = MAX_EXTENT;
            out_capabilities_ptr->MaxTextureWidth  = MAX_EXTENT;

            return 0;
        }

        inline DWORD __stdcall get_level_count(FakeObject* self)
        {
            return self->n_levels;
        }

        inline HRESULT __stdcall get_render_state(FakeDevice* self, D3D9::D3DRENDERSTATETYPE in_state, DWORD* out_value_ptr)
        {
            *out_value_ptr = self->state_map[in_state];

            return 0;
        }

        inline HRESULT __stdcall get_render_target(FakeDevice* self, DWORD in_n_target, FakeObject** out_surface_ptr_ptr)
        {
            *out_surface_ptr_ptr = self->render_target_array.at(in_n_target);

            add_reference(*out_surface_ptr_ptr);

            return 0;
        }

        inline HRESULT __stdcall get_surface_level(FakeObject* self, UINT, FakeObject** out_surface_ptr_ptr)
        {
            add_reference(self);

            *out_surface_ptr_ptr = self->surface_ptr;

            return 0;
        }

        inline HRESULT __stdcall set_depth_buffer(FakeDevice* self, FakeObject* in_surface_ptr)
        {
            self->depth_ptr = in_surface_ptr;

            return 0;
        }

        inline HRESULT __stdcall set_pixel_constants(FakeDevice* self, UINT in_register, const float* in_data_ptr, UINT in_n_registers)
        {
            EXPECT_EQ(in_n_registers, 1u);

            if (in_register == PIXEL_SHIFT_REGISTER)
            {
                self->pixel_shift = in_data_ptr[0];
            }
            else
            {
                self->pixel_constant_map[in_register] = {in_data_ptr[0], in_data_ptr[1], in_data_ptr[2], in_data_ptr[3]};
            }

            return 0;
        }

        inline HRESULT __stdcall set_render_state(FakeDevice* self, D3D9::D3DRENDERSTATETYPE in_state, DWORD in_value)
        {
            self->state_map[in_state] = in_value;

            return 0;
        }

        inline HRESULT __stdcall set_render_target(FakeDevice* self, DWORD in_n_target, FakeObject* in_surface_ptr)
        {
            if (self->is_target_refused)
            {
                return E_FAIL;
            }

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

        inline HRESULT __stdcall set_scissor(FakeDevice*, const RECT*)
        {
            return 0;
        }

        inline HRESULT __stdcall set_texture(FakeDevice* self, DWORD in_sampler, FakeObject* in_texture_ptr)
        {
            self->texture_map[in_sampler] = in_texture_ptr;

            return 0;
        }

        inline HRESULT __stdcall set_vertex_constants(FakeDevice* self, UINT in_register, const float* in_data_ptr, UINT in_n_registers)
        {
            EXPECT_EQ(in_n_registers, 1u);

            if (in_register == VERTEX_SHIFT_REGISTER)
            {
                self->vertex_correction = {in_data_ptr[2], in_data_ptr[3]};
                self->vertex_shift      = in_data_ptr[0];
            }
            else
            {
                self->vertex_constant_map[in_register] = {in_data_ptr[0], in_data_ptr[1], in_data_ptr[2], in_data_ptr[3]};
            }

            return 0;
        }

        inline HRESULT __stdcall set_viewport(FakeDevice* self, const D3D9::D3DVIEWPORT9* in_viewport_ptr)
        {
            self->viewport = *in_viewport_ptr;

            return 0;
        }

        inline HRESULT __stdcall stretch_rect(FakeDevice* self, FakeObject* in_source_ptr, const RECT*, FakeObject* in_destination_ptr, const RECT* in_rectangle_ptr, D3D9::D3DTEXTUREFILTERTYPE)
        {
            self->n_copies++;
            self->copy_vec.push_back({in_source_ptr, in_destination_ptr, (in_rectangle_ptr != nullptr) ? *in_rectangle_ptr : RECT()});

            in_destination_ptr->picture = (in_rectangle_ptr == nullptr) ? in_source_ptr->picture
                                                                        : mix(in_destination_ptr->picture, in_source_ptr->picture);

            return (self->is_copy_refused) ? E_FAIL
                                           : 0;
        }

        /* Gives the device and its objects their methods. */
        inline void fill_method_tables(FakeDevice* in_device_ptr)
        {
            const auto set_device_method_func = [in_device_ptr](const uint32_t& in_index, void* in_method_ptr)
            {
                in_device_ptr->device_table.at(in_index) = in_method_ptr;
            };

            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CLEAR,                     reinterpret_cast<void*>(&clear) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_COLORFILL,                 reinterpret_cast<void*>(&color_fill) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEDEPTHSTENCILSURFACE, reinterpret_cast<void*>(&create_depth_buffer) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEPIXELSHADER,         reinterpret_cast<void*>(&create_shader) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATERENDERTARGET,        reinterpret_cast<void*>(&create_render_target) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATETEXTURE,             reinterpret_cast<void*>(&create_texture) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEVERTEXSHADER,        reinterpret_cast<void*>(&create_shader) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_DRAWPRIMITIVE,             reinterpret_cast<void*>(&draw_primitive) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETBACKBUFFER,             reinterpret_cast<void*>(&get_back_buffer) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE,    reinterpret_cast<void*>(&get_depth_buffer) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETDEVICECAPS,             reinterpret_cast<void*>(&get_device_capabilities) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETRENDERSTATE,            reinterpret_cast<void*>(&get_render_state) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETRENDERTARGET,           reinterpret_cast<void*>(&get_render_target) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE,    reinterpret_cast<void*>(&set_depth_buffer) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF,   reinterpret_cast<void*>(&set_pixel_constants) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETRENDERSTATE,            reinterpret_cast<void*>(&set_render_state) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETRENDERTARGET,           reinterpret_cast<void*>(&set_render_target) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETSCISSORRECT,            reinterpret_cast<void*>(&set_scissor) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETTEXTURE,                reinterpret_cast<void*>(&set_texture) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF,  reinterpret_cast<void*>(&set_vertex_constants) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVIEWPORT,               reinterpret_cast<void*>(&set_viewport) );
            set_device_method_func(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_STRETCHRECT,               reinterpret_cast<void*>(&stretch_rect) );

            for (auto* table_ptr : {&in_device_ptr->surface_table, &in_device_ptr->texture_table})
            {
                table_ptr->at(1) = reinterpret_cast<void*>(&add_reference);
                table_ptr->at(2) = reinterpret_cast<void*>(&release);
            }

            in_device_ptr->surface_table.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETCONTAINER)    = reinterpret_cast<void*>(&get_container);
            in_device_ptr->surface_table.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)         = reinterpret_cast<void*>(&get_description);
            in_device_ptr->texture_table.at(D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETLEVELCOUNT)   = reinterpret_cast<void*>(&get_level_count);
            in_device_ptr->texture_table.at(D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL) = reinterpret_cast<void*>(&get_surface_level);
            in_device_ptr->vtable_ptr                                                             = in_device_ptr->device_table.data();
        }
    }
}

#endif /* TESTS_FAKE_D3D9_PICTURE_DEVICE_H */
