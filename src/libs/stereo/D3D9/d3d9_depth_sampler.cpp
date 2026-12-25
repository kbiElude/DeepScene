/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_depth_sampler.h"

#include "common/vtable.h"
#include "stereo/core/depth_range_measurer.h"
#include <algorithm>
#include <cstring>

/* The method METHOD of the interface INTERFACE of the object. */
#define D3D9_FUNCTION(INTERFACE, METHOD, object_ptr) \
    APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_##INTERFACE##_##METHOD>(object_ptr, \
                                                                                          Interception::Hooks::D3D9::VTABLE_INDEX_##INTERFACE##_##METHOD)

Stereo::D3D9::D3D9DepthSampler::D3D9DepthSampler()
    :m_image_ptr       (nullptr),
     m_pixel_shader_ptr(nullptr),
     m_state_block_ptr (nullptr),
     m_target_ptr      (nullptr)
{
    /* Stub */
}

Stereo::D3D9::D3D9DepthSampler::~D3D9DepthSampler()
{
    release();
}

bool Stereo::D3D9::D3D9DepthSampler::draw(Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                                          Interception::Hooks::D3D9::IDirect3DTexture9* in_depth_texture_ptr,
                                          const uint32_t&                               in_texture_width,
                                          const uint32_t&                               in_texture_height,
                                          const Core::PixelRect&                        in_picture) const
{
    /* The state that a plain copy needs, whatever the application has set. */
    struct RenderState
    {
        Interception::Hooks::D3D9::D3DRENDERSTATETYPE type;
        DWORD                                         value;
    };

    struct SamplerState
    {
        Interception::Hooks::D3D9::D3DSAMPLERSTATETYPE type;
        DWORD                                          value;
    };

    constexpr DWORD CLAMP           = 3;    /* D3DTADDRESS_CLAMP */
    constexpr DWORD COLOR_WRITE_ALL = 0xF;
    constexpr DWORD CULL_NONE       = 1;    /* D3DCULL_NONE */
    constexpr DWORD FILL_SOLID      = 3;    /* D3DFILL_SOLID */
    constexpr UINT  FREQUENCY_ONE   = 1;
    constexpr float HALF_PIXEL      = 0.5f; /* the center of a pixel of Direct3D 9 is at a whole number */
    constexpr UINT  N_TRIANGLES     = 2;

    static const RenderState RENDER_STATES[] =
    {
        {Interception::Hooks::D3D9::D3DRS_ALPHABLENDENABLE,  FALSE},
        {Interception::Hooks::D3D9::D3DRS_ALPHATESTENABLE,   FALSE},
        {Interception::Hooks::D3D9::D3DRS_CLIPPLANEENABLE,   0},
        {Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE,  COLOR_WRITE_ALL},
        {Interception::Hooks::D3D9::D3DRS_CULLMODE,          CULL_NONE},
        {Interception::Hooks::D3D9::D3DRS_FILLMODE,          FILL_SOLID},
        {Interception::Hooks::D3D9::D3DRS_FOGENABLE,         FALSE},
        {Interception::Hooks::D3D9::D3DRS_SCISSORTESTENABLE, FALSE},
        {Interception::Hooks::D3D9::D3DRS_SRGBWRITEENABLE,   FALSE},
        {Interception::Hooks::D3D9::D3DRS_STENCILENABLE,     FALSE},
        {Interception::Hooks::D3D9::D3DRS_WRAP0,             0},
        {Interception::Hooks::D3D9::D3DRS_ZENABLE,           FALSE},
    };
    static const SamplerState SAMPLER_STATES[] =
    {
        {Interception::Hooks::D3D9::D3DSAMP_ADDRESSU,    CLAMP},
        {Interception::Hooks::D3D9::D3DSAMP_ADDRESSV,    CLAMP},
        {Interception::Hooks::D3D9::D3DSAMP_MAGFILTER,   Interception::Hooks::D3D9::D3DTEXF_POINT},
        {Interception::Hooks::D3D9::D3DSAMP_MINFILTER,   Interception::Hooks::D3D9::D3DTEXF_POINT},
        {Interception::Hooks::D3D9::D3DSAMP_MIPFILTER,   Interception::Hooks::D3D9::D3DTEXF_NONE},
        {Interception::Hooks::D3D9::D3DSAMP_SRGBTEXTURE, FALSE},
    };

    const auto set_render_state_func_ptr  = D3D9_FUNCTION(IDIRECT3DDEVICE9, SETRENDERSTATE,  in_device_ptr);
    const auto set_sampler_state_func_ptr = D3D9_FUNCTION(IDIRECT3DDEVICE9, SETSAMPLERSTATE, in_device_ptr);

    for (const auto& state : RENDER_STATES)
    {
        set_render_state_func_ptr(in_device_ptr,
                                  state.type,
                                  state.value);
    }

    for (const auto& state : SAMPLER_STATES)
    {
        set_sampler_state_func_ptr(in_device_ptr,
                                   0, /* Sampler */
                                   state.type,
                                   state.value);
    }

    D3D9_FUNCTION(IDIRECT3DDEVICE9, SETVERTEXSHADER,     in_device_ptr)(in_device_ptr,
                                                                        nullptr);
    D3D9_FUNCTION(IDIRECT3DDEVICE9, SETFVF,              in_device_ptr)(in_device_ptr,
                                                                        Interception::Hooks::D3D9::D3DFVF_XYZRHW | Interception::Hooks::D3D9::D3DFVF_TEX1);
    D3D9_FUNCTION(IDIRECT3DDEVICE9, SETPIXELSHADER,      in_device_ptr)(in_device_ptr,
                                                                        m_pixel_shader_ptr);
    D3D9_FUNCTION(IDIRECT3DDEVICE9, SETSTREAMSOURCEFREQ, in_device_ptr)(in_device_ptr,
                                                                        0, /* StreamNumber */
                                                                        FREQUENCY_ONE);
    D3D9_FUNCTION(IDIRECT3DDEVICE9, SETTEXTURE,          in_device_ptr)(in_device_ptr,
                                                                        0, /* Stage */
                                                                        reinterpret_cast<Interception::Hooks::D3D9::IDirect3DBaseTexture9*>(in_depth_texture_ptr) );

    const float bottom = static_cast<float>(m_sample_rect.height) - HALF_PIXEL;
    const float right  = static_cast<float>(m_sample_rect.width)  - HALF_PIXEL;
    const float u_max  = static_cast<float>(in_picture.x + in_picture.width)  / static_cast<float>(in_texture_width);
    const float u_min  = static_cast<float>(in_picture.x)                     / static_cast<float>(in_texture_width);
    const float v_max  = static_cast<float>(in_picture.y + in_picture.height) / static_cast<float>(in_texture_height);
    const float v_min  = static_cast<float>(in_picture.y)                     / static_cast<float>(in_texture_height);

    const Vertex vertex_vec4[] =
    {
        {-HALF_PIXEL, -HALF_PIXEL, 0.0f, 1.0f, u_min, v_min},
        {right,       -HALF_PIXEL, 0.0f, 1.0f, u_max, v_min},
        {-HALF_PIXEL, bottom,      0.0f, 1.0f, u_min, v_max},
        {right,       bottom,      0.0f, 1.0f, u_max, v_max},
    };

    /* Fails if the application is between its own BeginScene() and EndScene(), which is just as good. */
    const HRESULT begin_hresult = D3D9_FUNCTION(IDIRECT3DDEVICE9, BEGINSCENE,      in_device_ptr)(in_device_ptr);
    const HRESULT draw_hresult  = D3D9_FUNCTION(IDIRECT3DDEVICE9, DRAWPRIMITIVEUP, in_device_ptr)(in_device_ptr,
                                                                                                  Interception::Hooks::D3D9::D3DPT_TRIANGLESTRIP,
                                                                                                  N_TRIANGLES,
                                                                                                  vertex_vec4,
                                                                                                  sizeof(Vertex) );

    if (begin_hresult >= 0)
    {
        D3D9_FUNCTION(IDIRECT3DDEVICE9, ENDSCENE, in_device_ptr)(in_device_ptr);
    }

    return (draw_hresult >= 0);
}

bool Stereo::D3D9::D3D9DepthSampler::ensure(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                            const Core::PixelRect&                       in_sample_rect)
{
    /* ps_2_0; dcl t0.xy; dcl_2d s0; texld r0, t0, s0; mov oC0, r0 */
    static const DWORD CODE_WORDS[] =
    {
        0xFFFF0200,
        0x0200001F, 0x80000000, 0xB0030000,
        0x0200001F, 0x90000000, 0xA00F0800,
        0x03000042, 0x800F0000, 0xB0E40000, 0xA0E40800,
        0x02000001, 0x800F0800, 0x80E40000,
        0x0000FFFF
    };

    bool result = (m_target_ptr         != nullptr              &&
                   m_sample_rect.height == in_sample_rect.height &&
                   m_sample_rect.width  == in_sample_rect.width);

    if (result == false)
    {
        release();

        const HRESULT target_hresult = D3D9_FUNCTION(IDIRECT3DDEVICE9, CREATERENDERTARGET,          in_device_ptr)(in_device_ptr,
                                                                                                                   in_sample_rect.width,
                                                                                                                   in_sample_rect.height,
                                                                                                                   Interception::Hooks::D3D9::D3DFMT_R32F,
                                                                                                                   Interception::Hooks::D3D9::D3DMULTISAMPLE_NONE,
                                                                                                                   0,     /* MultisampleQuality */
                                                                                                                   FALSE, /* Lockable           */
                                                                                                                  &m_target_ptr,
                                                                                                                   nullptr); /* pSharedHandle */
        const HRESULT image_hresult  = D3D9_FUNCTION(IDIRECT3DDEVICE9, CREATEOFFSCREENPLAINSURFACE, in_device_ptr)(in_device_ptr,
                                                                                                                   in_sample_rect.width,
                                                                                                                   in_sample_rect.height,
                                                                                                                   Interception::Hooks::D3D9::D3DFMT_R32F,
                                                                                                                   Interception::Hooks::D3D9::D3DPOOL_SYSTEMMEM,
                                                                                                                  &m_image_ptr,
                                                                                                                   nullptr); /* pSharedHandle */
        const HRESULT shader_hresult = D3D9_FUNCTION(IDIRECT3DDEVICE9, CREATEPIXELSHADER,           in_device_ptr)(in_device_ptr,
                                                                                                                   CODE_WORDS,
                                                                                                                  &m_pixel_shader_ptr);
        const HRESULT state_hresult  = D3D9_FUNCTION(IDIRECT3DDEVICE9, CREATESTATEBLOCK,            in_device_ptr)(in_device_ptr,
                                                                                                                   Interception::Hooks::D3D9::D3DSBT_ALL,
                                                                                                                  &m_state_block_ptr);

        result = (image_hresult  >= 0 &&
                  shader_hresult >= 0 &&
                  state_hresult  >= 0 &&
                  target_hresult >= 0);

        if (result)
        {
            m_sample_rect = in_sample_rect;
        }
        else
        {
            release();
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9DepthSampler::read(std::vector<float>* out_depth_f32_vec_ptr,
                                          std::string*        out_error_ptr)
{
    Interception::Hooks::D3D9::D3DLOCKED_RECT locked_rect = {};
    bool                                      result      = false;

    if (m_image_ptr != nullptr)
    {
        const HRESULT lock_hresult = D3D9_FUNCTION(IDIRECT3DSURFACE9, LOCKRECT, m_image_ptr)(m_image_ptr,
                                                                                            &locked_rect,
                                                                                             nullptr, /* pRect */
                                                                                             Interception::Hooks::D3D9::D3DLOCK_READONLY);

        result = (lock_hresult >= 0);
    }

    if (result)
    {
        const size_t row_n_bytes = m_sample_rect.width * sizeof(float);

        out_depth_f32_vec_ptr->resize(static_cast<size_t>(m_sample_rect.width) * m_sample_rect.height);

        for (uint32_t n_row = 0;
                      n_row < m_sample_rect.height;
                    ++n_row)
        {
            const uint8_t* const row_ptr = static_cast<const uint8_t*>(locked_rect.pBits) + static_cast<size_t>(n_row) * locked_rect.Pitch;

            std::memcpy(out_depth_f32_vec_ptr->data() + static_cast<size_t>(n_row) * m_sample_rect.width,
                        row_ptr,
                        row_n_bytes);
        }

        D3D9_FUNCTION(IDIRECT3DSURFACE9, UNLOCKRECT, m_image_ptr)(m_image_ptr);
    }
    else
    {
        *out_error_ptr = "The small copy of the depth buffer cannot be read.";
    }

    return result;
}

void Stereo::D3D9::D3D9DepthSampler::release()
{
    void* const object_ptrs[] = {m_image_ptr,
                                 m_pixel_shader_ptr,
                                 m_state_block_ptr,
                                 m_target_ptr};

    for (void* const object_ptr : object_ptrs)
    {
        if (object_ptr != nullptr)
        {
            APIInterceptor::release_object(object_ptr);
        }
    }

    m_image_ptr        = nullptr;
    m_pixel_shader_ptr = nullptr;
    m_sample_rect      = Core::PixelRect();
    m_state_block_ptr  = nullptr;
    m_target_ptr       = nullptr;
}

bool Stereo::D3D9::D3D9DepthSampler::sample(Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                                            Interception::Hooks::D3D9::IDirect3DTexture9* in_depth_texture_ptr,
                                            const uint32_t&                               in_texture_width,
                                            const uint32_t&                               in_texture_height,
                                            const Core::PixelRect&                        in_picture,
                                            std::string*                                  out_error_ptr)
{
    Interception::Hooks::D3D9::IDirect3DSurface9* depth_surface_ptr = nullptr;
    Core::PixelRect                               picture           = in_picture;
    RenderTargetArray                             target_ptr_array  = {};

    /* The viewport of the application can reach past the depth buffer. */
    picture.x      = (std::min)(picture.x,
                                in_texture_width);
    picture.y      = (std::min)(picture.y,
                                in_texture_height);
    picture.height = (std::min)(picture.height,
                                in_texture_height - picture.y);
    picture.width  = (std::min)(picture.width,
                                in_texture_width - picture.x);

    const Core::PixelRect sample_rect = Core::DepthRangeMeasurer::get_sample_rect(picture);

    bool result = (sample_rect.width > 0);

    if (result)
    {
        result = ensure(in_device_ptr,
                        sample_rect);
    }

    if (result)
    {
        const auto get_target_func_ptr        = D3D9_FUNCTION(IDIRECT3DDEVICE9, GETRENDERTARGET,        in_device_ptr);
        const auto set_depth_surface_func_ptr = D3D9_FUNCTION(IDIRECT3DDEVICE9, SETDEPTHSTENCILSURFACE, in_device_ptr);
        const auto set_target_func_ptr        = D3D9_FUNCTION(IDIRECT3DDEVICE9, SETRENDERTARGET,        in_device_ptr);

        D3D9_FUNCTION(IDIRECT3DSTATEBLOCK9, CAPTURE,                m_state_block_ptr)(m_state_block_ptr);
        D3D9_FUNCTION(IDIRECT3DDEVICE9,     GETDEPTHSTENCILSURFACE, in_device_ptr)    (in_device_ptr,
                                                                                      &depth_surface_ptr);

        for (uint32_t n_target = 0;
                      n_target < N_RENDER_TARGETS;
                    ++n_target)
        {
            get_target_func_ptr(in_device_ptr,
                                n_target,
                               &target_ptr_array.at(n_target) );
        }

        /* A texture must not be the depth buffer while it is read. */
        set_depth_surface_func_ptr(in_device_ptr,
                                   nullptr);

        for (uint32_t n_target = 0;
                      n_target < N_RENDER_TARGETS;
                    ++n_target)
        {
            set_target_func_ptr(in_device_ptr,
                                n_target,
                                (n_target == 0) ? m_target_ptr
                                                : nullptr);
        }

        result = draw(in_device_ptr,
                      in_depth_texture_ptr,
                      in_texture_width,
                      in_texture_height,
                      picture);

        /* The state comes last: binding a render target changes the viewport. */
        for (uint32_t n_target = 0;
                      n_target < N_RENDER_TARGETS;
                    ++n_target)
        {
            if (n_target                      == 0       ||
                target_ptr_array.at(n_target) != nullptr)
            {
                set_target_func_ptr(in_device_ptr,
                                    n_target,
                                    target_ptr_array.at(n_target) );
            }

            if (target_ptr_array.at(n_target) != nullptr)
            {
                APIInterceptor::release_object(target_ptr_array.at(n_target) );
            }
        }

        D3D9_FUNCTION(IDIRECT3DSTATEBLOCK9, APPLY, m_state_block_ptr)(m_state_block_ptr);

        set_depth_surface_func_ptr(in_device_ptr,
                                   depth_surface_ptr);

        if (depth_surface_ptr != nullptr)
        {
            APIInterceptor::release_object(depth_surface_ptr);
        }
    }

    if (result)
    {
        /* The graphics card does this when it gets to it. Only the lock in read() waits. */
        const HRESULT copy_hresult = D3D9_FUNCTION(IDIRECT3DDEVICE9, GETRENDERTARGETDATA, in_device_ptr)(in_device_ptr,
                                                                                                         m_target_ptr,
                                                                                                         m_image_ptr);

        result = (copy_hresult >= 0);
    }

    if (result == false)
    {
        *out_error_ptr = "The device cannot make a small copy of the depth buffer.";
    }

    return result;
}
