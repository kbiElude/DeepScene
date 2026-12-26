/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_unwritten_depth_buffer.h"

#include "common/vtable.h"
#include "stereo/D3D9/d3d9_readable_depth_binder.h"

Stereo::D3D9::D3D9UnwrittenDepthBuffer::D3D9UnwrittenDepthBuffer()
    :m_has_draws  (false),
     m_height     (0),
     m_surface_ptr(nullptr),
     m_texture_ptr(nullptr),
     m_width      (0)
{
    /* Stub */
}

Stereo::D3D9::D3D9UnwrittenDepthBuffer::~D3D9UnwrittenDepthBuffer()
{
    release();
}

bool Stereo::D3D9::D3D9UnwrittenDepthBuffer::create(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                    const uint32_t&                              in_width,
                                                    const uint32_t&                              in_height,
                                                    std::string*                                 out_error_ptr)
{
    const bool is_there = (m_texture_ptr != nullptr   &&
                           m_height      == in_height &&
                           m_width       == in_width);
    bool       result   = true;

    if (is_there == false)
    {
        release();

        result = D3D9ReadableDepthBinder::create_readable_depth_buffer(in_device_ptr,
                                                                       in_width,
                                                                       in_height,
                                                                      &m_surface_ptr,
                                                                      &m_texture_ptr,
                                                                       out_error_ptr);

        if (result)
        {
            m_height = in_height;
            m_width  = in_width;
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9UnwrittenDepthBuffer::draw(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                  const uint32_t&                              in_width,
                                                  const uint32_t&                              in_height,
                                                  const DeviceState&                           in_device_state,
                                                  const CallFunction&                          in_call_func,
                                                  std::string*                                 out_error_ptr)
{
    const auto set_depth_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE>(in_device_ptr,
                                                                                                                                           Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE);
    const auto set_state_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETRENDERSTATE>        (in_device_ptr,
                                                                                                                                           Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETRENDERSTATE);

    const auto set_states_func = [&](const std::vector<DeviceState::RenderState>& in_state_vec)
    {
        for (const auto& render_state : in_state_vec)
        {
            set_state_func_ptr(in_device_ptr,
                               render_state.state,
                               render_state.value);
        }
    };

    bool result = create(in_device_ptr,
                         in_width,
                         in_height,
                         out_error_ptr);

    if (result)
    {
        const auto depth_only_state_vec = get_depth_only_states();
        HRESULT    hresult              = set_depth_func_ptr(in_device_ptr,
                                                             m_surface_ptr);

        if (hresult     >= 0     &&
            m_has_draws == false)
        {
            constexpr float FAR_DEPTH = 1.0f;

            const auto clear_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_CLEAR>(in_device_ptr,
                                                                                                                              Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CLEAR);

            hresult = clear_func_ptr(in_device_ptr,
                                     0,       /* Count  */
                                     nullptr, /* pRects */
                                     Interception::Hooks::D3D9::D3DCLEAR_ZBUFFER,
                                     0,       /* Color  */
                                     FAR_DEPTH,
                                     0);      /* Stencil */
        }

        if (hresult >= 0)
        {
            set_states_func(depth_only_state_vec);

            m_has_draws = true;
            result      = in_call_func();

            set_states_func(in_device_state.render_state_vec);
        }

        const HRESULT restore_hresult = set_depth_func_ptr(in_device_ptr,
                                                           in_device_state.depth_surface_ptr);

        if (hresult         < 0 ||
            restore_hresult < 0)
        {
            *out_error_ptr = "The device does not take the depth buffer that draws without a depth of their own are measured with.";
            result         = false;
        }
    }

    return result;
}

void Stereo::D3D9::D3D9UnwrittenDepthBuffer::end_pass()
{
    m_has_draws = false;
}

std::vector<Stereo::D3D9::D3D9UnwrittenDepthBuffer::DeviceState::RenderState> Stereo::D3D9::D3D9UnwrittenDepthBuffer::get_depth_only_states()
{
    constexpr DWORD DEPTH_FUNCTION_LESS_OR_EQUAL = 4; /* D3DCMP_LESSEQUAL */

    return {{Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE,  0},
            {Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE1, 0},
            {Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE2, 0},
            {Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE3, 0},
            {Interception::Hooks::D3D9::D3DRS_STENCILENABLE,     FALSE},
            {Interception::Hooks::D3D9::D3DRS_ZENABLE,           TRUE},
            {Interception::Hooks::D3D9::D3DRS_ZFUNC,             DEPTH_FUNCTION_LESS_OR_EQUAL},
            {Interception::Hooks::D3D9::D3DRS_ZWRITEENABLE,      TRUE}};
}

Interception::Hooks::D3D9::IDirect3DTexture9* Stereo::D3D9::D3D9UnwrittenDepthBuffer::get_texture_ptr(uint32_t* out_width_ptr,
                                                                                                      uint32_t* out_height_ptr) const
{
    *out_height_ptr = m_height;
    *out_width_ptr  = m_width;

    return (m_has_draws) ? m_texture_ptr
                         : nullptr;
}

void Stereo::D3D9::D3D9UnwrittenDepthBuffer::release()
{
    if (m_surface_ptr != nullptr)
    {
        APIInterceptor::release_object(m_surface_ptr);
    }

    if (m_texture_ptr != nullptr)
    {
        APIInterceptor::release_object(m_texture_ptr);
    }

    m_has_draws   = false;
    m_height      = 0;
    m_surface_ptr = nullptr;
    m_texture_ptr = nullptr;
    m_width       = 0;
}
