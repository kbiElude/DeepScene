/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_draw_shift_binder.h"

#include "common/vtable.h"

Stereo::D3D9::D3D9DrawShiftBinder::D3D9DrawShiftBinder(const D3D9EditedShaderTable& in_shader_table)
    :m_is_known    (false),
     m_shader_table(in_shader_table)
{
    /* Stub */
}

bool Stereo::D3D9::D3D9DrawShiftBinder::bind(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                             const Core::EyeShift&                        in_eye_shift,
                                             const Core::HalfPixelCorrection&             in_half_pixel_correction,
                                             const uint32_t&                              in_n_frame,
                                             std::string*                                 out_error_ptr)
{
    bool result = true;

    if (m_is_known == false)
    {
        result = find_treatment(in_device_ptr,
                                in_n_frame,
                                out_error_ptr);
    }

    if (result)
    {
        const Core::EyeShift            draw_shift            = (m_treatment.is_shifted)       ? in_eye_shift
                                                                                               : Core::EyeShift();
        const Core::HalfPixelCorrection half_pixel_correction = (m_treatment.is_pixel_aligned) ? in_half_pixel_correction
                                                                                               : Core::HalfPixelCorrection();
        const auto                      set_func_ptr          = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF>(in_device_ptr,
                                                                                                                                                                         Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF);
        const uint32_t                  shift_register        = m_shader_table.get_shift_register();

        result = m_constant_writer.write(set_func_ptr,
                                         in_device_ptr,
                                         shift_register,
                                         draw_shift,
                                         half_pixel_correction,
                                         out_error_ptr);
    }

    return result;
}

bool Stereo::D3D9::D3D9DrawShiftBinder::check_shift_is_kept(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                            const uint32_t&                              in_n_frame,
                                                            std::string*                                 out_error_ptr) const
{
    const auto     get_func_ptr   = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF>(in_device_ptr,
                                                                                                                                             Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF);
    const uint32_t shift_register = m_shader_table.get_shift_register();
    const bool     result         = m_constant_writer.check_is_kept(get_func_ptr,
                                                                    in_device_ptr,
                                                                    shift_register);

    if (result == false)
    {
        *out_error_ptr = "The application writes the vertex shader constant c"             +
                         std::to_string(shift_register)                                    +
                         " in frame "                                                      +
                         std::to_string(in_n_frame)                                        +
                         ". The recipe needs a register that the application does not use.";
    }

    return result;
}

bool Stereo::D3D9::D3D9DrawShiftBinder::find_treatment(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                       const uint32_t&                              in_n_frame,
                                                       std::string*                                 out_error_ptr)
{
    Interception::Hooks::D3D9::IDirect3DPixelShader9*  pixel_shader_ptr  = nullptr;
    bool                                               result            = false;
    Interception::Hooks::D3D9::IDirect3DVertexShader9* vertex_shader_ptr = nullptr;

    if (m_shader_table.has_pixel_shader_list() )
    {
        *out_error_ptr = "The recipe says with the list shader_edits.pixel_shaders which draws are made for each eye. This part of the program shifts whole draws, and cannot do that.";

        goto end;
    }

    if (m_shader_table.needs_shaders_of_draws() )
    {
        const auto    get_pixel_shader_func_ptr  = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETPIXELSHADER> (in_device_ptr,
                                                                                                                                                   Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETPIXELSHADER);
        const auto    get_vertex_shader_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETVERTEXSHADER>(in_device_ptr,
                                                                                                                                                   Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVERTEXSHADER);
        const HRESULT pixel_shader_hresult       = get_pixel_shader_func_ptr (in_device_ptr,
                                                                             &pixel_shader_ptr);
        const HRESULT vertex_shader_hresult      = get_vertex_shader_func_ptr(in_device_ptr,
                                                                             &vertex_shader_ptr);

        if (pixel_shader_hresult  < 0 ||
            vertex_shader_hresult < 0)
        {
            *out_error_ptr = "The device does not say which shaders it draws with, and the recipe needs to know.";

            goto end;
        }
    }

    result     = m_shader_table.decide_treatment(vertex_shader_ptr,
                                                 pixel_shader_ptr,
                                                 in_n_frame,
                                                &m_treatment,
                                                 out_error_ptr);
    m_is_known = result;

end:
    if (pixel_shader_ptr != nullptr)
    {
        APIInterceptor::release_object(pixel_shader_ptr);
    }

    if (vertex_shader_ptr != nullptr)
    {
        APIInterceptor::release_object(vertex_shader_ptr);
    }

    return result;
}

void Stereo::D3D9::D3D9DrawShiftBinder::on_shaders_changed()
{
    m_is_known = false;
}

void Stereo::D3D9::D3D9DrawShiftBinder::on_state_replaced()
{
    m_is_known = false;

    m_constant_writer.forget();
}
