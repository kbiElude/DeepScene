/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Builds workloads of a Direct3D 9 application, as the dumper would have written them, for the tests of the Direct3D 9 front end.
 */
#ifndef TESTS_D3D9_CALL_BUILDER_H
#define TESTS_D3D9_CALL_BUILDER_H

#include "d3d_call_builder_base.h"
#include "interception/hooks/D3D9/types.h"
#include <stdint.h>
#include <vector>

namespace Tests
{
    class D3D9CallBuilder : public D3DCallBuilderBase
    {
    public:
        void clear     (const uint32_t& in_flags);
        void color_fill(const uint64_t& in_surface_address,
                        const RECT*     in_rectangle_ptr,
                        const uint32_t& in_color);

        /* The create_* functions return the address of the new object. */

        /* 800x600 X8R8G8B8 with a D24S8 depth buffer. */
        uint64_t create_device            ();
        uint64_t create_index_buffer      (const uint32_t&             in_length);
        uint64_t create_pixel_shader      (const std::vector<uint8_t>& in_function_u8_vec);
        uint64_t create_target_texture    (const uint32_t&             in_width,
                                           const uint32_t&             in_height);
        uint64_t create_vertex_buffer     (const uint32_t&             in_length);
        uint64_t create_vertex_declaration(const std::vector<uint8_t>& in_elements_u8_vec);
        uint64_t create_vertex_shader     (const std::vector<uint8_t>& in_function_u8_vec);

        /* A list of triangles. */
        void draw_indexed_primitive(const int32_t&  in_base_vertex,
                                    const uint32_t& in_start_index,
                                    const uint32_t& in_n_primitives);

        /* The data of a lock comes with the unlock. */
        void lock_vertex_buffer  (const uint64_t&             in_address,
                                  const uint32_t&             in_offset,
                                  const uint32_t&             in_n_bytes);
        void unlock_vertex_buffer(const uint64_t&             in_address,
                                  const std::vector<uint8_t>& in_data_u8_vec);

        uint64_t get_back_buffer           ();
        uint64_t get_surface_level         (const uint64_t&                                      in_texture_address,
                                            const uint32_t&                                      in_level);
        uint64_t get_swap_chain            ();
        uint64_t get_swap_chain_back_buffer(const uint64_t&                                      in_swap_chain_address);
        void     present                   ();
        void     set_depth_stencil_surface (const uint64_t&                                      in_surface_address);
        void     set_fvf                   (const uint32_t&                                      in_fvf);
        void     set_indices               (const uint64_t&                                      in_index_buffer_address);
        void     set_pixel_shader          (const uint64_t&                                      in_shader_address);
        void     set_render_state          (const Interception::Hooks::D3D9::D3DRENDERSTATETYPE& in_state,
                                            const uint32_t&                                      in_value);
        void     set_render_target         (const uint32_t&                                      in_index,
                                            const uint64_t&                                      in_surface_address);
        void     set_sampler_state         (const uint32_t&                                      in_sampler,
                                            const uint32_t&                                      in_state,
                                            const uint32_t&                                      in_value);
        void     set_scissor_rect          (const RECT&                                          in_rectangle);
        void     set_stream_source         (const uint32_t&                                      in_stream,
                                            const uint64_t&                                      in_vertex_buffer_address,
                                            const uint32_t&                                      in_offset,
                                            const uint32_t&                                      in_stride);
        void     set_stream_source_freq    (const uint32_t&                                      in_stream,
                                            const uint32_t&                                      in_setting);
        void     set_texture               (const uint32_t&                                      in_sampler,
                                            const uint64_t&                                      in_texture_address);
        void     set_vertex_declaration    (const uint64_t&                                      in_declaration_address);
        void     set_vertex_shader         (const uint64_t&                                      in_shader_address);
        void     set_vertex_shader_constant(const uint32_t&                                      in_first_constant,
                                            const std::vector<float>&                            in_value_f32vec);
        void     stretch_rect              (const uint64_t&                                      in_source_address,
                                            const uint64_t&                                      in_destination_address,
                                            const RECT*                                          in_destination_rectangle_ptr);

    private:
        /* A Create* or Get* call that returns an object through an argument. The trailing arguments follow it. */
        uint64_t add_object_call(const APIInterceptor::APIFunction& in_function,
                                 const uint64_t&                    in_this_address,
                                 const ArgumentVector&              in_arguments,
                                 const ArgumentVector&              in_trailing_arguments);

        /* The elements or the tokens follow the arguments of the method, in a data chunk. */
        uint64_t create_from_data(const APIInterceptor::APIFunction& in_function,
                                  const std::vector<uint8_t>&        in_data_u8_vec);

        /* A null pointer for no rectangle. */
        APIInterceptor::APIFunctionArgument make_rectangle_argument(const RECT* in_rectangle_ptr);
    };
}

#endif /* TESTS_D3D9_CALL_BUILDER_H */
