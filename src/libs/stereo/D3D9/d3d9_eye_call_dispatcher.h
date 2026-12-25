/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_EYE_CALL_DISPATCHER_H
#define STEREO_D3D9_D3D9_EYE_CALL_DISPATCHER_H

#include "common/types.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include "stereo/D3D9/d3d9_eye_call_repeater.h"
#include "stereo/D3D9/i_d3d9_call_arguments.h"
#include "stereo/D3D9/types.h"
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace D3D9
    {
        /* Knows what each Direct3D 9 function means for D3D9EyeCallRepeater, and hands it the calls of an application. The replay and the live converter both use it, so that they make the
         * same of an application. The owner makes the calls, and tells the repeater itself when a device is created, reset or released.
         *
         * Each function returns false, with the reason in the error, if a call cannot be made for both eyes.
         */
        class D3D9EyeCallDispatcher
        {
        public:
            /* Both must outlive the class. */
            D3D9EyeCallDispatcher(const D3D9EditedShaderTable& in_shader_table,
                                  D3D9EyeCallRepeater*         in_repeater_ptr);

            D3D9EyeCallDispatcher           (const D3D9EyeCallDispatcher&) = delete;
            D3D9EyeCallDispatcher& operator=(const D3D9EyeCallDispatcher&) = delete;

            /* Tells the repeater what a CREATION or a SETTING has made or set. Not to be called for a call that has failed. */
            bool follow_call(const APIInterceptor::APIFunction& in_function,
                             const ID3D9CallArguments&          in_arguments,
                             const uint32_t&                    in_n_frame,
                             std::string*                       out_error_ptr);

            static EyeCallKind get_kind(const APIInterceptor::APIFunction& in_function);

            /* Gets the repeater ready for a PREPARED call. */
            bool prepare_call(const APIInterceptor::APIFunction& in_function,
                              const ID3D9CallArguments&          in_arguments,
                              std::string*                       out_error_ptr);

            /* Has a REPEATED call made with in_call_func, once or for each eye. */
            bool repeat_call(const APIInterceptor::APIFunction&       in_function,
                             const ID3D9CallArguments&                in_arguments,
                             const D3D9EyeCallRepeater::CallFunction& in_call_func,
                             const uint32_t&                          in_n_frame,
                             std::string*                             out_error_ptr);

        private:
            bool follow_constants(const APIInterceptor::APIFunction& in_function,
                                  const ID3D9CallArguments&          in_arguments,
                                  const uint32_t&                    in_n_frame,
                                  std::string*                       out_error_ptr);

            bool repeat_copy(const ID3D9CallArguments&                in_arguments,
                             const D3D9EyeCallRepeater::CallFunction& in_call_func,
                             const uint32_t&                          in_n_frame,
                             std::string*                             out_error_ptr);

            D3D9EyeCallRepeater*         m_repeater_ptr;
            const D3D9EditedShaderTable& m_shader_table;
        };
    }
}

#endif /* STEREO_D3D9_D3D9_EYE_CALL_DISPATCHER_H */
