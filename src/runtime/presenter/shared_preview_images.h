/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_PRESENTER_SHARED_PREVIEW_IMAGES_H
#define STEREO_PRESENTER_SHARED_PREVIEW_IMAGES_H

#include "headset/d3d12/d3d12_shared_images.h"
#include "stereo/transport/frame_channel.h"
#include "stereo/transport/i_frame_importer.h"
#include <array>
#include <d3d11_4.h>
#include <memory>
#include <stdint.h>
#include <string>
#include <wrl/client.h>

namespace Stereo
{
    namespace Presenter
    {
        /* The shared textures of a Direct3D 11 window (see Headset::D3D12::D3D12SharedImages, which makes them on the graphics card of the
         * window's device), and the copy of an image into a texture of the window.
         */
        class SharedPreviewImages
        {
        public:
            /* Null, with the error set, if the device or Direct3D 12 cannot share textures and fences. */
            static std::unique_ptr<SharedPreviewImages> create_ptr(ID3D11Device*        in_device_ptr,
                                                                   ID3D11DeviceContext* in_context_ptr,
                                                                   std::string*         out_error_ptr);

            ~SharedPreviewImages();

            SharedPreviewImages           (const SharedPreviewImages&) = delete;
            SharedPreviewImages& operator=(const SharedPreviewImages&) = delete;

            /* Waits until the graphics card has written the image of the frame, then copies it into the destination, a texture of the same
             * size with 8 bits each of red, green, blue and alpha. Returns when the copy is done, so that the producer may write the shared
             * texture again. False if the frame is not of the textures there are, or the card did not finish in time.
             */
            bool copy(const Stereo::Transport::FrameInfo& in_info,
                      ID3D11Texture2D*                    in_destination_ptr);

            /* See Headset::D3D12::D3D12SharedImages::serve_request(). */
            bool serve_request(Stereo::Transport::IFrameImporter* inout_importer_ptr,
                               std::string*                       out_error_ptr);

        private:
            SharedPreviewImages();

            /* Opens the textures and the fence there are on the window's device, if they are not open yet. */
            bool open_images();

            Microsoft::WRL::ComPtr<ID3D11DeviceContext4>                                                  m_context_ptr;
            Microsoft::WRL::ComPtr<ID3D11Fence>                                                           m_copy_fence_ptr;    /* counts the copies that the card has done */
            uint64_t                                                                                      m_copy_fence_value;
            Microsoft::WRL::ComPtr<ID3D12Device>                                                          m_d3d12_device_ptr;
            Microsoft::WRL::ComPtr<ID3D11Device5>                                                         m_device_ptr;
            HANDLE                                                                                        m_event;
            std::unique_ptr<Headset::D3D12::D3D12SharedImages>                                            m_images_ptr;        /* declared after its device */
            uint32_t                                                                                      m_open_generation;   /* 0: nothing is open */
            std::array<Microsoft::WRL::ComPtr<ID3D11Texture2D>, Stereo::Transport::FrameChannel::N_SLOTS> m_texture_ptr_array;
            Microsoft::WRL::ComPtr<ID3D11Fence>                                                           m_written_fence_ptr; /* the producer signals it when an image is written */
        };
    }
}

#endif /* STEREO_PRESENTER_SHARED_PREVIEW_IMAGES_H */
