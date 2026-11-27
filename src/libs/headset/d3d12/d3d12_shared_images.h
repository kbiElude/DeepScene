/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef HEADSET_D3D12_D3D12_SHARED_IMAGES_H
#define HEADSET_D3D12_D3D12_SHARED_IMAGES_H

#include "stereo/transport/frame_channel.h"
#include "stereo/transport/i_frame_importer.h"
#include "stereo/transport/types.h"
#include <array>
#include <memory>
#include <stdint.h>
#include <string>
#include <d3d12.h>
#include <wrl/client.h>

namespace Headset
{
    namespace D3D12
    {
        /* The textures and the fence that a producer writes the images of the shared kind into (see Stereo::Transport::SharedImagesOffer):
         * Direct3D 12 resources of 8 bits each of red, green, blue and alpha, one for each slot of the channel, shared under names. They are
         * made for the size that the producer asks for.
         *
         * Not thread-safe.
         */
        class D3D12SharedImages
        {
        public:
            /* The device must outlive the object. Null, with the error set, if the object cannot be made. */
            static std::unique_ptr<D3D12SharedImages> create_ptr(ID3D12Device* in_device_ptr,
                                                                 std::string*  out_error_ptr);

            ~D3D12SharedImages();

            D3D12SharedImages           (const D3D12SharedImages&) = delete;
            D3D12SharedImages& operator=(const D3D12SharedImages&) = delete;

            /* The handle of the fence, which opens it on another device; null if there are no textures. */
            HANDLE get_fence_handle() const;

            /* The generation of the request that the textures answer; 0: there are no textures. */
            uint32_t get_generation() const;

            /* The handle of the texture of a slot, which opens it on another device; null if there are no textures. */
            HANDLE get_texture_handle(const uint32_t& in_slot) const;

            /* The texture that holds the image of the frame, in the common state; null if the frame is not of the textures there are. */
            ID3D12Resource* get_texture_ptr(const Stereo::Transport::FrameInfo& in_info) const;

            /* Makes the textures that the producer asks for through the importer, if it has asked for others than the ones there are, and
             * tells the producer about them. Returns false and sets the error if they cannot be made; a request is tried once.
             */
            bool serve_request(Stereo::Transport::IFrameImporter* inout_importer_ptr,
                               std::string*                       out_error_ptr);

            /* Waits until the graphics card has written the image of the frame. False if the frame is not of the textures there are, or the
             * card did not finish in time (for example, because the producer ended).
             */
            bool wait_for_image(const Stereo::Transport::FrameInfo& in_info);

            /* Has the queue wait for the image of the frame before the work that is submitted to it next. Call it after wait_for_image(). */
            bool wait_for_image_on_queue(ID3D12CommandQueue*                 in_queue_ptr,
                                         const Stereo::Transport::FrameInfo& in_info) const;

        private:
            explicit D3D12SharedImages(ID3D12Device* in_device_ptr);

            /* Makes the textures and the fence of a request under the names of the importer's channel. */
            bool make(const Stereo::Transport::IFrameImporter&      in_importer,
                      const Stereo::Transport::SharedImagesRequest& in_request,
                      std::string*                                  out_error_ptr);

            /* Makes the shared fence under the name. */
            bool make_fence(const std::wstring& in_name);

            /* Makes one shared texture under the name. */
            bool make_texture(const D3D12_RESOURCE_DESC& in_description,
                              const std::wstring&        in_name,
                              const uint32_t&            in_slot);

            void release_images();

            ID3D12Device*                                                                                m_device_ptr;
            HANDLE                                                                                       m_event;
            HANDLE                                                                                       m_fence_handle;
            Microsoft::WRL::ComPtr<ID3D12Fence>                                                          m_fence_ptr;         /* the producer signals it when an image is written */
            uint32_t                                                                                     m_generation;        /* 0: no textures */
            uint32_t                                                                                     m_served_generation; /* of the last request that was tried */
            std::array<HANDLE, Stereo::Transport::FrameChannel::N_SLOTS>                                 m_texture_handle_array;
            std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, Stereo::Transport::FrameChannel::N_SLOTS> m_texture_ptr_array;
        };
    }
}

#endif /* HEADSET_D3D12_D3D12_SHARED_IMAGES_H */
