/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/depth_replacement_detector.h"

#include "common/argument_reader.h"
#include "interception/hooks/D3D9/types.h"

bool Stereo::Core::DepthReplacementDetector::is_depth_replaced(const APIInterceptor::APIFunction&         in_function,
                                                               const uint32_t&                            in_n_arguments,
                                                               const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    uint32_t depth_flag       = 0;
    uint32_t n_flags_argument = 0;
    bool     result           = false;

    switch (in_function)
    {
        /* Clear(self, Count, pRects, Flags, Color, Z, Stencil) */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR:
        {
            depth_flag       = Interception::Hooks::D3D9::D3DCLEAR_ZBUFFER;
            n_flags_argument = 3;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE:
        {
            result = true;

            break;
        }

        /* glClear(mask) */
        case APIInterceptor::APIFUNCTION_GL_GLCLEAR:
        {
            constexpr uint32_t DEPTH_BUFFER_BIT = 0x00000100;

            depth_flag = DEPTH_BUFFER_BIT;

            break;
        }

        default:
        {
            break;
        }
    }

    if (depth_flag     != 0                &&
        in_n_arguments >  n_flags_argument)
    {
        uint32_t flags = 0;

        const bool is_read = APIInterceptor::read_number(in_arguments_ptr[n_flags_argument],
                                                        &flags);

        result = (is_read                    &&
                  (flags & depth_flag) != 0);
    }

    return result;
}
