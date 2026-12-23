/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "d3d_call_builder_base.h"

Tests::D3DCallBuilderBase::D3DCallBuilderBase()
    :m_device_address        (0),
     m_fails_next_device_call(false),
     m_next_address          (0),
     m_next_timestamp        (0)
{
    constexpr uint64_t FIRST_ADDRESS   = 0x10000;
    constexpr uint64_t FIRST_TIMESTAMP = 1000;
    constexpr uint64_t QPC_FREQUENCY   = 10000000;

    m_next_address   = FIRST_ADDRESS;
    m_next_timestamp = FIRST_TIMESTAMP;

    m_workload.dumped_api_call_vec_ptr.reset(new Capture::APIDumpLoader::DumpedAPICallVector() );
    m_workload.dumped_surface_vec_ptr.reset (new Capture::APIDumpLoader::DumpedSurfaceVector() );

    m_workload.pointer_n_bytes = sizeof(uint32_t);
    m_workload.qpc_frequency   = QPC_FREQUENCY;
}

void Tests::D3DCallBuilderBase::add_call(const APIInterceptor::APIFunction&         in_function,
                                         const ArgumentVector&                      in_arguments,
                                         const ArgumentVector&                      in_out_arguments,
                                         const APIInterceptor::APIFunctionArgument& in_returned_value)
{
    constexpr uint32_t THREAD_ID           = 1;
    constexpr uint64_t TICKS_BETWEEN_CALLS = 10;

    Capture::APIDumpLoader::DumpedAPICall call;

    call.arg_in_vec         = in_arguments;
    call.arg_out_vec        = (in_out_arguments.empty() ) ? in_arguments
                                                         : in_out_arguments;
    call.func               = in_function;
    call.returned_value_ptr.reset(new APIInterceptor::APIFunctionArgument(in_returned_value) );
    call.thread_id          = THREAD_ID;
    call.timestamp_qpc      = m_next_timestamp;

    m_next_timestamp += TICKS_BETWEEN_CALLS;

    m_workload.dumped_api_call_vec_ptr->emplace_back(std::move(call) );
}

void Tests::D3DCallBuilderBase::add_device_call(const APIInterceptor::APIFunction& in_function,
                                                const ArgumentVector&              in_arguments)
{
    ArgumentVector arguments;

    arguments.push_back(make_pointer_argument(m_device_address) );
    arguments.insert   (arguments.end(),
                        in_arguments.begin(),
                        in_arguments.end() );

    add_call(in_function,
             arguments,
             {},
             APIInterceptor::APIFunctionArgument::create_i32((m_fails_next_device_call) ? -1
                                                                                        : 0) );

    m_fails_next_device_call = false;
}

uint64_t Tests::D3DCallBuilderBase::allocate_address()
{
    constexpr uint64_t ADDRESS_STEP = 0x10;

    const uint64_t result = m_next_address;

    m_next_address += ADDRESS_STEP;

    return result;
}

void Tests::D3DCallBuilderBase::fail_next_device_call()
{
    m_fails_next_device_call = true;
}

uint64_t Tests::D3DCallBuilderBase::get_device_address() const
{
    return m_device_address;
}

const Capture::APIDumpLoader::Workload& Tests::D3DCallBuilderBase::get_workload() const
{
    return m_workload;
}

APIInterceptor::APIFunctionArgument Tests::D3DCallBuilderBase::make_chunk_argument(const std::vector<uint8_t>& in_data_u8_vec)
{
    const uint32_t chunk_id = static_cast<uint32_t>(m_workload.data_chunk_ptr_vec.size() );

    m_workload.data_chunk_ptr_vec.emplace_back(new Capture::APIDumpLoader::DataChunk(in_data_u8_vec) );

    return APIInterceptor::APIFunctionArgument::create_data_chunk_id(chunk_id);
}

APIInterceptor::APIFunctionArgument Tests::D3DCallBuilderBase::make_pointer_argument(const uint64_t& in_address)
{
    return APIInterceptor::APIFunctionArgument::create_void_ptr(reinterpret_cast<void*>(static_cast<uintptr_t>(in_address) ));
}
