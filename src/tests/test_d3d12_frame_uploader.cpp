/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for the upload of the eyes of a frame to textures of a device, on the GPU of the machine: what a producer wrote to the memory of
 * the channel is what is in the textures. A machine with no GPU which does Direct3D 12 skips them.
 */
#include <gtest/gtest.h>
#include "d3d12_device_fixture.h"
#include "data_fixtures.h"
#include "headset/d3d12/d3d12_frame_uploader.h"
#include "headset/d3d12/d3d12_shared_images.h"
#include "stereo/transport/frame_channel.h"
#include "stereo/transport/channel_frame_importer.h"
#include <vector>
#include <d3d12.h>
#include <wrl/client.h>

class D3D12FrameUploaderTest : public D3D12DeviceFixture
{
protected:
    /* What the producer writes for a pixel of an eye: it tells the eye, the column and the row, and the frame. */
    static void get_pixel(const uint32_t& in_eye,
                          const uint32_t& in_x,
                          const uint32_t& in_y,
                          const uint32_t& in_frame,
                          uint8_t*        out_pixel_ptr)
    {
        out_pixel_ptr[0] = static_cast<uint8_t>(in_x);
        out_pixel_ptr[1] = static_cast<uint8_t>(in_y);
        out_pixel_ptr[2] = static_cast<uint8_t>(in_eye * 100 + in_frame);
        out_pixel_ptr[3] = 255;
    }

    /* A frame of the eyes (one or two) as the producer writes it. */
    static void write_frame(Stereo::Transport::FrameChannel* in_channel_ptr,
                            const uint32_t&                in_n_eyes,
                            const uint32_t&                in_frame)
    {
        Stereo::Transport::FrameInfo info;

        info.frame_index = in_frame;
        info.height      = EYE_HEIGHT;
        info.n_eyes      = in_n_eyes;
        info.width       = EYE_WIDTH * in_n_eyes;

        uint8_t* const pixel_ptr = in_channel_ptr->begin_write_ptr(info);
        const uint32_t pitch = Stereo::Transport::FrameChannel::get_pitch(info.width);

        ASSERT_NE(pixel_ptr,
                  nullptr);

        for (uint32_t n_row = 0;
                      n_row < EYE_HEIGHT;
                    ++n_row)
        {
            for (uint32_t n_column = 0;
                          n_column < info.width;
                        ++n_column)
            {
                get_pixel(n_column / EYE_WIDTH,
                          n_column % EYE_WIDTH,
                          n_row,
                          in_frame,
                          pixel_ptr + static_cast<size_t>(n_row) * pitch + static_cast<size_t>(n_column) * 4);
            }
        }

        in_channel_ptr->end_write();
    }

    /* What the eye of the frame has to be in a texture. */
    static std::vector<uint8_t> make_expected(const uint32_t& in_eye,
                                              const uint32_t& in_frame)
    {
        std::vector<uint8_t> result_vec(static_cast<size_t>(EYE_WIDTH) * EYE_HEIGHT * 4);

        for (uint32_t n_row = 0;
                      n_row < EYE_HEIGHT;
                    ++n_row)
        {
            for (uint32_t n_column = 0;
                          n_column < EYE_WIDTH;
                        ++n_column)
            {
                get_pixel(in_eye,
                          n_column,
                          n_row,
                          in_frame,
                          result_vec.data() + (static_cast<size_t>(n_row) * EYE_WIDTH + n_column) * 4);
            }
        }

        return result_vec;
    }
};

TEST_F(D3D12FrameUploaderTest, TheEyesOfAFrameAreInTheTexturesAndTheTexturesAreInTheStateTheyWereIn)
{
    std::string error;
    const auto  session_id   = Tests::DataFixtures::make_session_id("eyes");
    auto        producer_ptr = Stereo::Transport::FrameChannel::open_ptr(session_id,
                                                                        &error);
    auto        consumer_ptr = Stereo::Transport::FrameChannel::open_ptr(session_id,
                                                                        &error);

    ASSERT_NE(producer_ptr,
              nullptr) << error;
    ASSERT_NE(consumer_ptr,
              nullptr) << error;

    Stereo::Transport::ChannelFrameImporter importer(std::move(consumer_ptr) );
    Headset::D3D12::D3D12FrameUploader     uploader(m_device_ptr.Get(),
                                                   m_queue_ptr.Get() );
    Stereo::Transport::ImportedFrame      frame;
    auto                                  left_ptr  = create_texture(DXGI_FORMAT_B8G8R8A8_UNORM);
    auto                                  right_ptr = create_texture(DXGI_FORMAT_B8G8R8A8_UNORM_SRGB);

    ASSERT_TRUE(uploader.is_ok(&error) ) << error;

    write_frame(producer_ptr.get(),
                2,
                7);

    ASSERT_TRUE(importer.acquire(&frame) );
    ASSERT_TRUE(uploader.upload(frame,
                                left_ptr.Get(),
                                right_ptr.Get(),
                                D3D12_RESOURCE_STATE_COPY_SOURCE,
                               &error) ) << error;

    importer.release();

    /* The right eye is not the left one, and the column of an eye starts at 0 whichever it is. */
    EXPECT_EQ(read_back(left_ptr.Get() ),
              make_expected(0,
                            7) );
    EXPECT_EQ(read_back(right_ptr.Get() ),
              make_expected(1,
                            7) );
}

TEST_F(D3D12FrameUploaderTest, FramesOfOtherSlotsAndOfOneEyeAreUploadedToo)
{
    std::string error;
    const auto  session_id   = Tests::DataFixtures::make_session_id("slots");
    auto        producer_ptr = Stereo::Transport::FrameChannel::open_ptr(session_id,
                                                                        &error);
    auto        consumer_ptr = Stereo::Transport::FrameChannel::open_ptr(session_id,
                                                                        &error);

    ASSERT_NE(producer_ptr,
              nullptr) << error;
    ASSERT_NE(consumer_ptr,
              nullptr) << error;

    Stereo::Transport::ChannelFrameImporter importer(std::move(consumer_ptr) );
    Headset::D3D12::D3D12FrameUploader     uploader(m_device_ptr.Get(),
                                                   m_queue_ptr.Get() );
    Stereo::Transport::ImportedFrame      frame;
    auto                                  left_ptr  = create_texture(DXGI_FORMAT_B8G8R8A8_UNORM);
    auto                                  right_ptr = create_texture(DXGI_FORMAT_B8G8R8A8_UNORM);

    /* Each frame is written to the next slot of the channel, so these are three different pieces of memory, and then the first again. */
    for (uint32_t n_frame = 1;
                  n_frame <= 4;
                ++n_frame)
    {
        const uint32_t n_eyes = (n_frame == 3) ? 1 : 2;

        write_frame(producer_ptr.get(),
                    n_eyes,
                    n_frame);

        ASSERT_TRUE(importer.acquire(&frame) );
        ASSERT_TRUE(uploader.upload(frame,
                                    left_ptr.Get(),
                                    right_ptr.Get(),
                                    D3D12_RESOURCE_STATE_COPY_SOURCE,
                                   &error) ) << error;

        importer.release();

        EXPECT_EQ(read_back(left_ptr.Get() ),
                  make_expected(0,
                                n_frame) ) << "left, frame " << n_frame;
        EXPECT_EQ(read_back(right_ptr.Get() ),
                  make_expected((n_eyes == 1) ? 0 : 1,
                                n_frame) ) << "right, frame " << n_frame;
    }
}

TEST_F(D3D12FrameUploaderTest, ATextureSmallerThanAnEyeIsRefused)
{
    std::string error;
    const auto  session_id   = Tests::DataFixtures::make_session_id("small");
    auto        producer_ptr = Stereo::Transport::FrameChannel::open_ptr(session_id,
                                                                        &error);
    auto        consumer_ptr = Stereo::Transport::FrameChannel::open_ptr(session_id,
                                                                        &error);

    ASSERT_NE(producer_ptr,
              nullptr) << error;
    ASSERT_NE(consumer_ptr,
              nullptr) << error;

    Stereo::Transport::ChannelFrameImporter importer(std::move(consumer_ptr) );
    Headset::D3D12::D3D12FrameUploader     uploader(m_device_ptr.Get(),
                                                   m_queue_ptr.Get() );
    Stereo::Transport::ImportedFrame      frame;
    auto                                  texture_ptr = create_texture(DXGI_FORMAT_B8G8R8A8_UNORM);

    /* An eye which is wider than the texture. */
    Stereo::Transport::FrameInfo info;

    info.height = EYE_HEIGHT;
    info.n_eyes = 2;
    info.width  = 2 * (EYE_WIDTH + 10);

    ASSERT_NE(producer_ptr->begin_write_ptr(info),
              nullptr);

    producer_ptr->end_write();

    ASSERT_TRUE(importer.acquire(&frame) );

    EXPECT_FALSE(uploader.upload(frame,
                                 texture_ptr.Get(),
                                 texture_ptr.Get(),
                                 D3D12_RESOURCE_STATE_COPY_SOURCE,
                                &error) );
    EXPECT_FALSE(error.empty() );

    importer.release();
}

/* Plays the part of a producer of the shared kind: opens a texture and the fence under their names, copies an image of two eyes into the
 * texture and signals the fence, if it is told to.
 */
class D3D12SharedFrameUploadTest : public D3D12FrameUploaderTest
{
protected:
    void write_shared_texture(Stereo::Transport::FrameChannel* inout_channel_ptr,
                              const uint32_t&                  in_generation,
                              const uint32_t&                  in_slot,
                              const uint32_t&                  in_frame,
                              const uint64_t&                  in_value,
                              const bool&                      in_is_signalled)
    {
        Microsoft::WRL::ComPtr<ID3D12CommandAllocator>    allocator_ptr;
        D3D12_TEXTURE_COPY_LOCATION                       destination     = {};
        HANDLE                                            fence_handle    = nullptr;
        Microsoft::WRL::ComPtr<ID3D12Fence>               fence_ptr;
        D3D12_HEAP_PROPERTIES                             heap_properties = {};
        Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> list_ptr;
        const uint32_t                                    pitch           = Stereo::Transport::FrameChannel::get_pitch(2 * EYE_WIDTH);
        D3D12_TEXTURE_COPY_LOCATION                       source          = {};
        HANDLE                                            texture_handle  = nullptr;
        Microsoft::WRL::ComPtr<ID3D12Resource>            texture_ptr;
        D3D12_RESOURCE_DESC                               upload_desc     = {};
        Microsoft::WRL::ComPtr<ID3D12Resource>            upload_ptr;
        uint8_t*                                          data_ptr        = nullptr;

        ASSERT_TRUE(SUCCEEDED(m_device_ptr->OpenSharedHandleByName(inout_channel_ptr->get_shared_texture_name(in_generation,
                                                                                                              in_slot).c_str(),
                                                                   GENERIC_ALL,
                                                                  &texture_handle) ));
        ASSERT_TRUE(SUCCEEDED(m_device_ptr->OpenSharedHandle(texture_handle,
                                                             IID_PPV_ARGS(texture_ptr.GetAddressOf() ))));
        ASSERT_TRUE(SUCCEEDED(m_device_ptr->OpenSharedHandleByName(inout_channel_ptr->get_shared_fence_name(in_generation).c_str(),
                                                                   GENERIC_ALL,
                                                                  &fence_handle) ));
        ASSERT_TRUE(SUCCEEDED(m_device_ptr->OpenSharedHandle(fence_handle,
                                                             IID_PPV_ARGS(fence_ptr.GetAddressOf() ))));

        heap_properties.Type = D3D12_HEAP_TYPE_UPLOAD;

        upload_desc.DepthOrArraySize = 1;
        upload_desc.Dimension        = D3D12_RESOURCE_DIMENSION_BUFFER;
        upload_desc.Height           = 1;
        upload_desc.Layout           = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        upload_desc.MipLevels        = 1;
        upload_desc.SampleDesc.Count = 1;
        upload_desc.Width            = static_cast<uint64_t>(pitch) * EYE_HEIGHT;

        ASSERT_TRUE(SUCCEEDED(m_device_ptr->CreateCommittedResource(&heap_properties,
                                                                    D3D12_HEAP_FLAG_NONE,
                                                                   &upload_desc,
                                                                    D3D12_RESOURCE_STATE_GENERIC_READ,
                                                                    nullptr, /* in_optimized_clear_value_ptr */
                                                                    IID_PPV_ARGS(upload_ptr.GetAddressOf() ))));
        ASSERT_TRUE(SUCCEEDED(upload_ptr->Map(0, /* in_subresource */
                                              nullptr, /* in_read_range_ptr */
                                              reinterpret_cast<void**>(&data_ptr) )));

        for (uint32_t n_row = 0;
                      n_row < EYE_HEIGHT;
                    ++n_row)
        {
            for (uint32_t n_column = 0;
                          n_column < 2 * EYE_WIDTH;
                        ++n_column)
            {
                get_pixel(n_column / EYE_WIDTH,
                          n_column % EYE_WIDTH,
                          n_row,
                          in_frame,
                          data_ptr + static_cast<size_t>(n_row) * pitch + static_cast<size_t>(n_column) * 4);
            }
        }

        upload_ptr->Unmap(0, /* in_subresource */
                          nullptr); /* in_written_range_ptr */

        source.pResource                          = upload_ptr.Get();
        source.PlacedFootprint.Footprint.Depth    = 1;
        source.PlacedFootprint.Footprint.Format   = DXGI_FORMAT_R8G8B8A8_UNORM;
        source.PlacedFootprint.Footprint.Height   = EYE_HEIGHT;
        source.PlacedFootprint.Footprint.RowPitch = pitch;
        source.PlacedFootprint.Footprint.Width    = 2 * EYE_WIDTH;
        source.Type                               = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;

        destination.pResource = texture_ptr.Get();
        destination.Type      = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;

        m_device_ptr->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                             IID_PPV_ARGS(allocator_ptr.GetAddressOf() ));
        m_device_ptr->CreateCommandList(0, /* in_node_mask */
                                        D3D12_COMMAND_LIST_TYPE_DIRECT,
                                        allocator_ptr.Get(),
                                        nullptr, /* in_initial_state_ptr */
                                        IID_PPV_ARGS(list_ptr.GetAddressOf() ));

        list_ptr->CopyTextureRegion(&destination,
                                     0, /* in_dst_x */
                                     0, /* in_dst_y */
                                     0, /* in_dst_z */
                                    &source,
                                     nullptr); /* in_src_box_ptr */
        list_ptr->Close();

        {
            ID3D12CommandList* const list_ptr_array[] = {list_ptr.Get()};

            m_queue_ptr->ExecuteCommandLists(1,
                                             list_ptr_array);
        }

        /* The copy has to be over before the list and the buffer go away, whether the shared fence is signalled or not. */
        {
            Microsoft::WRL::ComPtr<ID3D12Fence> done_fence_ptr;

            m_device_ptr->CreateFence(0, /* in_initial_value */
                                      D3D12_FENCE_FLAG_NONE,
                                      IID_PPV_ARGS(done_fence_ptr.GetAddressOf() ));
            m_queue_ptr->Signal(done_fence_ptr.Get(),
                                1);

            while (done_fence_ptr->GetCompletedValue() < 1)
            {
                ::Sleep(1);
            }
        }

        if (in_is_signalled)
        {
            m_queue_ptr->Signal(fence_ptr.Get(),
                                in_value);
        }

        ::CloseHandle(fence_handle);
        ::CloseHandle(texture_handle);
    }
};

TEST_F(D3D12SharedFrameUploadTest, TheEyesOfASharedImageAreCopiedOnceTheFenceSaysItIsWritten)
{
    std::string error;
    const auto  session_id   = Tests::DataFixtures::make_session_id("shared-upload");
    auto        producer_ptr = Stereo::Transport::FrameChannel::open_ptr(session_id,
                                                                        &error);
    auto        consumer_ptr = Stereo::Transport::FrameChannel::open_ptr(session_id,
                                                                        &error);

    ASSERT_NE(producer_ptr,
              nullptr) << error;
    ASSERT_NE(consumer_ptr,
              nullptr) << error;

    Stereo::Transport::ChannelFrameImporter importer  (std::move(consumer_ptr) );
    auto                                    images_ptr = Headset::D3D12::D3D12SharedImages::create_ptr(m_device_ptr.Get(),
                                                                                                      &error);
    Headset::D3D12::D3D12FrameUploader      uploader  (m_device_ptr.Get(),
                                                       m_queue_ptr.Get() );
    Stereo::Transport::SharedImagesOffer    offer;
    Stereo::Transport::ImportedFrame        frame;
    auto                                    left_ptr  = create_texture(DXGI_FORMAT_R8G8B8A8_UNORM);
    auto                                    right_ptr = create_texture(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);

    ASSERT_NE(images_ptr,
              nullptr) << error;

    uploader.set_shared_images(images_ptr.get() );

    const uint32_t generation = producer_ptr->request_shared_images(2 * EYE_WIDTH,
                                                                    EYE_HEIGHT);

    ASSERT_TRUE(images_ptr->serve_request(&importer,
                                          &error) ) << error;
    ASSERT_TRUE(producer_ptr->get_shared_images_offer(&offer) );
    ASSERT_EQ  (offer.generation,
                generation);
    EXPECT_GE  (offer.n_texture_bytes,
                static_cast<uint64_t>(2) * EYE_WIDTH * EYE_HEIGHT * 4);

    /* The second image is not signalled, so it is not copied. */
    for (uint32_t n_frame = 1;
                  n_frame <= 2;
                ++n_frame)
    {
        const bool                   is_signalled = (n_frame == 1);
        Stereo::Transport::FrameInfo info;
        uint32_t                     slot         = 0;

        info.frame_index       = n_frame;
        info.height            = EYE_HEIGHT;
        info.n_eyes            = 2;
        info.shared_generation = generation;
        info.shared_value      = n_frame;
        info.width             = 2 * EYE_WIDTH;

        ASSERT_TRUE(producer_ptr->begin_write_shared(info,
                                                     &slot) );

        write_shared_texture(producer_ptr.get(),
                             generation,
                             slot,
                             n_frame,
                             n_frame,
                             is_signalled);

        producer_ptr->end_write();

        ASSERT_TRUE(importer.acquire(&frame) );

        EXPECT_EQ(uploader.upload(frame,
                                  left_ptr.Get(),
                                  right_ptr.Get(),
                                  D3D12_RESOURCE_STATE_COPY_SOURCE,
                                 &error),
                  is_signalled) << error;

        importer.release();

        /* The textures still hold the first image after the second one was refused. */
        EXPECT_EQ(read_back(left_ptr.Get() ),
                  make_expected(0,
                                1) );
        EXPECT_EQ(read_back(right_ptr.Get() ),
                  make_expected(1,
                                1) );
    }
}
