/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Decides which Direct3D 9 functions the front end may leave out, and why, as D3D8FunctionPolicy does for Direct3D 8. What both versions have in
 * common is in D3DFunctionPolicy.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_D3D9_FUNCTION_POLICY_H
#define APIDUMPANALYSIS_FRONTENDS_D3D9_FUNCTION_POLICY_H

#include "common/types.h"

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class D3D9FunctionPolicy
            {
            public:
                /* Returns the reason why the front end neither follows the function nor can leave it out; null for any other function. Checked before
                 * is_left_out_by_design().
                 */
                static const char* get_unsupported_reason_ptr(const APIInterceptor::APIFunction& in_function);

                /* Returns true for a function that the front end does not follow and may leave out. */
                static bool is_left_out_by_design(const APIInterceptor::APIFunction& in_function);
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D9_FUNCTION_POLICY_H */
