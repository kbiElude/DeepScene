/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "preview_window.h"
#include "common/macros.h"
#include "preview_view_names.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <string.h>

static constexpr std::chrono::milliseconds BLINK_EYE_DURATION         = std::chrono::milliseconds(250); /* the time that each eye is shown for, which is four changes a second */
static constexpr UINT                      BLINK_TIMER_ID             = 1;
static constexpr UINT                      BLINK_TIMER_N_MILLISECONDS = 25;                             /* how often the window looks if the eye is to change */
static constexpr UINT                      N_TRIANGLE_VERTICES        = 3;
static constexpr UINT                      QUIT_MESSAGE               = WM_APP + 1;
static constexpr UINT                      VIEW_MESSAGE               = WM_APP + 2;
static constexpr const wchar_t*            WINDOW_CLASS_NAME          = L"StereoReplayPlayerPreviewWindow";

/* A single triangle that covers the whole viewport. The viewport is the area where the image is drawn. The pixel shaders that take two eyes
 * mirror the Utils::Images::ImageComposer (its brightness weights and the gain of the difference), which a test checks on the CPU.
 */
static constexpr const char* SHADER_SOURCE =
        "struct VsOut\n"
        "{\n"
        "\n"
        "    float4 position : SV_POSITION;\n"
        "    float2 uv       : TEXCOORD0;\n"
        "};\n"
        "VsOut vs_main(uint id : SV_VertexID)\n"
        "{\n"
        "    VsOut result;\n"
        "\n"
        "    float2 uv       = float2((id << 1) & 2,\n"
        "                             id & 2);\n"
        "    result.position = float4(uv * float2(2, -2) + float2(-1, 1),\n"
        "                             0,\n"
        "                             1);\n"
        "    result.uv       = uv;\n"
        "\n"
        "    return result;\n"
        "}\n"
        "Texture2D    g_left_texture  : register(t0);\n"
        "Texture2D    g_right_texture : register(t1);\n"
        "SamplerState g_sampler       : register(s0);\n"
        "\n"
        "static const float  DIFFERENCE_GAIN    = 4.0;\n"
        "static const float3 BRIGHTNESS_WEIGHTS = float3(0.2126, 0.7152, 0.0722);\n"
        "\n"
        "float4 ps_anaglyph_color(VsOut in_vertex) : SV_TARGET\n"
        "{\n"
        "    const float3 left  = g_left_texture .Sample(g_sampler, in_vertex.uv).rgb;\n"
        "    const float3 right = g_right_texture.Sample(g_sampler, in_vertex.uv).rgb;\n"
        "\n"
        "    return float4(left.r, right.g, right.b, 1);\n"
        "}\n"
        "float4 ps_anaglyph_gray(VsOut in_vertex) : SV_TARGET\n"
        "{\n"
        "    const float left  = dot(g_left_texture .Sample(g_sampler, in_vertex.uv).rgb, BRIGHTNESS_WEIGHTS);\n"
        "    const float right = dot(g_right_texture.Sample(g_sampler, in_vertex.uv).rgb, BRIGHTNESS_WEIGHTS);\n"
        "\n"
        "    return float4(left, right, right, 1);\n"
        "}\n"
        "float4 ps_blend(VsOut in_vertex) : SV_TARGET\n"
        "{\n"
        "    const float3 left  = g_left_texture .Sample(g_sampler, in_vertex.uv).rgb;\n"
        "    const float3 right = g_right_texture.Sample(g_sampler, in_vertex.uv).rgb;\n"
        "\n"
        "    return float4((left + right) * 0.5, 1);\n"
        "}\n"
        "float4 ps_difference(VsOut in_vertex) : SV_TARGET\n"
        "{\n"
        "    const float3 left       = g_left_texture .Sample(g_sampler, in_vertex.uv).rgb;\n"
        "    const float3 right      = g_right_texture.Sample(g_sampler, in_vertex.uv).rgb;\n"
        "    const float3 difference = abs(left - right);\n"
        "    const float  gray       = saturate(DIFFERENCE_GAIN * max(difference.r, max(difference.g, difference.b) ));\n"
        "\n"
        "    return float4(gray, gray, gray, 1);\n"
        "}\n"
        "float4 ps_main(VsOut in_vertex) : SV_TARGET\n"
        "{\n"
        "    return g_left_texture.Sample(g_sampler, in_vertex.uv);\n"
        "}\n";

Stereo::Replay::Player::PreviewWindow::PreviewWindow(const EyeMode&     in_eye_mode,
                                                     const PreviewView& in_preview_view)
    :m_blink_begin_time      (),
     m_blink_shown_eye       (UINT32_MAX),
     m_close_func            (),
     m_device_context_ptr    (nullptr),
     m_device_ptr            (nullptr),
     m_eye_mode              (in_eye_mode),
     m_first_frame           (0),
     m_hwnd                  (nullptr),
     m_image_buffer          (in_eye_mode),
     m_image_rate            (),
     m_is_visible            (true),
     m_last_frame            (UINT32_MAX),
     m_pixel_shader_map      (),
     m_render_target_view_ptr(nullptr),
     m_sampler_ptr           (nullptr),
     m_swap_chain_ptr        (nullptr),
     m_vertex_shader_ptr     (nullptr),
     m_view                  (in_preview_view)
{
    /* Stub */
}

Stereo::Replay::Player::PreviewWindow::~PreviewWindow()
{
    if (m_thread.joinable() )
    {
        /* Ask the window thread to end its message loop. The thread destroys the window afterwards. */
        ::PostMessageW(m_hwnd,
                       QUIT_MESSAGE,
                       0,  /* wparam */
                       0); /* lparam */

        m_thread.join();
    }
}

void Stereo::Replay::Player::PreviewWindow::apply_view(const PreviewView& in_view)
{
    m_view = in_view;

    /* One eye needs no view: the window shows that eye alone, and keeps its title. */
    if (m_eye_mode == EyeMode::BOTH)
    {
        ::SetWindowTextW(m_hwnd,
                         PreviewViewNames::get_title_ptr(in_view) );
    }

    /* The blink changes the picture without a new frame, so it needs the timer; a paused replay would show one eye otherwise. */
    if (in_view == PreviewView::BLINK)
    {
        m_blink_begin_time = std::chrono::steady_clock::now();
        m_blink_shown_eye  = UINT32_MAX;

        ::SetTimer(m_hwnd,
                   BLINK_TIMER_ID,
                   BLINK_TIMER_N_MILLISECONDS,
                   nullptr);
    }
    else
    {
        ::KillTimer(m_hwnd,
                    BLINK_TIMER_ID);
    }

    render();
}

bool Stereo::Replay::Player::PreviewWindow::compile_shader(const char*  in_entry_ptr,
                                                           const char*  in_target_ptr,
                                                           const char*  in_name_ptr,
                                                           ID3DBlob**   out_blob_ptr_ptr,
                                                           std::string* out_error_ptr)
{
    ID3DBlob*    error_blob_ptr        = nullptr;
    bool         result                = false;
    const size_t shader_source_n_chars = ::strlen(SHADER_SOURCE);

    result = SUCCEEDED(::D3DCompile(SHADER_SOURCE,
                                    shader_source_n_chars,
                                    nullptr, /* source name */
                                    nullptr, /* defines     */
                                    nullptr, /* include     */
                                    in_entry_ptr,
                                    in_target_ptr,
                                    0,       /* flags 1     */
                                    0,       /* flags 2     */
                                    out_blob_ptr_ptr,
                                   &error_blob_ptr) );

    if (result == false)
    {
        *out_error_ptr = std::string("The ")                     +
                         in_name_ptr                             +
                         " of the preview cannot be compiled"    +
                         get_blob_text(error_blob_ptr);
    }

    release(&error_blob_ptr);

    return result;
}

bool Stereo::Replay::Player::PreviewWindow::create(std::string* out_error_ptr)
{
    const auto is_done_func = [this]
    {
        return m_startup.is_done;
    };
    bool       result       = false;

    m_thread = std::thread(&PreviewWindow::run_thread,
                           this);

    {
        std::unique_lock<std::mutex> lock(m_startup.mutex);

        m_startup.cv.wait(lock,
                          is_done_func);

        *out_error_ptr = m_startup.error;
        result         = m_startup.is_ok;
    }

    if (result == false)
    {
        m_thread.join();
    }

    return result;
}

bool Stereo::Replay::Player::PreviewWindow::create_device(std::string* out_error_ptr)
{
    bool      result          = false;
    ID3DBlob* vertex_blob_ptr = nullptr;

    {
        DXGI_SWAP_CHAIN_DESC swap_chain_desc = {};

        swap_chain_desc.BufferCount       = 1;
        swap_chain_desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swap_chain_desc.BufferUsage       = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swap_chain_desc.OutputWindow      = m_hwnd;
        swap_chain_desc.SampleDesc.Count  = 1;
        swap_chain_desc.SwapEffect        = DXGI_SWAP_EFFECT_DISCARD;
        swap_chain_desc.Windowed          = TRUE;

        if (FAILED(::D3D11CreateDeviceAndSwapChain(nullptr, /* adapter           */
                                                   D3D_DRIVER_TYPE_HARDWARE,
                                                   nullptr, /* software          */
                                                   0,       /* flags             */
                                                   nullptr, /* feature levels    */
                                                   0,       /* n feature levels  */
                                                   D3D11_SDK_VERSION,
                                                  &swap_chain_desc,
                                                  &m_swap_chain_ptr,
                                                  &m_device_ptr,
                                                   nullptr, /* feature level     */
                                                  &m_device_context_ptr) ) )
        {
            *out_error_ptr = "The Direct3D 11 device of the preview cannot be created.";

            goto end;
        }
    }

    if (compile_shader("vs_main",
                       "vs_4_0",
                       "vertex shader",
                      &vertex_blob_ptr,
                       out_error_ptr) == false)
    {
        goto end;
    }

    if (FAILED(m_device_ptr->CreateVertexShader(vertex_blob_ptr->GetBufferPointer(),
                                                vertex_blob_ptr->GetBufferSize   (),
                                                nullptr,
                                               &m_vertex_shader_ptr) ) )
    {
        *out_error_ptr = "The vertex shader of the preview cannot be created.";

        goto end;
    }

    /* A pixel shader for each view. Views that draw the same way (side by side and blink) each get their own shader object. */
    {
        const auto view_vec = PreviewViewNames::get_view_vec();

        for (const auto& view : view_vec)
        {
            const char*        entry_ptr        = get_pixel_shader_entry_ptr(view);
            bool               is_created       = false;
            ID3DBlob*          pixel_blob_ptr   = nullptr;
            ID3D11PixelShader* pixel_shader_ptr = nullptr;

            if (compile_shader(entry_ptr,
                               "ps_4_0",
                               "pixel shader",
                              &pixel_blob_ptr,
                               out_error_ptr) )
            {
                is_created = SUCCEEDED(m_device_ptr->CreatePixelShader(pixel_blob_ptr->GetBufferPointer(),
                                                                       pixel_blob_ptr->GetBufferSize   (),
                                                                       nullptr,
                                                                      &pixel_shader_ptr) );

                if (is_created == false)
                {
                    *out_error_ptr = "The pixel shader of the preview cannot be created.";
                }
            }

            release(&pixel_blob_ptr);

            if (is_created == false)
            {
                goto end;
            }

            m_pixel_shader_map[view] = pixel_shader_ptr;
        }
    }

    {
        D3D11_SAMPLER_DESC   sampler_desc    = {};

        sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler_desc.Filter   = D3D11_FILTER_MIN_MAG_MIP_LINEAR;

        if (FAILED(m_device_ptr->CreateSamplerState(&sampler_desc,
                                                    &m_sampler_ptr) ) )
        {
            *out_error_ptr = "The sampler of the preview cannot be created.";

            goto end;
        }
    }

    create_render_target();

    result = true;

end:
    release(&vertex_blob_ptr);

    return result;
}

void Stereo::Replay::Player::PreviewWindow::create_render_target()
{
    ID3D11Texture2D* back_buffer_ptr = nullptr;

    if (SUCCEEDED(m_swap_chain_ptr->GetBuffer(0, /* buffer */
                                              __uuidof(ID3D11Texture2D),
                                              reinterpret_cast<void**>(&back_buffer_ptr) ) ) )
    {
        m_device_ptr->CreateRenderTargetView(back_buffer_ptr,
                                             nullptr,
                                            &m_render_target_view_ptr);

        back_buffer_ptr->Release();
    }
}

bool Stereo::Replay::Player::PreviewWindow::create_window(std::string* out_error_ptr)
{
    constexpr int HEIGHT = 540;
    constexpr int WIDTH  = 1280;

    ATOM           class_atom   = 0;
    RECT           client_rect  = {0, 0, WIDTH, HEIGHT};
    DWORD          last_error   = 0;
    bool           result       = false;
    const wchar_t* title_ptr    = nullptr;
    WNDCLASSEXW    window_class = {};
    const DWORD    window_style = WS_OVERLAPPEDWINDOW;

    window_class.cbSize        = sizeof            (window_class);
    window_class.hCursor       = ::LoadCursorA     (nullptr,
                                                    IDC_ARROW);
    window_class.hInstance     = ::GetModuleHandleW(nullptr);
    window_class.lpfnWndProc   = window_proc;
    window_class.lpszClassName = WINDOW_CLASS_NAME;

    class_atom = ::RegisterClassExW(&window_class);

    if (class_atom == 0)
    {
        last_error = ::GetLastError();

        if (last_error != ERROR_CLASS_ALREADY_EXISTS)
        {
            *out_error_ptr = "The class of the preview window cannot be registered.";

            goto end;
        }
    }

    ::AdjustWindowRect(&client_rect,
                        window_style,
                        FALSE /* bMenu */);

    title_ptr = (m_eye_mode == EyeMode::BOTH) ? PreviewViewNames::get_title_ptr(m_view)
              : (m_eye_mode == EyeMode::LEFT) ? L"Preview: left"
                                              : L"Preview: right";

    m_hwnd = ::CreateWindowExW(0, /* extended style */
                               WINDOW_CLASS_NAME,
                               title_ptr,
                               window_style,
                               CW_USEDEFAULT,
                               CW_USEDEFAULT,
                               client_rect.right  - client_rect.left,
                               client_rect.bottom - client_rect.top,
                               nullptr, /* parent */
                               nullptr, /* menu   */
                               window_class.hInstance,
                               this);

    if (m_hwnd == nullptr)
    {
        *out_error_ptr = "The preview window cannot be created.";

        goto end;
    }

    if (create_device(out_error_ptr) == false)
    {
        goto end;
    }

    ::ShowWindow(m_hwnd,
                 SW_SHOWNOACTIVATE);

    /* The view that the window starts with gets the same set-up as one that is chosen later: the blink needs its timer. */
    ::PostMessageW(m_hwnd,
                   VIEW_MESSAGE,
                   static_cast<WPARAM>(m_view),
                   0 /* lParam */);

    result = true;

end:
    return result;
}

void Stereo::Replay::Player::PreviewWindow::destroy_render_target()
{
    release(&m_render_target_view_ptr);
}

void Stereo::Replay::Player::PreviewWindow::destroy_resources()
{
    for (auto& texture : m_eye_texture)
    {
        release(&texture.view_ptr);
        release(&texture.tex_ptr);
    }

    destroy_render_target();

    release(&m_sampler_ptr);

    for (auto& pixel_shader : m_pixel_shader_map)
    {
        release(&pixel_shader.second);
    }

    m_pixel_shader_map.clear();

    release(&m_vertex_shader_ptr);
    release(&m_swap_chain_ptr);
    release(&m_device_context_ptr);
    release(&m_device_ptr);

    if (m_hwnd != nullptr)
    {
        ::DestroyWindow(m_hwnd);
    }
}

void Stereo::Replay::Player::PreviewWindow::draw_eye(const EyeTexture& in_texture,
                                                     const RECT&       in_cell)
{
    if (in_texture.view_ptr != nullptr)
    {
        const D3D11_VIEWPORT viewport = get_fitted_viewport(in_texture.height,
                                                            in_texture.width,
                                                            in_cell);

        m_device_context_ptr->RSSetViewports      (1, /* n viewports */
                                                  &viewport);
        m_device_context_ptr->PSSetShaderResources(0, /* start slot */
                                                   1, /* n views    */
                                                  &in_texture.view_ptr);
        m_device_context_ptr->Draw                (N_TRIANGLE_VERTICES, /* n vertices    */
                                                   0);                  /* start vertex  */
    }
}

void Stereo::Replay::Player::PreviewWindow::draw_eye_pair(const EyeTexture& in_left_texture,
                                                          const EyeTexture& in_right_texture,
                                                          const RECT&       in_cell)
{
    if (in_left_texture .view_ptr != nullptr &&
        in_right_texture.view_ptr != nullptr)
    {
        /* The eyes have one size. The left one sets the viewport, and the shader reads both at the same place. */
        const D3D11_VIEWPORT            viewport         = get_fitted_viewport(in_left_texture.height,
                                                                               in_left_texture.width,
                                                                               in_cell);
        ID3D11ShaderResourceView* const view_ptr_array[] = {in_left_texture .view_ptr,
                                                            in_right_texture.view_ptr};

        m_device_context_ptr->RSSetViewports      (1, /* n viewports */
                                                  &viewport);
        m_device_context_ptr->PSSetShaderResources(0, /* start slot */
                                                   2, /* n views    */
                                                   view_ptr_array);
        m_device_context_ptr->Draw                (N_TRIANGLE_VERTICES, /* n vertices    */
                                                   0);                  /* start vertex  */
    }
}

uint32_t Stereo::Replay::Player::PreviewWindow::get_blink_eye() const
{
    const auto n_eye_durations = (std::chrono::steady_clock::now() - m_blink_begin_time) / BLINK_EYE_DURATION;

    return (n_eye_durations % 2 == 0) ? EyeImageBuffer::EYE_LEFT
                                      : EyeImageBuffer::EYE_RIGHT;
}

std::string Stereo::Replay::Player::PreviewWindow::get_blob_text(ID3DBlob* in_blob_ptr)
{
    return (in_blob_ptr != nullptr) ? ": " + std::string(static_cast<const char*>  (in_blob_ptr->GetBufferPointer() ),
                                                         in_blob_ptr->GetBufferSize() )
                                    : ".";
}

D3D11_VIEWPORT Stereo::Replay::Player::PreviewWindow::get_fitted_viewport(const uint32_t& in_image_height,
                                                                          const uint32_t& in_image_width,
                                                                          const RECT&     in_cell)
{
    const float    cell_height = static_cast<float>(in_cell.bottom - in_cell.top);
    const float    cell_width  = static_cast<float>(in_cell.right  - in_cell.left);
    const float    scale_x     = cell_width  / static_cast<float>(in_image_width);
    const float    scale_y     = cell_height / static_cast<float>(in_image_height);
    const float    scale       = (scale_x < scale_y) ? scale_x
                                                     : scale_y;
    D3D11_VIEWPORT result      = {};

    /* Scale the image to fit the cell without changing its aspect ratio, and center it. */
    result.Height   = static_cast<float>(in_image_height) * scale;
    result.MaxDepth = 1.0f;
    result.Width    = static_cast<float>(in_image_width)  * scale;
    result.TopLeftX = static_cast<float>(in_cell.left) + (cell_width  - result.Width)  * 0.5f;
    result.TopLeftY = static_cast<float>(in_cell.top)  + (cell_height - result.Height) * 0.5f;

    return result;
}

const char* Stereo::Replay::Player::PreviewWindow::get_pixel_shader_entry_ptr(const PreviewView& in_view)
{
    const char* result_ptr = nullptr;

    switch (in_view)
    {
        case PreviewView::ANAGLYPH_COLOR:
        {
            result_ptr = "ps_anaglyph_color";

            break;
        }

        case PreviewView::ANAGLYPH_GRAY:
        {
            result_ptr = "ps_anaglyph_gray";

            break;
        }

        case PreviewView::BLEND:
        {
            result_ptr = "ps_blend";

            break;
        }

        /* One eye at a time, drawn like a single eye. */
        case PreviewView::BLINK:
        case PreviewView::SIDE_BY_SIDE:
        {
            result_ptr = "ps_main";

            break;
        }

        case PreviewView::ABSOLUTE_DIFFERENCE:
        {
            result_ptr = "ps_difference";

            break;
        }

        default:
        {
            AI_FAIL_UNSUPPORTED(in_view);
        }
    }

    return result_ptr;
}

LRESULT Stereo::Replay::Player::PreviewWindow::handle_message(const HWND&   in_window,
                                                              const UINT&   in_message,
                                                              const WPARAM& in_wparam,
                                                              const LPARAM& in_lparam)
{
    LRESULT result = 0;

    switch (in_message)
    {
        case WM_APP:
        {
            render();

            break;
        }

        /* Hide the preview and tell the player to end. */
        case WM_CLOSE:
        {
            m_is_visible = false;

            ::ShowWindow(in_window,
                         SW_HIDE);

            if (m_close_func != nullptr)
            {
                m_close_func();
            }

            break;
        }

        /* The window is destroyed, no matter by whom, so end the message loop of the thread. */
        case WM_DESTROY:
        {
            ::PostQuitMessage(0);

            break;
        }

        case QUIT_MESSAGE:
        {
            ::PostQuitMessage(0);

            break;
        }

        /* The view is set by the user through the control window, which runs on another thread. */
        case VIEW_MESSAGE:
        {
            apply_view(static_cast<PreviewView>(in_wparam) );

            break;
        }

        case WM_PAINT:
        {
            PAINTSTRUCT paint;

            ::BeginPaint(in_window,
                        &paint);
            ::EndPaint  (in_window,
                        &paint);

            render();

            break;
        }

        case WM_SIZE:
        {
            if (in_wparam != SIZE_MINIMIZED)
            {
                resize();
            }

            break;
        }

        /* The timer runs only while the view is the blink. Draw when the eye to show is not the one on the screen. */
        case WM_TIMER:
        {
            const uint32_t blink_eye = get_blink_eye();

            if (in_wparam == BLINK_TIMER_ID &&
                blink_eye != m_blink_shown_eye)
            {
                render();
            }

            break;
        }

        default:
        {
            result = ::DefWindowProcW(in_window,
                                      in_message,
                                      in_wparam,
                                      in_lparam);
        }
    }

    return result;
}

void Stereo::Replay::Player::PreviewWindow::on_frame_image(const uint32_t&                              in_n_frame,
                                                           const uint32_t&                              in_n_execution,
                                                           const Stereo::Replay::EngineDLL::FrameImage& in_image)
{
    (void) in_n_frame;

    if (m_image_buffer.submit(in_n_execution,
                              in_image) )
    {
        if (::PostMessageW(m_hwnd,
                           WM_APP,
                           0,  /* wparam */
                           0) == FALSE) /* lparam */
        {
            m_image_buffer.on_post_failed();
        }
    }
}

template<typename T>
void Stereo::Replay::Player::PreviewWindow::release(T** inout_ptr_ptr)
{
    if (*inout_ptr_ptr != nullptr)
    {
        (*inout_ptr_ptr)->Release();

        *inout_ptr_ptr = nullptr;
    }
}

void Stereo::Replay::Player::PreviewWindow::render()
{
    constexpr float CLEAR_COLOR[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    RECT                                     client_rect      = {};
    std::array<bool, EyeImageBuffer::N_EYES> is_new_array     = {};
    RECT                                     left_cell        = {};
    ID3D11PixelShader*                       pixel_shader_ptr = nullptr;
    RECT                                     right_cell       = {};
    PreviewView                              view             = PreviewView::SIDE_BY_SIDE;

    if (m_render_target_view_ptr != nullptr)
    {
        if (m_image_buffer.take(&m_ui_image_array,
                                &is_new_array) )
        {
            for (uint32_t n_eye = 0;
                          n_eye < EyeImageBuffer::N_EYES;
                        ++n_eye)
            {
                if (is_new_array.at(n_eye) )
                {
                    upload(m_ui_image_array.at(n_eye),
                          &m_eye_texture      [n_eye]);
                }
            }
        }

        ::GetClientRect(m_hwnd,
                       &client_rect);

        /* One eye has no view to choose: it is drawn alone, like the side by side view draws each eye. */
        view = (m_eye_mode == EyeMode::BOTH) ? m_view
                                             : PreviewView::SIDE_BY_SIDE;

        pixel_shader_ptr = m_pixel_shader_map.at(view);

        left_cell  = client_rect;
        right_cell = client_rect;

        if (m_eye_mode == EyeMode::BOTH &&
            view       == PreviewView::SIDE_BY_SIDE)
        {
            left_cell.right = (client_rect.left + client_rect.right) / 2;
            right_cell.left = left_cell.right;
        }

        m_device_context_ptr->OMSetRenderTargets   (1, /* n views */
                                                   &m_render_target_view_ptr,
                                                    nullptr);
        m_device_context_ptr->ClearRenderTargetView(m_render_target_view_ptr,
                                                    CLEAR_COLOR);
        m_device_context_ptr->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_device_context_ptr->VSSetShader          (m_vertex_shader_ptr,
                                                    nullptr,
                                                    0);
        m_device_context_ptr->PSSetShader          (pixel_shader_ptr,
                                                    nullptr,
                                                    0);
        m_device_context_ptr->PSSetSamplers        (0, /* start slot */
                                                    1, /* n samplers */
                                                   &m_sampler_ptr);

        if (m_eye_mode != EyeMode::BOTH)
        {
            draw_eye(m_eye_texture[(m_eye_mode == EyeMode::LEFT) ? EyeImageBuffer::EYE_LEFT
                                                                 : EyeImageBuffer::EYE_RIGHT],
                     left_cell);
        }
        else
        {
            switch (view)
            {
                case PreviewView::ANAGLYPH_COLOR:
                case PreviewView::ANAGLYPH_GRAY:
                case PreviewView::BLEND:
                case PreviewView::ABSOLUTE_DIFFERENCE:
                {
                    draw_eye_pair(m_eye_texture[EyeImageBuffer::EYE_LEFT],
                                  m_eye_texture[EyeImageBuffer::EYE_RIGHT],
                                  left_cell);

                    break;
                }

                case PreviewView::BLINK:
                {
                    const uint32_t blink_eye = get_blink_eye();

                    draw_eye(m_eye_texture[blink_eye],
                             left_cell);

                    m_blink_shown_eye = blink_eye;

                    break;
                }

                case PreviewView::SIDE_BY_SIDE:
                {
                    draw_eye(m_eye_texture[EyeImageBuffer::EYE_LEFT],
                             left_cell);
                    draw_eye(m_eye_texture[EyeImageBuffer::EYE_RIGHT],
                             right_cell);

                    break;
                }

                default:
                {
                    AI_FAIL_UNSUPPORTED(view);
                }
            }
        }

        m_swap_chain_ptr->Present(0, /* sync interval */
                                  0  /* flags         */);
    }
}

void Stereo::Replay::Player::PreviewWindow::resize()
{
    if (m_swap_chain_ptr != nullptr)
    {
        destroy_render_target();

        m_swap_chain_ptr->ResizeBuffers(0, /* buffer count: kept        */
                                        0, /* width: from the window    */
                                        0, /* height: from the window   */
                                        DXGI_FORMAT_UNKNOWN,
                                        0  /* flags                     */);

        create_render_target();
    }
}

void Stereo::Replay::Player::PreviewWindow::run_thread()
{
    std::string error;
    const bool  is_ok = create_window(&error);

    {
        std::lock_guard<std::mutex> lock(m_startup.mutex);

        m_startup.error   = error;
        m_startup.is_done = true;
        m_startup.is_ok   = is_ok;
    }

    m_startup.cv.notify_all();

    if (is_ok)
    {
        MSG message;

        while (::GetMessageW(&message,
                             nullptr,
                             0,
                             0) > 0)
        {
            ::TranslateMessage(&message);
            ::DispatchMessageW(&message);
        }
    }

    destroy_resources();
}

void Stereo::Replay::Player::PreviewWindow::set_close_func(const CloseFunc& in_close_func)
{
    m_close_func = in_close_func;
}

void Stereo::Replay::Player::PreviewWindow::set_frame_range(const uint32_t& in_first_frame,
                                                            const uint32_t& in_last_frame)
{
    m_first_frame = in_first_frame;
    m_last_frame  = in_last_frame;
}

void Stereo::Replay::Player::PreviewWindow::set_view(const PreviewView& in_view)
{
    /* The window thread applies it: the timer and the title belong to the thread of the window. */
    ::PostMessageW(m_hwnd,
                   VIEW_MESSAGE,
                   static_cast<WPARAM>(in_view),
                   0); /* lparam */
}

void Stereo::Replay::Player::PreviewWindow::upload(const EyeImageBuffer::Image& in_image,
                                                   EyeTexture*                  inout_texture_ptr)
{
    if (in_image.width  != 0 &&
        in_image.height != 0)
    {
        /* An image of another size gets a new texture. */
        if (inout_texture_ptr->tex_ptr != nullptr         &&
            (inout_texture_ptr->height != in_image.height ||
             inout_texture_ptr->width  != in_image.width) )
        {
            release(&inout_texture_ptr->view_ptr);
            release(&inout_texture_ptr->tex_ptr);
        }

        if (inout_texture_ptr->tex_ptr == nullptr)
        {
            D3D11_TEXTURE2D_DESC desc = {};

            desc.ArraySize        = 1;
            desc.BindFlags        = D3D11_BIND_SHADER_RESOURCE;
            desc.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.Height           = in_image.height;
            desc.MipLevels        = 1;
            desc.SampleDesc.Count = 1;
            desc.Usage            = D3D11_USAGE_DEFAULT;
            desc.Width            = in_image.width;

            if (SUCCEEDED(m_device_ptr->CreateTexture2D(&desc,
                                                         nullptr,
                                                        &inout_texture_ptr->tex_ptr) ) )
            {
                m_device_ptr->CreateShaderResourceView(inout_texture_ptr->tex_ptr,
                                                       nullptr,
                                                      &inout_texture_ptr->view_ptr);

                inout_texture_ptr->height = in_image.height;
                inout_texture_ptr->width  = in_image.width;
            }
        }

        if (inout_texture_ptr->tex_ptr != nullptr)
        {
            m_device_context_ptr->UpdateSubresource(inout_texture_ptr->tex_ptr,
                                                    0,       /* subresource */
                                                    nullptr, /* box         */
                                                    in_image.pixel_u8_vec.data(),
                                                    in_image.width * sizeof(uint32_t),
                                                    0);      /* depth pitch */
        }
    }
}

bool Stereo::Replay::Player::PreviewWindow::wants_frame_image(const uint32_t& in_n_frame,
                                                              const uint32_t& in_n_execution) const
{
    /* About one image per refresh of a 60 Hz display. Showing images more often would only produce frames that are never seen. */
    constexpr std::chrono::milliseconds MIN_INTERVAL(16);

    const auto now = std::chrono::steady_clock::now();

    if (m_image_rate.is_decided      == false      ||
        m_image_rate.n_decided_frame != in_n_frame)
    {
        m_image_rate.is_wanted = (m_is_visible                                          &&
                                  in_n_frame  >= m_first_frame                          &&
                                  (in_n_frame == m_first_frame                          ||
                                   in_n_frame == m_last_frame                           ||
                                   now - m_image_rate.last_wanted_time >= MIN_INTERVAL) );

        if (m_image_rate.is_wanted)
        {
            m_image_rate.last_wanted_time = now;
        }

        m_image_rate.is_decided      = true;
        m_image_rate.n_decided_frame = in_n_frame;
    }

    (void) in_n_execution;

    return m_image_rate.is_wanted;
}

LRESULT CALLBACK Stereo::Replay::Player::PreviewWindow::window_proc(HWND   in_window,
                                                                    UINT   in_message,
                                                                    WPARAM in_wparam,
                                                                    LPARAM in_lparam)
{
    PreviewWindow* window_ptr = nullptr;

    if (in_message == WM_NCCREATE)
    {
        ::SetWindowLongPtrW(in_window,
                            GWLP_USERDATA,
                            reinterpret_cast<LONG_PTR>(reinterpret_cast<const CREATESTRUCTW*>(in_lparam)->lpCreateParams) );
    }

    window_ptr = reinterpret_cast<PreviewWindow*>(::GetWindowLongPtrW(in_window,
                                                                      GWLP_USERDATA) );

    return (window_ptr != nullptr) ? window_ptr->handle_message(in_window,
                                                                in_message,
                                                                in_wparam,
                                                                in_lparam)
                                   : ::DefWindowProcW          (in_window,
                                                                in_message,
                                                                in_wparam,
                                                                in_lparam);
}
