/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_DRIVER_FUNCTIONS_H
#define STEREO_CONVERTERDLL_D3D9_DRIVER_FUNCTIONS_H

#include "interception/hooks/D3D9/types.h"

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The methods of the device that the converter calls, past the hooks: a hook looks for callbacks and checks the virtual table, which the calls of the converter do not need. */
        struct D3D9DriverFunctions
        {
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CLEAR                       clear_func_ptr                          = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_COLORFILL                   color_fill_func_ptr                     = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE create_offscreen_plain_surface_func_ptr = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATEPIXELSHADER           create_pixel_shader_func_ptr            = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATERENDERTARGET          create_render_target_func_ptr           = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATETEXTURE               create_texture_func_ptr                 = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATEVERTEXSHADER          create_vertex_shader_func_ptr           = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE        draw_indexed_primitive_func_ptr         = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_DRAWPRIMITIVE               draw_primitive_func_ptr                 = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETBACKBUFFER               get_back_buffer_func_ptr                = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE      get_depth_stencil_surface_func_ptr      = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETRENDERTARGETDATA         get_render_target_data_func_ptr         = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETSCISSORRECT              get_scissor_rect_func_ptr               = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF    get_vertex_shader_constants_func_ptr    = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETVIEWPORT                 get_viewport_func_ptr                   = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE      set_depth_stencil_surface_func_ptr      = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETRENDERTARGET             set_render_target_func_ptr              = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETSCISSORRECT              set_scissor_rect_func_ptr               = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETTEXTURE                  set_texture_func_ptr                    = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVIEWPORT                 set_viewport_func_ptr                   = nullptr;
            Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_STRETCHRECT                 stretch_rect_func_ptr                   = nullptr;

            /* The functions of a device whose virtual table is hooked. */
            static D3D9DriverFunctions load(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr);
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_DRIVER_FUNCTIONS_H */
