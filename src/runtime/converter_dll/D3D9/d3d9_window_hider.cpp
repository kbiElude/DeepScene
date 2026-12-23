/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_window_hider.h"

#include "common/vtable.h"
#include "own_call_scope.h"

Stereo::ConverterDLL::D3D9WindowHider::D3D9WindowHider()
    :m_is_enabled(false)
{
    /* Stub */
}

bool Stereo::ConverterDLL::D3D9WindowHider::hide_windows_of(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                            std::string*                                 out_error_ptr)
{
    Interception::Hooks::D3D9::D3DDEVICE_CREATION_PARAMETERS creation_parameters = {};
    HRESULT                                                  hresult             = S_OK;
    Interception::Hooks::D3D9::D3DPRESENT_PARAMETERS         present_parameters  = {};
    bool                                                     result              = false;
    Interception::Hooks::D3D9::IDirect3DSwapChain9*          swap_chain_ptr      = nullptr;

    if (m_is_enabled == false)
    {
        result = true;

        goto end;
    }

    /* The calls are the converter's own. That ends before the windows are hidden, which sends messages to the application. */
    {
        const OwnCallScope own_call_scope;

        const auto get_creation_parameters_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETCREATIONPARAMETERS>(in_device_ptr,
                                                                                                                                                            Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETCREATIONPARAMETERS);
        const auto get_swap_chain_func_ptr          = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETSWAPCHAIN>         (in_device_ptr,
                                                                                                                                                            Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETSWAPCHAIN);

        hresult = get_creation_parameters_func_ptr(in_device_ptr,
                                                  &creation_parameters);

        if (SUCCEEDED(hresult) )
        {
            hresult = get_swap_chain_func_ptr(in_device_ptr,
                                              0, /* iSwapChain */
                                             &swap_chain_ptr);
        }

        if (SUCCEEDED(hresult) )
        {
            const auto get_present_parameters_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSWAPCHAIN9_GETPRESENTPARAMETERS>(swap_chain_ptr,
                                                                                                                                                                 Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSWAPCHAIN9_GETPRESENTPARAMETERS);

            hresult = get_present_parameters_func_ptr(swap_chain_ptr,
                                                     &present_parameters);

            APIInterceptor::release_object(swap_chain_ptr);
        }
    }

    if (FAILED(hresult) )
    {
        *out_error_ptr = "The device does not tell its windows";

        goto end;
    }

    if (present_parameters.Windowed == FALSE)
    {
        *out_error_ptr = "The application fills the screen: it has to run in a window while a viewer shows its images";

        goto end;
    }

    m_invisible_window_manager.add(present_parameters.hDeviceWindow);
    m_invisible_window_manager.add(creation_parameters.hFocusWindow);

    result = true;

end:
    return result;
}

void Stereo::ConverterDLL::D3D9WindowHider::keep_windows_invisible()
{
    /* There is none to hide until a window was added, which takes that this is enabled. */
    m_invisible_window_manager.keep_invisible();
}

void Stereo::ConverterDLL::D3D9WindowHider::set_is_enabled(const bool& in_is_enabled)
{
    m_is_enabled = in_is_enabled;
}
