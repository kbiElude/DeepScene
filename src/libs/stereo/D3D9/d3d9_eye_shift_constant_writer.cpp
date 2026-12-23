/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_eye_shift_constant_writer.h"

Stereo::D3D9::D3D9EyeShiftConstantWriter::D3D9EyeShiftConstantWriter()
    :m_is_known        (false),
     m_written_constant()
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

        Constant      constant = {};
        const HRESULT hresult  = in_get_constants_func_ptr(in_device_ptr,
                                                           in_shift_register,
                                                           constant.data(),
                                                           N_REGISTERS);

        result = (hresult  >= 0                  &&
                  constant == m_written_constant);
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
                                                     const Core::HalfPixelCorrection&                                                in_half_pixel_correction,
                                                     std::string*                                                                    out_error_ptr)
{
    const Constant constant   = {in_eye_shift.x_offset,
                                 in_eye_shift.x_offset_per_w,
                                 in_half_pixel_correction.x,
                                 in_half_pixel_correction.y};
    const bool     is_written = (m_is_known                       &&
                                 constant   == m_written_constant);
    bool           result     = true;

    if (is_written == false)
    {
        constexpr UINT N_REGISTERS = 1;

        const HRESULT hresult = in_set_constants_func_ptr(in_device_ptr,
                                                          in_shift_register,
                                                          constant.data(),
                                                          N_REGISTERS);

        m_is_known         = (hresult >= 0);
        m_written_constant = constant;
        result             = m_is_known;

        if (result == false)
        {
            *out_error_ptr = "The device does not take the shift of the eye in the vertex shader constant c" +
                             std::to_string(in_shift_register)                                             +
                             ".";
        }
    }

    return result;
}
