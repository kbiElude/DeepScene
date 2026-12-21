/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_PLAYER_PREVIEW_WINDOW_H
#define STEREO_REPLAY_PLAYER_PREVIEW_WINDOW_H

#include "tools/stereo_replay/engine_dll/i_frame_image_sink.h"
#include "eye_image_buffer.h"
#include "types.h"
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <stdint.h>
#include <string>
#include <thread>
#include <vector>
#include <Windows.h>

struct D3D11_VIEWPORT;
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11PixelShader;
struct ID3D11RenderTargetView;
struct ID3D11SamplerState;
struct ID3D11ShaderResourceView;
struct ID3D11Texture2D;
struct ID3D11VertexShader;
struct ID3D10Blob;
typedef ID3D10Blob ID3DBlob;
struct IDXGISwapChain;

namespace Stereo
{
    namespace Replay
    {
        namespace Player
        {
            /* Shows the images of the eyes side by side, or in another view that shows the offset between them (or one image, for one eye). It has its own Direct3D 11 device, because the
             * images are read back from the device of the replay. The window runs on its own thread, so that it keeps answering the
             * messages the replay sends to the windows of the process, whatever the main thread is doing.
             */
            class PreviewWindow : public Stereo::Replay::EngineDLL::IFrameImageSink
            {
            public:
                /* Called from the thread of the window when the user closes it. It must be set (see set_close_func()) before create(). */
                typedef std::function<void()> CloseFunc;


                explicit PreviewWindow(const EyeMode&     in_eye_mode,
                                 const PreviewView& in_preview_view);

                ~PreviewWindow();

                /* Returns false, and sets the reason in out_error_ptr, if the window or the device cannot be created. */
                bool create(std::string* out_error_ptr);

                /* Any thread; the images are copied. */
                void on_frame_image(const uint32_t&                              in_n_frame,
                                    const uint32_t&                              in_n_execution,
                                    const Stereo::Replay::EngineDLL::FrameImage& in_image) override;

                void set_close_func(const CloseFunc& in_close_func);

                /* Frames before the first one are not shown, so they are not read back. This suits a replay that hurries up to a frame.
                 * The first and the last frame are always shown, because the replay may stop on them.
                 */
                void set_frame_range(const uint32_t& in_first_frame,
                                     const uint32_t& in_last_frame);

                /* Any thread, after create(). Shows the images of the two eyes in the view; with one eye, the view does not count. */
                void set_view(const PreviewView& in_view);

                /* Returns false while the window is hidden, before the first frame to show, and for frames that come sooner than the
                 * window can show them. Reading an image makes the replay wait for the device. The answer is the same for all executions
                 * of a frame. Replay thread only.
                 */
                bool wants_frame_image(const uint32_t& in_n_frame,
                                       const uint32_t& in_n_execution) const override;

            private:
                struct EyeTexture
                {
                    uint32_t                  height   = 0;
                    ID3D11Texture2D*          tex_ptr  = nullptr;
                    ID3D11ShaderResourceView* view_ptr = nullptr;
                    uint32_t                  width    = 0;
                };

                /* When an image was wanted last. Replay thread only, so it needs no lock. */
                struct ImageRate
                {
                    uint32_t                              n_decided_frame = 0;
                    bool                                  is_decided      = false;
                    bool                                  is_wanted       = false;
                    std::chrono::steady_clock::time_point last_wanted_time;
                };

                /* How the window thread reports that the window is up, or why it is not. Lock order: no other lock is taken while the
                 * mutex is held.
                 */
                struct Startup
                {
                    std::condition_variable cv;
                    std::string             error;
                    bool                    is_done = false;
                    bool                    is_ok   = false;
                    std::mutex              mutex;
                };


                void     apply_view            (const PreviewView&            in_view);
                bool     compile_shader        (const char*                   in_entry_ptr,
                                                const char*                   in_target_ptr,
                                                const char*                   in_name_ptr,
                                                ID3DBlob**                    out_blob_ptr_ptr,
                                                std::string*                  out_error_ptr);
                bool     create_device         (std::string*                  out_error_ptr);
                void     create_render_target  ();
                bool     create_window         (std::string*                  out_error_ptr);
                void     destroy_render_target ();
                void     destroy_resources     ();
                void     draw_eye              (const EyeTexture&             in_texture,
                                                const RECT&                   in_cell);
                void     draw_eye_pair         (const EyeTexture&             in_left_texture,
                                                const EyeTexture&             in_right_texture,
                                                const RECT&                   in_cell);
                uint32_t get_blink_eye         () const;
                LRESULT  handle_message        (const HWND&                   in_window,
                                                const UINT&                   in_message,
                                                const WPARAM&                 in_wparam,
                                                const LPARAM&                 in_lparam);
                void     render                ();
                void     resize                ();
                void     run_thread            ();
                void     upload                (const EyeImageBuffer::Image&  in_image,
                                                EyeTexture*                   inout_texture_ptr);

                static std::string      get_blob_text             (ID3DBlob*          in_blob_ptr);
                static D3D11_VIEWPORT   get_fitted_viewport       (const uint32_t&    in_image_height,
                                                                   const uint32_t&    in_image_width,
                                                                   const RECT&        in_cell);
                static const char*      get_pixel_shader_entry_ptr(const PreviewView& in_view);
                static LRESULT CALLBACK window_proc               (HWND               in_window,
                                                                   UINT               in_message,
                                                                   WPARAM             in_wparam,
                                                                   LPARAM             in_lparam);

                template<typename T>
                static void release(T** inout_ptr_ptr);


                std::chrono::steady_clock::time_point                     m_blink_begin_time;      /* window thread only */
                uint32_t                                                  m_blink_shown_eye;       /* the eye on the screen, if the view is the blink; window thread only */
                CloseFunc                                                 m_close_func;
                ID3D11DeviceContext*                                      m_device_context_ptr;
                ID3D11Device*                                             m_device_ptr;
                std::atomic<uint32_t>                                     m_first_frame;
                EyeMode                                                   m_eye_mode;
                EyeTexture                                                m_eye_texture[EyeImageBuffer::N_EYES];
                HWND                                                      m_hwnd;
                EyeImageBuffer                                            m_image_buffer;
                mutable ImageRate                                         m_image_rate;
                std::atomic<bool>                                         m_is_visible;
                std::atomic<uint32_t>                                     m_last_frame;
                std::map<PreviewView, ID3D11PixelShader*>                 m_pixel_shader_map;
                ID3D11RenderTargetView*                                   m_render_target_view_ptr;
                ID3D11SamplerState*                                       m_sampler_ptr;
                Startup                                                   m_startup;
                IDXGISwapChain*                                           m_swap_chain_ptr;
                std::thread                                               m_thread;
                std::array<EyeImageBuffer::Image, EyeImageBuffer::N_EYES> m_ui_image_array;
                ID3D11VertexShader*                                       m_vertex_shader_ptr;
                PreviewView                                               m_view;                  /* window thread only */
            };
        }
    }
}

#endif /* STEREO_REPLAY_PLAYER_PREVIEW_WINDOW_H */
