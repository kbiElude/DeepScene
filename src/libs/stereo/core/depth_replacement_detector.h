/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CORE_DEPTH_REPLACEMENT_DETECTOR_H
#define STEREO_CORE_DEPTH_REPLACEMENT_DETECTOR_H

#include "common/api_function_argument.h"
#include "common/types.h"
#include <stdint.h>

namespace Stereo
{
    namespace Core
    {
        /* Finds the calls at which a pass ends: after them, the depth buffer no longer holds what the pass has drawn. */
        class DepthReplacementDetector
        {
        public:
            /* Whether the call, of Direct3D 9 or OpenGL, clears the depth buffer or binds another one. */
            static bool is_depth_replaced(const APIInterceptor::APIFunction&         in_function,
                                          const uint32_t&                            in_n_arguments,
                                          const APIInterceptor::APIFunctionArgument* in_arguments_ptr);
        };
    }
}

#endif /* STEREO_CORE_DEPTH_REPLACEMENT_DETECTOR_H */
