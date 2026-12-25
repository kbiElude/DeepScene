/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_LIVE_D3D9_CALL_ARGUMENTS_H
#define STEREO_CONVERTERDLL_LIVE_D3D9_CALL_ARGUMENTS_H

#include "common/api_function_argument.h"
#include "stereo/D3D9/i_d3d9_call_arguments.h"

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The arguments of a call that the application is making, as a callback gets them. */
        class LiveD3D9CallArguments : public Stereo::D3D9::ID3D9CallArguments
        {
        public:
            /* The arguments must outlive the object. */
            explicit LiveD3D9CallArguments(const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            /* Known in the callback after the call. */
            bool     get_created_object(const size_t& in_n_argument,
                                        void**        out_object_ptr_ptr,
                                        std::string*  out_error_ptr) const override;
            bool     get_data          (const size_t& in_n_argument,
                                        const size_t& in_n_bytes,
                                        const void**  out_data_ptr_ptr,
                                        std::string*  out_error_ptr) const override;
            bool     get_object        (const size_t& in_n_argument,
                                        void**        out_object_ptr_ptr,
                                        std::string*  out_error_ptr) const override;
            uint32_t get_u32           (const size_t& in_n_argument) const override;

        private:
            const APIInterceptor::APIFunctionArgument* m_arguments_ptr;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_LIVE_D3D9_CALL_ARGUMENTS_H */
