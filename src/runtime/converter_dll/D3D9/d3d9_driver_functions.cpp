/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_driver_functions.h"

#include "common/vtable.h"
#include "interception/hooks/common/vtable_registry.h"

/* The original function of a method, or the one in the virtual table if the method is not hooked. */
template<typename FunctionPointer>
static FunctionPointer get_driver_method_ptr(void*           in_object_ptr,
                                             const uint32_t& in_vtable_index);

template<typename FunctionPointer>
static FunctionPointer get_driver_method_ptr(void*           in_object_ptr,
                                             const uint32_t& in_vtable_index)
{
    void* const original_func_ptr = Interception::Hooks::Common::VTableRegistry::get_ptr()->get_original_function_ptr(in_object_ptr,
                                                                                                                      in_vtable_index);

    return (original_func_ptr != nullptr) ? reinterpret_cast<FunctionPointer>              (original_func_ptr)
                                          : APIInterceptor::get_method_ptr<FunctionPointer>(in_object_ptr,
                                                                                            in_vtable_index);
}

Stereo::ConverterDLL::D3D9DriverFunctions Stereo::ConverterDLL::D3D9DriverFunctions::load(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr)
{
    D3D9DriverFunctions result;

    result.clear_func_ptr                          = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CLEAR>                      (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CLEAR);
    result.color_fill_func_ptr                     = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_COLORFILL>                  (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_COLORFILL);
    result.create_offscreen_plain_surface_func_ptr = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE>(in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE);
    result.create_pixel_shader_func_ptr            = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATEPIXELSHADER>          (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEPIXELSHADER);
    result.create_render_target_func_ptr           = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATERENDERTARGET>         (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATERENDERTARGET);
    result.create_texture_func_ptr                 = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATETEXTURE>              (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATETEXTURE);
    result.create_vertex_shader_func_ptr           = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CREATEVERTEXSHADER>         (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEVERTEXSHADER);
    result.draw_indexed_primitive_func_ptr         = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE>       (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE);
    result.draw_primitive_func_ptr                 = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_DRAWPRIMITIVE>              (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_DRAWPRIMITIVE);
    result.get_back_buffer_func_ptr                = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETBACKBUFFER>              (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETBACKBUFFER);
    result.get_depth_stencil_surface_func_ptr      = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE>     (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE);
    result.get_render_target_data_func_ptr         = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETRENDERTARGETDATA>        (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETRENDERTARGETDATA);
    result.get_scissor_rect_func_ptr               = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETSCISSORRECT>             (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETSCISSORRECT);
    result.get_vertex_shader_constants_func_ptr    = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF>   (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF);
    result.get_viewport_func_ptr                   = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETVIEWPORT>                (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVIEWPORT);
    result.set_depth_stencil_surface_func_ptr      = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE>     (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE);
    result.set_render_target_func_ptr              = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETRENDERTARGET>            (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETRENDERTARGET);
    result.set_scissor_rect_func_ptr               = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETSCISSORRECT>             (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETSCISSORRECT);
    result.set_texture_func_ptr                    = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETTEXTURE>                 (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETTEXTURE);
    result.set_viewport_func_ptr                   = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVIEWPORT>                (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVIEWPORT);
    result.stretch_rect_func_ptr                   = get_driver_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_STRETCHRECT>                (in_device_ptr,
                                                                                                                                                        Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_STRETCHRECT);

    return result;
}
