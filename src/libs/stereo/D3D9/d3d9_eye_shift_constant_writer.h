/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_EYE_SHIFT_CONSTANT_WRITER_H
#define STEREO_D3D9_D3D9_EYE_SHIFT_CONSTANT_WRITER_H

#include "interception/hooks/D3D9/types.h"
#include "stereo/core/types.h"
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace D3D9
    {
        /* Writes the shift of an eye to the vertex shader constant from which the edited shaders read it (see Analysis::Recipe::ShaderEditSet): the x of the constant
         * is EyeShift::x_offset, the y EyeShift::x_offset_per_w. A value that the constant already has is not written again.
         */
        class D3D9EyeShiftConstantWriter
        {
        public:
            D3D9EyeShiftConstantWriter();

            /* Whether the constant still has the shift that was written last: an application that writes the constant itself would undo the shift. True if nothing was written yet. */
            bool check_is_kept(const Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF& in_get_constants_func_ptr,
                               Interception::Hooks::D3D9::IDirect3DDevice9*                                    in_device_ptr,
                               const uint32_t&                                                                 in_shift_register) const;

            /* To be called when something else may have changed the constant: a reset or a new device, or a state block that was applied. */
            void forget();

            /* The caller says which function sets constants: the converter gives that of the driver, past its own hooks. Returns false, with the reason in the
             * error, if the device refuses.
             */
            bool write(const Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF& in_set_constants_func_ptr,
                       Interception::Hooks::D3D9::IDirect3DDevice9*                                    in_device_ptr,
                       const uint32_t&                                                                 in_shift_register,
                       const Core::EyeShift&                                                           in_eye_shift,
                       std::string*                                                                    out_error_ptr);

        private:
            bool           m_is_known;      /* whether the constant has m_written_shift */
            Core::EyeShift m_written_shift;
        };
    }
}

#endif /* STEREO_D3D9_D3D9_EYE_SHIFT_CONSTANT_WRITER_H */
