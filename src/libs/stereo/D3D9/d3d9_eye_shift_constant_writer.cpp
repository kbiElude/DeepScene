/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_eye_shift_constant_writer.h"

Stereo::D3D9::D3D9EyeShiftConstantWriter::D3D9EyeShiftConstantWriter()
    :m_is_known(false)
{
    /* Stub */
}

bool Stereo::D3D9::D3D9EyeShiftConstantWriter::check_is_kept(const Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF& in_get_constants_func_ptr,
                                                             Interception::Hooks::D3D9::IDirect3DDevice9*                                    in_device_ptr,
                                                             const uint32_t&                                                                 in_shift_register) const
{
    bool result = true;

    if (m_is_known)
    {
        constexpr UINT N_REGISTERS = 1;

        float         constant_fp32vec4[4] = {};
        const HRESULT hresult              = in_get_constants_func_ptr(in_device_ptr,
                                                                       in_shift_register,
                                                                       constant_fp32vec4,
                                                                       N_REGISTERS);

        result = (hresult              >= 0                               &&
                  constant_fp32vec4[0] == m_written_shift.x_offset        &&
                  constant_fp32vec4[1] == m_written_shift.x_offset_per_w);
    }

    return result;
}

void Stereo::D3D9::D3D9EyeShiftConstantWriter::forget()
{
    m_is_known = false;
}

bool Stereo::D3D9::D3D9EyeShiftConstantWriter::write(const Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF& in_set_constants_func_ptr,
                                                     Interception::Hooks::D3D9::IDirect3DDevice9*                                    in_device_ptr,
                                                     const uint32_t&                                                                 in_shift_register,
                                                     const Core::EyeShift&                                                           in_eye_shift,
                                                     std::string*                                                                    out_error_ptr)
{
    const bool is_written = (m_is_known                                                       &&
                             m_written_shift.x_offset       == in_eye_shift.x_offset          &&
                             m_written_shift.x_offset_per_w == in_eye_shift.x_offset_per_w);
    bool       result     = true;

    if (is_written == false)
    {
        constexpr UINT N_REGISTERS = 1;

        const float   constant_fp32vec4[4] = {in_eye_shift.x_offset,
                                              in_eye_shift.x_offset_per_w,
                                              0.0f,
                                              0.0f};
        const HRESULT hresult              = in_set_constants_func_ptr(in_device_ptr,
                                                                       in_shift_register,
                                                                       constant_fp32vec4,
                                                                       N_REGISTERS);

        m_is_known      = (hresult >= 0);
        m_written_shift = in_eye_shift;
        result          = m_is_known;

        if (result == false)
        {
            *out_error_ptr = "The device does not take the shift of the eye in the vertex shader constant c" +
                             std::to_string(in_shift_register)                                             +
                             ".";
        }
    }

    return result;
}
