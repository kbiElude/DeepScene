/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_PRESENTER_SHARED_PREVIEW_IMAGES_H
#define STEREO_PRESENTER_SHARED_PREVIEW_IMAGES_H

#include "stereo/transport/i_frame_importer.h"
#include "types.h"
#include <array>
#include <d3d11_4.h>
#include <d3d12.h>
#include <memory>
#include <stdint.h>
#include <string>
#include <wrl/client.h>

namespace Stereo
{
    namespace Presenter
    {
        /* The textures and the fence that a producer writes the images of the shared kind into (see Stereo::Transport::SharedImagesOffer),
         * and the copy of an image into a texture of a Direct3D 11 window. The textures are Direct3D 12 resources, made on the graphics card of
         * the window's device and opened by that device.
         */
        class SharedPreviewImages
        {
        public:
            ~SharedPreviewImages();

            SharedPreviewImages           (const SharedPreviewImages&) = delete;
            SharedPreviewImages& operator=(const SharedPreviewImages&) = delete;

            /* Waits until the graphics card has written the image of the frame, then copies it into the destination, a texture of the same
             * size with 8 bits each of red, green, blue and alpha. Returns when the copy is done, so that the producer may write the shared
             * texture again. False if the frame is not of the textures made last, or the card did not finish in time.
             */
            bool copy(const Stereo::Transport::FrameInfo& in_info,
                      ID3D11Texture2D*                    in_destination_ptr);

            /* Makes the textures and the fence that a request asks for, under the names of the importer's channel; the ones made before are
             * released. Sets out_offer_ptr to what to tell the producer.
             */
            bool make(const Stereo::Transport::IFrameImporter&      in_importer,
                      const Stereo::Transport::SharedImagesRequest& in_request,
                      Stereo::Transport::SharedImagesOffer*         out_offer_ptr,
                      std::string*                                  out_error_ptr);

            /* Null, with the error set, if the device or Direct3D 12 cannot share textures and fences. */
            static std::unique_ptr<SharedPreviewImages> create_ptr(ID3D11Device*        in_device_ptr,
                                                                   ID3D11DeviceContext* in_context_ptr,
                                                                   std::string*         out_error_ptr);

        private:

            SharedPreviewImages();

            /* Makes the shared fence under the name and opens it with the window's device. */
            bool make_fence(const std::wstring& in_name);

            /* Makes one shared texture under the name and opens it with the window's device. */
            bool make_texture(const D3D12_RESOURCE_DESC&   in_description,
                              const D3D12_HEAP_PROPERTIES& in_heap,
                              const std::wstring&          in_name,
                              SharedPreviewSlot*           out_slot_ptr);

            void release_images();

            /* Waits until the fence reaches the value; false if it does not in time. */
            bool wait_for_fence(ID3D11Fence*    in_fence_ptr,
                                const uint64_t& in_value,
                                const uint32_t& in_timeout_n_milliseconds) const;

            uint64_t                                                          m_adapter_luid;
            Microsoft::WRL::ComPtr<ID3D11DeviceContext4>                      m_context_ptr;
            Microsoft::WRL::ComPtr<ID3D11Fence>                               m_copy_fence_ptr;  /* counts the copies that the card has done */
            uint64_t                                                          m_copy_fence_value;
            Microsoft::WRL::ComPtr<ID3D12Device>                              m_d3d12_device_ptr;
            Microsoft::WRL::ComPtr<ID3D11Device5>                             m_device_ptr;
            HANDLE                                                            m_event;
            HANDLE                                                            m_fence_handle;
            uint32_t                                                          m_generation;      /* 0: no textures */
            std::array<SharedPreviewSlot, Stereo::Transport::N_CHANNEL_SLOTS> m_slot_array;
            Microsoft::WRL::ComPtr<ID3D12Fence>                               m_written_d3d12_fence_ptr;
            Microsoft::WRL::ComPtr<ID3D11Fence>                               m_written_fence_ptr; /* the producer signals it when an image is written */
        };
    }
}

#endif /* STEREO_PRESENTER_SHARED_PREVIEW_IMAGES_H */
