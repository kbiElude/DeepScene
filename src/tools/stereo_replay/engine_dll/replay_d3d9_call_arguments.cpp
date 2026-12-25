/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "replay_d3d9_call_arguments.h"

Stereo::Replay::EngineDLL::ReplayD3D9CallArguments::ReplayD3D9CallArguments(const Capture::APIDumpLoader::DumpedAPICall&       in_call,
                                                                            const ::Replay::ReplayEngineDLL::IChunkSource&     in_chunk_source,
                                                                            const ::Replay::ReplayEngineDLL::D3DReplayContext& in_context)
    :m_call        (in_call),
     m_chunk_source(in_chunk_source),
     m_context     (in_context)
{
    /* Stub */
}

bool Stereo::Replay::EngineDLL::ReplayD3D9CallArguments::get_created_object(const size_t& in_n_argument,
                                                                            void**        out_object_ptr_ptr,
                                                                            std::string*  out_error_ptr) const
{
    bool result = true;

    *out_object_ptr_ptr = nullptr;

    if (m_call.arg_out_vec.size() > in_n_argument)
    {
        result = m_context.get_live_object(m_call.arg_out_vec.at(in_n_argument),
                                           out_object_ptr_ptr,
                                           out_error_ptr);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::ReplayD3D9CallArguments::get_data(const size_t& in_n_argument,
                                                                  const size_t& in_n_bytes,
                                                                  const void**  out_data_ptr_ptr,
                                                                  std::string*  out_error_ptr) const
{
    bool result = false;

    *out_data_ptr_ptr = nullptr;

    if (m_call.arg_in_vec.size() > in_n_argument)
    {
        const auto& argument = m_call.arg_in_vec.at(in_n_argument);

        if (argument.type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
        {
            const Capture::APIDumpLoader::DataChunk* const chunk_ptr = m_chunk_source.get_data_chunk_ptr(argument.get_data_chunk_id() );

            if (chunk_ptr != nullptr)
            {
                /* A null pointer is recorded as an empty chunk. */
                result = (chunk_ptr->size() == 0          ||
                          chunk_ptr->size() >= in_n_bytes);

                if (result                 &&
                    chunk_ptr->size() != 0)
                {
                    *out_data_ptr_ptr = chunk_ptr->data();
                }
            }
        }
        else
        {
            result = (argument.get_ptr_as_u64() == 0);
        }
    }

    if (result == false)
    {
        *out_error_ptr = "The workload does not have the data that the application gave to a call.";
    }

    return result;
}

bool Stereo::Replay::EngineDLL::ReplayD3D9CallArguments::get_object(const size_t& in_n_argument,
                                                                    void**        out_object_ptr_ptr,
                                                                    std::string*  out_error_ptr) const
{
    const auto& argument = m_call.arg_in_vec.at(in_n_argument);
    bool        result   = true;

    *out_object_ptr_ptr = nullptr;

    if (argument.get_ptr_as_u64() != 0)
    {
        result = m_context.get_live_object(argument,
                                           out_object_ptr_ptr,
                                           out_error_ptr);
    }

    return result;
}

uint32_t Stereo::Replay::EngineDLL::ReplayD3D9CallArguments::get_u32(const size_t& in_n_argument) const
{
    return m_call.arg_in_vec.at(in_n_argument).get_u32();
}
