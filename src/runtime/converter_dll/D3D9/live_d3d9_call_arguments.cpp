/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/live_d3d9_call_arguments.h"

#include "common/callbacks.h"

Stereo::ConverterDLL::LiveD3D9CallArguments::LiveD3D9CallArguments(const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
    :m_arguments_ptr(in_arguments_ptr)
{
    /* Stub */
}

bool Stereo::ConverterDLL::LiveD3D9CallArguments::get_created_object(const size_t& in_n_argument,
                                                                     void**        out_object_ptr_ptr,
                                                                     std::string*  out_error_ptr) const
{
    /* The hook has already read the pointer that the call has written. */
    return get_object(in_n_argument,
                      out_object_ptr_ptr,
                      out_error_ptr);
}

bool Stereo::ConverterDLL::LiveD3D9CallArguments::get_data(const size_t& in_n_argument,
                                                           const size_t& in_n_bytes,
                                                           const void**  out_data_ptr_ptr,
                                                           std::string*  out_error_ptr) const
{
    const auto& argument = m_arguments_ptr[in_n_argument];
    bool        result   = true;

    *out_data_ptr_ptr = nullptr;

    if (argument.type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
    {
        const void* data_ptr = nullptr;
        uint32_t    n_bytes  = 0;

        result = APIInterceptor::get_data_chunk(argument.get_data_chunk_id(),
                                               &data_ptr,
                                               &n_bytes);

        /* The hook makes an empty chunk of a null pointer. */
        if (result       &&
            n_bytes != 0)
        {
            *out_data_ptr_ptr = data_ptr;
            result            = (n_bytes >= in_n_bytes);
        }
    }
    else
    {
        *out_data_ptr_ptr = argument.get_ptr();
    }

    if (result == false)
    {
        *out_error_ptr = "The data that the application gives to a call is not known";
    }

    return result;
}

bool Stereo::ConverterDLL::LiveD3D9CallArguments::get_object(const size_t& in_n_argument,
                                                             void**        out_object_ptr_ptr,
                                                             std::string*  out_error_ptr) const
{
    (void) out_error_ptr;

    *out_object_ptr_ptr = const_cast<void*>(m_arguments_ptr[in_n_argument].get_ptr() );

    return true;
}

uint32_t Stereo::ConverterDLL::LiveD3D9CallArguments::get_u32(const size_t& in_n_argument) const
{
    return m_arguments_ptr[in_n_argument].get_u32();
}
