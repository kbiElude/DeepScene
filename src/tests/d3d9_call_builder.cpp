/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "d3d9_call_builder.h"

constexpr uint32_t POOL_DEFAULT = 0;

uint64_t Tests::D3D9CallBuilder::add_object_call(const APIInterceptor::APIFunction& in_function,
                                                 const uint64_t&                    in_this_address,
                                                 const ArgumentVector&              in_arguments,
                                                 const ArgumentVector&              in_trailing_arguments)
{
    const uint64_t result           = allocate_address();
    const uint64_t variable_address = allocate_address();

    ArgumentVector arguments;
    ArgumentVector out_arguments;

    arguments.push_back(make_pointer_argument(in_this_address) );
    arguments.insert   (arguments.end(),
                        in_arguments.begin(),
                        in_arguments.end() );

    out_arguments = arguments;

    arguments.push_back    (make_pointer_argument(variable_address) );
    out_arguments.push_back(make_pointer_argument(result) );

    arguments.insert    (arguments.end(),
                         in_trailing_arguments.begin(),
                         in_trailing_arguments.end() );
    out_arguments.insert(out_arguments.end(),
                         in_trailing_arguments.begin(),
                         in_trailing_arguments.end() );

    add_call(in_function,
             arguments,
             out_arguments);

    return result;
}

void Tests::D3D9CallBuilder::clear(const uint32_t& in_flags)
{
    constexpr uint32_t COLOR   = 0xFF000000;
    constexpr float    DEPTH   = 1.0f;
    constexpr uint32_t N_RECTS = 0;
    constexpr uint32_t STENCIL = 0;

    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR,
                    {APIInterceptor::APIFunctionArgument::create_u32 (N_RECTS),
                     make_pointer_argument                           (0),
                     APIInterceptor::APIFunctionArgument::create_u32 (in_flags),
                     APIInterceptor::APIFunctionArgument::create_u32 (COLOR),
                     APIInterceptor::APIFunctionArgument::create_fp32(DEPTH),
                     APIInterceptor::APIFunctionArgument::create_u32 (STENCIL),
                     make_chunk_argument                             ({})});
}

void Tests::D3D9CallBuilder::color_fill(const uint64_t& in_surface_address,
                                        const RECT*     in_rectangle_ptr,
                                        const uint32_t& in_color)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_COLORFILL,
                    {make_pointer_argument                          (in_surface_address),
                     make_rectangle_argument                        (in_rectangle_ptr),
                     APIInterceptor::APIFunctionArgument::create_u32(in_color)});
}

uint64_t Tests::D3D9CallBuilder::create_device()
{
    constexpr uint32_t ADAPTER              = 0;
    constexpr uint32_t BEHAVIOR_FLAGS       = 64; /* D3DCREATE_HARDWARE_VERTEXPROCESSING */
    constexpr uint32_t DIRECT3D_SDK_VERSION = 32;
    constexpr uint32_t HEIGHT               = 600;
    constexpr uint32_t WIDTH                = 800;

    /* D3DPRESENT_PARAMETERS as a 32-bit process lays it out: 14 values of 4 bytes, the window included. */
    const uint32_t value_u32vec14[14] =
    {
        WIDTH,
        HEIGHT,
        Interception::Hooks::D3D9::D3DFMT_X8R8G8B8,
        1,                                         /* BackBufferCount        */
        0,                                         /* MultiSampleType        */
        0,                                         /* MultiSampleQuality     */
        1,                                         /* SwapEffect             */
        0,                                         /* hDeviceWindow          */
        1,                                         /* Windowed               */
        1,                                         /* EnableAutoDepthStencil */
        Interception::Hooks::D3D9::D3DFMT_D24S8,
        0,                                         /* Flags                  */
        0,                                         /* refresh rate           */
        0                                          /* PresentationInterval   */
    };

    const uint64_t       d3d9_address        = allocate_address();
    const auto*          parameters_byte_ptr = reinterpret_cast<const uint8_t*>(value_u32vec14);
    std::vector<uint8_t> parameters_u8_vec(parameters_byte_ptr,
                                           parameters_byte_ptr + sizeof(value_u32vec14) );

    add_call(APIInterceptor::APIFUNCTION_D3D9_DIRECT3DCREATE9,
             {APIInterceptor::APIFunctionArgument::create_u32(DIRECT3D_SDK_VERSION)},
             {},
             make_pointer_argument(d3d9_address) );

    m_device_address = add_object_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE,
                                       d3d9_address,
                                       {APIInterceptor::APIFunctionArgument::create_u32(ADAPTER),
                                        APIInterceptor::APIFunctionArgument::create_u32(Interception::Hooks::D3D9::D3DDEVTYPE_HAL),
                                        make_pointer_argument                          (0),
                                        APIInterceptor::APIFunctionArgument::create_u32(BEHAVIOR_FLAGS),
                                        make_chunk_argument                            (parameters_u8_vec)},
                                       {});

    return m_device_address;
}

uint64_t Tests::D3D9CallBuilder::create_from_data(const APIInterceptor::APIFunction& in_function,
                                                  const std::vector<uint8_t>&        in_data_u8_vec)
{
    return add_object_call(in_function,
                           m_device_address,
                           {make_pointer_argument(0)},
                           {make_chunk_argument(in_data_u8_vec)});
}

uint64_t Tests::D3D9CallBuilder::create_index_buffer(const uint32_t& in_length)
{
    constexpr uint32_t NO_USAGE = 0;

    return add_object_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEINDEXBUFFER,
                           m_device_address,
                           {APIInterceptor::APIFunctionArgument::create_u32(in_length),
                            APIInterceptor::APIFunctionArgument::create_u32(NO_USAGE),
                            APIInterceptor::APIFunctionArgument::create_u32(Interception::Hooks::D3D9::D3DFMT_INDEX16),
                            APIInterceptor::APIFunctionArgument::create_u32(POOL_DEFAULT)},
                           {make_pointer_argument(0)});
}

uint64_t Tests::D3D9CallBuilder::create_pixel_shader(const std::vector<uint8_t>& in_function_u8_vec)
{
    return create_from_data(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEPIXELSHADER,
                            in_function_u8_vec);
}

uint64_t Tests::D3D9CallBuilder::create_target_texture(const uint32_t& in_width,
                                                       const uint32_t& in_height)
{
    constexpr uint32_t N_LEVELS            = 1;
    constexpr uint32_t USAGE_RENDER_TARGET = 1;

    return add_object_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATETEXTURE,
                           m_device_address,
                           {APIInterceptor::APIFunctionArgument::create_u32(in_width),
                            APIInterceptor::APIFunctionArgument::create_u32(in_height),
                            APIInterceptor::APIFunctionArgument::create_u32(N_LEVELS),
                            APIInterceptor::APIFunctionArgument::create_u32(USAGE_RENDER_TARGET),
                            APIInterceptor::APIFunctionArgument::create_u32(Interception::Hooks::D3D9::D3DFMT_A8R8G8B8),
                            APIInterceptor::APIFunctionArgument::create_u32(POOL_DEFAULT)},
                           {make_pointer_argument(0)});
}

uint64_t Tests::D3D9CallBuilder::create_vertex_buffer(const uint32_t& in_length)
{
    constexpr uint32_t NO_FVF   = 0;
    constexpr uint32_t NO_USAGE = 0;

    return add_object_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXBUFFER,
                           m_device_address,
                           {APIInterceptor::APIFunctionArgument::create_u32(in_length),
                            APIInterceptor::APIFunctionArgument::create_u32(NO_USAGE),
                            APIInterceptor::APIFunctionArgument::create_u32(NO_FVF),
                            APIInterceptor::APIFunctionArgument::create_u32(POOL_DEFAULT)},
                           {make_pointer_argument(0)});
}

uint64_t Tests::D3D9CallBuilder::create_vertex_declaration(const std::vector<uint8_t>& in_elements_u8_vec)
{
    return create_from_data(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXDECLARATION,
                            in_elements_u8_vec);
}

uint64_t Tests::D3D9CallBuilder::create_vertex_shader(const std::vector<uint8_t>& in_function_u8_vec)
{
    return create_from_data(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER,
                            in_function_u8_vec);
}

void Tests::D3D9CallBuilder::draw_indexed_primitive(const int32_t&  in_base_vertex,
                                                    const uint32_t& in_start_index,
                                                    const uint32_t& in_n_primitives)
{
    constexpr uint32_t MIN_VERTEX = 0;
    constexpr uint32_t N_VERTICES = 4;

    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE,
                    {APIInterceptor::APIFunctionArgument::create_u32(Interception::Hooks::D3D9::D3DPT_TRIANGLELIST),
                     APIInterceptor::APIFunctionArgument::create_i32(in_base_vertex),
                     APIInterceptor::APIFunctionArgument::create_u32(MIN_VERTEX),
                     APIInterceptor::APIFunctionArgument::create_u32(N_VERTICES),
                     APIInterceptor::APIFunctionArgument::create_u32(in_start_index),
                     APIInterceptor::APIFunctionArgument::create_u32(in_n_primitives)});
}

uint64_t Tests::D3D9CallBuilder::get_back_buffer()
{
    constexpr uint32_t BACK_BUFFER_INDEX     = 0;
    constexpr uint32_t BACK_BUFFER_TYPE_MONO = 0;
    constexpr uint32_t SWAP_CHAIN_INDEX      = 0;

    return add_object_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETBACKBUFFER,
                           m_device_address,
                           {APIInterceptor::APIFunctionArgument::create_u32(SWAP_CHAIN_INDEX),
                            APIInterceptor::APIFunctionArgument::create_u32(BACK_BUFFER_INDEX),
                            APIInterceptor::APIFunctionArgument::create_u32(BACK_BUFFER_TYPE_MONO)},
                           {});
}

uint64_t Tests::D3D9CallBuilder::get_surface_level(const uint64_t& in_texture_address,
                                                   const uint32_t& in_level)
{
    return add_object_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DTEXTURE9_GETSURFACELEVEL,
                           in_texture_address,
                           {APIInterceptor::APIFunctionArgument::create_u32(in_level)},
                           {});
}

uint64_t Tests::D3D9CallBuilder::get_swap_chain()
{
    constexpr uint32_t SWAP_CHAIN_INDEX = 0;

    return add_object_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETSWAPCHAIN,
                           m_device_address,
                           {APIInterceptor::APIFunctionArgument::create_u32(SWAP_CHAIN_INDEX)},
                           {});
}

uint64_t Tests::D3D9CallBuilder::get_swap_chain_back_buffer(const uint64_t& in_swap_chain_address)
{
    constexpr uint32_t BACK_BUFFER_INDEX     = 0;
    constexpr uint32_t BACK_BUFFER_TYPE_MONO = 0;

    return add_object_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSWAPCHAIN9_GETBACKBUFFER,
                           in_swap_chain_address,
                           {APIInterceptor::APIFunctionArgument::create_u32(BACK_BUFFER_INDEX),
                            APIInterceptor::APIFunctionArgument::create_u32(BACK_BUFFER_TYPE_MONO)},
                           {});
}

APIInterceptor::APIFunctionArgument Tests::D3D9CallBuilder::make_rectangle_argument(const RECT* in_rectangle_ptr)
{
    APIInterceptor::APIFunctionArgument result = make_pointer_argument(0);

    if (in_rectangle_ptr != nullptr)
    {
        const auto* rectangle_byte_ptr = reinterpret_cast<const uint8_t*>(in_rectangle_ptr);

        result = make_chunk_argument(std::vector<uint8_t>(rectangle_byte_ptr,
                                                          rectangle_byte_ptr + sizeof(RECT) ));
    }

    return result;
}

void Tests::D3D9CallBuilder::lock_vertex_buffer(const uint64_t& in_address,
                                                const uint32_t& in_offset,
                                                const uint32_t& in_n_bytes)
{
    constexpr uint32_t NO_FLAGS = 0;

    add_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DVERTEXBUFFER9_LOCK,
             {make_pointer_argument                          (in_address),
              APIInterceptor::APIFunctionArgument::create_u32(in_offset),
              APIInterceptor::APIFunctionArgument::create_u32(in_n_bytes),
              make_pointer_argument                          (0),
              APIInterceptor::APIFunctionArgument::create_u32(NO_FLAGS)});
}

void Tests::D3D9CallBuilder::present()
{
    /* The rectangles and the region follow the arguments of the method, in data chunks. */
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_PRESENT,
                    {make_pointer_argument(0),
                     make_pointer_argument(0),
                     make_pointer_argument(0),
                     make_pointer_argument(0),
                     make_chunk_argument  ({}),
                     make_chunk_argument  ({}),
                     make_chunk_argument  ({})});
}

void Tests::D3D9CallBuilder::set_depth_stencil_surface(const uint64_t& in_surface_address)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE,
                    {make_pointer_argument(in_surface_address)});
}

void Tests::D3D9CallBuilder::set_fvf(const uint32_t& in_fvf)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETFVF,
                    {APIInterceptor::APIFunctionArgument::create_u32(in_fvf)});
}

void Tests::D3D9CallBuilder::set_indices(const uint64_t& in_index_buffer_address)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETINDICES,
                    {make_pointer_argument(in_index_buffer_address)});
}

void Tests::D3D9CallBuilder::set_pixel_shader(const uint64_t& in_shader_address)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADER,
                    {make_pointer_argument(in_shader_address)});
}

void Tests::D3D9CallBuilder::set_render_state(const Interception::Hooks::D3D9::D3DRENDERSTATETYPE& in_state,
                                              const uint32_t&                                      in_value)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERSTATE,
                    {APIInterceptor::APIFunctionArgument::create_u32(in_state),
                     APIInterceptor::APIFunctionArgument::create_u32(in_value)});
}

void Tests::D3D9CallBuilder::set_render_target(const uint32_t& in_index,
                                               const uint64_t& in_surface_address)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERTARGET,
                    {APIInterceptor::APIFunctionArgument::create_u32(in_index),
                     make_pointer_argument                          (in_surface_address)});
}

void Tests::D3D9CallBuilder::set_sampler_state(const uint32_t& in_sampler,
                                               const uint32_t& in_state,
                                               const uint32_t& in_value)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSAMPLERSTATE,
                    {APIInterceptor::APIFunctionArgument::create_u32(in_sampler),
                     APIInterceptor::APIFunctionArgument::create_u32(in_state),
                     APIInterceptor::APIFunctionArgument::create_u32(in_value)});
}

void Tests::D3D9CallBuilder::set_scissor_rect(const RECT& in_rectangle)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT,
                    {make_rectangle_argument(&in_rectangle)});
}

void Tests::D3D9CallBuilder::set_stream_source(const uint32_t& in_stream,
                                               const uint64_t& in_vertex_buffer_address,
                                               const uint32_t& in_offset,
                                               const uint32_t& in_stride)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSTREAMSOURCE,
                    {APIInterceptor::APIFunctionArgument::create_u32(in_stream),
                     make_pointer_argument                          (in_vertex_buffer_address),
                     APIInterceptor::APIFunctionArgument::create_u32(in_offset),
                     APIInterceptor::APIFunctionArgument::create_u32(in_stride)});
}

void Tests::D3D9CallBuilder::set_stream_source_freq(const uint32_t& in_stream,
                                                    const uint32_t& in_setting)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSTREAMSOURCEFREQ,
                    {APIInterceptor::APIFunctionArgument::create_u32(in_stream),
                     APIInterceptor::APIFunctionArgument::create_u32(in_setting)});
}

void Tests::D3D9CallBuilder::set_texture(const uint32_t& in_sampler,
                                         const uint64_t& in_texture_address)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETTEXTURE,
                    {APIInterceptor::APIFunctionArgument::create_u32(in_sampler),
                     make_pointer_argument                          (in_texture_address)});
}

void Tests::D3D9CallBuilder::set_vertex_declaration(const uint64_t& in_declaration_address)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXDECLARATION,
                    {make_pointer_argument(in_declaration_address)});
}

void Tests::D3D9CallBuilder::set_vertex_shader(const uint64_t& in_shader_address)
{
    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER,
                    {make_pointer_argument(in_shader_address)});
}

void Tests::D3D9CallBuilder::set_vertex_shader_constant(const uint32_t&           in_first_constant,
                                                        const std::vector<float>& in_value_f32vec)
{
    constexpr size_t N_COMPONENTS = 4;

    const auto*          value_byte_ptr = reinterpret_cast<const uint8_t*>(in_value_f32vec.data() );
    const uint32_t       n_constants    = static_cast<uint32_t>           (in_value_f32vec.size() / N_COMPONENTS);
    std::vector<uint8_t> value_u8_vec    (value_byte_ptr,
                                          value_byte_ptr + in_value_f32vec.size() * sizeof(float) );

    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF,
                    {APIInterceptor::APIFunctionArgument::create_u32(in_first_constant),
                     make_pointer_argument                          (0),
                     APIInterceptor::APIFunctionArgument::create_u32(n_constants),
                     make_chunk_argument                            (value_u8_vec)});
}

void Tests::D3D9CallBuilder::stretch_rect(const uint64_t& in_source_address,
                                          const uint64_t& in_destination_address,
                                          const RECT*     in_destination_rectangle_ptr)
{
    constexpr uint32_t NO_FILTER = 0;

    add_device_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT,
                    {make_pointer_argument                          (in_source_address),
                     make_pointer_argument                          (0),
                     make_pointer_argument                          (in_destination_address),
                     make_rectangle_argument                        (in_destination_rectangle_ptr),
                     APIInterceptor::APIFunctionArgument::create_u32(NO_FILTER)});
}

void Tests::D3D9CallBuilder::unlock_vertex_buffer(const uint64_t&             in_address,
                                                  const std::vector<uint8_t>& in_data_u8_vec)
{
    add_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DVERTEXBUFFER9_UNLOCK,
             {make_pointer_argument(in_address),
              make_chunk_argument  (in_data_u8_vec)});
}
