/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * What the call builders of the Direct3D 8 and 9 tests have in common: a workload, addresses for its objects, and calls that are added to it as
 * the dumper would have written them.
 */
#ifndef TESTS_D3D_CALL_BUILDER_BASE_H
#define TESTS_D3D_CALL_BUILDER_BASE_H

#include "capture/api_dump_loader/api_dump_loader.h"
#include "common/api_function_argument.h"
#include <stdint.h>
#include <vector>

namespace Tests
{
    class D3DCallBuilderBase
    {
    public:
        typedef std::vector<APIInterceptor::APIFunctionArgument> ArgumentVector;

        /* The out arguments default to the in arguments. The returned value is that of a HRESULT-returning method. */
        void add_call(const APIInterceptor::APIFunction&         in_function,
                      const ArgumentVector&                      in_arguments,
                      const ArgumentVector&                      in_out_arguments = {},
                      const APIInterceptor::APIFunctionArgument& in_returned_value = APIInterceptor::APIFunctionArgument::create_i32(0));

        /* A call to a device method; the device is the first argument. */
        void add_device_call(const APIInterceptor::APIFunction& in_function,
                             const ArgumentVector&              in_arguments);

        /* The address which the next object will have, as the dumped process would see it. */
        uint64_t allocate_address();

        /* The next call of a device method returns a negative HRESULT. */
        void fail_next_device_call();

        uint64_t                                get_device_address () const;
        const Capture::APIDumpLoader::Workload& get_workload       () const;
        APIInterceptor::APIFunctionArgument     make_chunk_argument(const std::vector<uint8_t>& in_data_u8_vec);

        static APIInterceptor::APIFunctionArgument make_pointer_argument(const uint64_t& in_address);

    protected:
        D3DCallBuilderBase();

        uint64_t                         m_device_address;
        Capture::APIDumpLoader::Workload m_workload;

    private:
        bool     m_fails_next_device_call;
        uint64_t m_next_address;
        uint64_t m_next_timestamp;
    };
}

#endif /* TESTS_D3D_CALL_BUILDER_BASE_H */
