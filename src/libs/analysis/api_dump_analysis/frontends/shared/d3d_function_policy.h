/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The part of the function policy that is the same in Direct3D 8 and 9. The policy of a version (D3D8FunctionPolicy, D3D9FunctionPolicy) looks
 * at its own functions first, then here.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_D3D_FUNCTION_POLICY_H
#define APIDUMPANALYSIS_FRONTENDS_D3D_FUNCTION_POLICY_H

#include "common/types.h"

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class D3DFunctionPolicy
            {
            public:
                /* Returns the reason why the front ends neither follow the function nor can leave it out; null for any other function. */
                static const char* get_unsupported_reason_ptr(const APIInterceptor::APIFunction& in_function);

                /* Returns true for a function that the front ends do not follow and may leave out. */
                static bool is_left_out_by_design(const APIInterceptor::APIFunction& in_function);
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D_FUNCTION_POLICY_H */
