/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_PRESENTER_PREVIEW_SINK_H
#define STEREO_PRESENTER_PREVIEW_SINK_H

#include "i_eye_sink.h"
#include "shared_preview_images.h"
#include <functional>
#include <stdint.h>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;
struct ID3D11Texture2D;

namespace Stereo
{
    namespace Presenter
    {
        /* Keeps the newest frame in a Direct3D 11 texture for a window to draw. A frame in host memory is uploaded into it, and a frame of
         * the shared kind is copied into it by the graphics card (see SharedPreviewImages). The texture is created again when the size or the
         * kind of the frames changes, and the size-changed function is called when the size does.
         */
        class PreviewSink : public IEyeSink
        {
        public:
            typedef std::function<void(const uint32_t& in_width,
                                       const uint32_t& in_height)> SizeChangedFunc;

            /* The device and its context must outlive the sink. */
            PreviewSink(ID3D11Device*          in_device_ptr,
                        ID3D11DeviceContext*   in_context_ptr,
                        const SizeChangedFunc& in_size_changed_func);
            ~PreviewSink();

            PreviewSink           (const PreviewSink&) = delete;
            PreviewSink& operator=(const PreviewSink&) = delete;

            /* Null until the first frame. */
            ID3D11ShaderResourceView* get_view_ptr() const;

            uint32_t get_height() const;
            uint32_t get_width () const;

            void on_frame(const Stereo::Transport::ImportedFrame& in_frame) override;

            /* Without them, frames of the shared kind are left out. The images must outlive the sink. */
            void set_shared_images(SharedPreviewImages* in_shared_images_ptr);

        private:
            /* Makes the texture for frames like the described one, if the one there is does not fit them. */
            void ensure_texture(const Stereo::Transport::FrameInfo& in_info);

            void release_texture();

            /* Writes the pixels of a frame in host memory into the texture. */
            void upload(const Stereo::Transport::ImportedFrame& in_frame);

            ID3D11DeviceContext*             m_context_ptr;
            ID3D11Device*                    m_device_ptr;
            uint32_t                         m_height;
            Stereo::Transport::TransportKind m_kind; /* of the frames the texture is made for */
            uint64_t                         m_last_frame_index;
            SharedPreviewImages*             m_shared_images_ptr;
            SizeChangedFunc                  m_size_changed_func;
            ID3D11Texture2D*                 m_texture_ptr;
            ID3D11ShaderResourceView*        m_view_ptr;
            uint32_t                         m_width;
        };
    }
}

#endif /* STEREO_PRESENTER_PREVIEW_SINK_H */
