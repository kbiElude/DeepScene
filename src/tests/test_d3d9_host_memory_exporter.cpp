/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for D3D9HostMemoryExporter: a surface with both eyes side by side reaches the reader of the channel, frame after frame, and nothing of it is locked any more in the end.
 * Tests for D3D9WindowHider: which devices it refuses.
 */
#include <gtest/gtest.h>
#include "data_fixtures.h"
#include "D3D9/d3d9_host_memory_exporter.h"
#include "D3D9/d3d9_window_hider.h"
#include "stereo/transport/frame_channel.h"
#include <array>
#include <chrono>
#include <memory>
#include <thread>
#include <vector>

namespace
{
    namespace D3D9 = Interception::Hooks::D3D9;

    constexpr UINT EYE_WIDTH = 3;
    constexpr UINT HEIGHT    = 2;
    constexpr UINT WIDTH     = EYE_WIDTH * 2;

    struct FakeDevice;

    struct FakeObject
    {
        void**                vtable_ptr = nullptr; /* must be the first member */
        FakeDevice*           device_ptr = nullptr;
        std::vector<uint32_t> pixel_u32_vec;
    };

    struct FakeDevice
    {
        void**                                   vtable_ptr    = nullptr; /* must be the first member */
        BOOL                                     is_windowed   = TRUE;
        int                                      n_locked      = 0;
        std::vector<std::unique_ptr<FakeObject>> object_ptr_vec;
        FakeObject                               swap_chain;
        FakeObject                               target;
    };

    std::array<void*, 32> g_surface_vtable_array;
    std::array<void*, 32> g_swap_chain_vtable_array;

    unsigned long __stdcall count_references(void*)
    {
        return 1;
    }

    HRESULT __stdcall create_memory_surface(FakeDevice* in_device_ptr, UINT, UINT, DWORD, DWORD, FakeObject** out_surface_ptr_ptr, HANDLE*)
    {
        in_device_ptr->object_ptr_vec.emplace_back(new FakeObject() );

        *out_surface_ptr_ptr = in_device_ptr->object_ptr_vec.back().get();

        (*out_surface_ptr_ptr)->device_ptr = in_device_ptr;
        (*out_surface_ptr_ptr)->vtable_ptr = g_surface_vtable_array.data();

        return 0;
    }

    HRESULT __stdcall get_creation_parameters(FakeDevice*, D3D9::D3DDEVICE_CREATION_PARAMETERS* out_parameters_ptr)
    {
        *out_parameters_ptr = {};

        return 0;
    }

    HRESULT __stdcall get_description(FakeObject*, D3D9::D3DSURFACE_DESC* out_description_ptr)
    {
        *out_description_ptr        = {};
        out_description_ptr->Format = D3D9::D3DFMT_X8R8G8B8;
        out_description_ptr->Height = HEIGHT;
        out_description_ptr->Width  = WIDTH;

        return 0;
    }

    HRESULT __stdcall get_present_parameters(FakeObject* in_swap_chain_ptr, D3D9::D3DPRESENT_PARAMETERS* out_parameters_ptr)
    {
        *out_parameters_ptr          = {};
        out_parameters_ptr->Windowed = in_swap_chain_ptr->device_ptr->is_windowed;

        return 0;
    }

    HRESULT __stdcall get_render_target_data(FakeDevice*, FakeObject* in_target_ptr, FakeObject* in_memory_surface_ptr)
    {
        in_memory_surface_ptr->pixel_u32_vec = in_target_ptr->pixel_u32_vec;

        return 0;
    }

    HRESULT __stdcall get_swap_chain(FakeDevice* in_device_ptr, UINT, FakeObject** out_swap_chain_ptr_ptr)
    {
        *out_swap_chain_ptr_ptr = &in_device_ptr->swap_chain;

        return 0;
    }

    HRESULT __stdcall lock_rect(FakeObject* in_surface_ptr, D3D9::D3DLOCKED_RECT* out_locked_rect_ptr, const RECT*, DWORD)
    {
        in_surface_ptr->device_ptr->n_locked++;

        out_locked_rect_ptr->pBits = in_surface_ptr->pixel_u32_vec.data();
        out_locked_rect_ptr->Pitch = static_cast<INT>(WIDTH * sizeof(uint32_t) );

        return 0;
    }

    HRESULT __stdcall unlock_rect(FakeObject* in_surface_ptr)
    {
        in_surface_ptr->device_ptr->n_locked--;

        return 0;
    }

    class D3D9HostMemoryExporterTest : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            g_surface_vtable_array.fill   (nullptr);
            g_swap_chain_vtable_array.fill(nullptr);
            m_device_vtable_array.fill    (nullptr);

            g_surface_vtable_array.at(1)                                           = reinterpret_cast<void*>(&count_references);
            g_surface_vtable_array.at(2)                                           = reinterpret_cast<void*>(&count_references);
            g_surface_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)    = reinterpret_cast<void*>(&get_description);
            g_surface_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_LOCKRECT)   = reinterpret_cast<void*>(&lock_rect);
            g_surface_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_UNLOCKRECT) = reinterpret_cast<void*>(&unlock_rect);

            g_swap_chain_vtable_array.at(2)                                                       = reinterpret_cast<void*>(&count_references);
            g_swap_chain_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DSWAPCHAIN9_GETPRESENTPARAMETERS) = reinterpret_cast<void*>(&get_present_parameters);

            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE) = reinterpret_cast<void*>(&create_memory_surface);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETCREATIONPARAMETERS)       = reinterpret_cast<void*>(&get_creation_parameters);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETRENDERTARGETDATA)         = reinterpret_cast<void*>(&get_render_target_data);
            m_device_vtable_array.at(D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETSWAPCHAIN)                = reinterpret_cast<void*>(&get_swap_chain);

            m_device.swap_chain.device_ptr = &m_device;
            m_device.swap_chain.vtable_ptr = g_swap_chain_vtable_array.data();
            m_device.target.device_ptr     = &m_device;
            m_device.target.vtable_ptr     = g_surface_vtable_array.data();
            m_device.vtable_ptr            = m_device_vtable_array.data();
        }

        FakeDevice             m_device;
        std::array<void*, 192> m_device_vtable_array;
    };
}

TEST_F(D3D9HostMemoryExporterTest, BothEyesOfEachFrameReachTheChannel)
{
    constexpr uint32_t N_FRAMES = 5; /* more than there are sets of surfaces */

    std::string       error;
    const std::string session_id   = Tests::DataFixtures::make_session_id("d3d9_exporter");
    const auto        consumer_ptr = Stereo::Transport::FrameChannel::open_ptr(session_id,
                                                                              &error);
    const auto        producer_ptr = Stereo::Transport::FrameChannel::open_ptr(session_id,
                                                                              &error);

    ASSERT_NE(consumer_ptr, nullptr) << error;
    ASSERT_NE(producer_ptr, nullptr) << error;

    Analysis::Recipe::FramePacing frame_pacing;

    frame_pacing.mode = Analysis::Recipe::FramePacingMode::SCREEN_ONLY;

    {
        Stereo::ConverterDLL::D3D9HostMemoryExporter exporter(producer_ptr.get(),
                                                              frame_pacing);
        Stereo::Transport::ExportSource              source;

        source.api_device_ptr   = &m_device;
        source.left_surface_ptr = &m_device.target;

        /* Nobody has said yet that the images are wanted. */
        EXPECT_EQ(exporter.export_frame(0, source),
                  Stereo::Transport::ExportStatus::NOT_READY);

        consumer_ptr->set_accepted_kinds(exporter.get_offered_kinds() );

        for (uint32_t n_frame = 1;
                      n_frame <= N_FRAMES;
                    ++n_frame)
        {
            m_device.target.pixel_u32_vec.clear();

            for (uint32_t n_pixel = 0;
                          n_pixel < WIDTH * HEIGHT;
                        ++n_pixel)
            {
                m_device.target.pixel_u32_vec.push_back(n_frame * 0x10000 + n_pixel);
            }

            ASSERT_EQ(exporter.export_frame(n_frame, source),
                      Stereo::Transport::ExportStatus::EXPORTED);

            /* The threads copy the frame while the application goes on. */
            for (uint32_t n_wait = 0;
                          n_wait < 2000 && consumer_ptr->get_n_frames_published() < n_frame;
                        ++n_wait)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1) );
            }

            Stereo::Transport::FrameInfo info;
            const uint8_t*               pixel_ptr = nullptr;

            ASSERT_TRUE(consumer_ptr->begin_read(&info,
                                                 &pixel_ptr) );
            EXPECT_EQ  (info.frame_index, n_frame);
            EXPECT_EQ  (info.height,      HEIGHT);
            EXPECT_EQ  (info.n_eyes,      2u);
            EXPECT_EQ  (info.width,       WIDTH);

            for (uint32_t n_pixel = 0;
                          n_pixel < WIDTH * HEIGHT;
                        ++n_pixel)
            {
                const uint8_t* const row_ptr = pixel_ptr + static_cast<size_t>(n_pixel / WIDTH) * Stereo::Transport::FrameChannel::get_pitch(WIDTH);
                const uint32_t       pixel   = reinterpret_cast<const uint32_t*>(row_ptr)[n_pixel % WIDTH];

                EXPECT_EQ(pixel,
                          0xFF000000u | (n_frame * 0x10000 + n_pixel) ) << n_pixel;
            }

            consumer_ptr->end_read();
        }
    }

    /* One surface for each set, and none is locked once the exporter is gone. */
    EXPECT_EQ(m_device.n_locked,              0);
    EXPECT_EQ(m_device.object_ptr_vec.size(), 2u);
}

TEST_F(D3D9HostMemoryExporterTest, OnlyADeviceInAWindowCanBeHidden)
{
    auto* const                           device_ptr   = reinterpret_cast<D3D9::IDirect3DDevice9*>(&m_device);
    std::string                           error;
    Stereo::ConverterDLL::D3D9WindowHider window_hider;

    m_device.is_windowed = FALSE;

    /* Without a viewer the application may do as it likes. */
    EXPECT_TRUE(window_hider.hide_windows_of(device_ptr,
                                            &error) );

    window_hider.set_is_enabled(true);

    EXPECT_FALSE(window_hider.hide_windows_of(device_ptr,
                                             &error) );
    EXPECT_NE   (error.find("in a window"),
                 std::string::npos) << error;

    m_device.is_windowed = TRUE;

    EXPECT_TRUE(window_hider.hide_windows_of(device_ptr,
                                            &error) );
}
