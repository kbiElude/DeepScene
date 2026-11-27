/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "headset/d3d12/d3d12_shared_images.h"
#include <string.h>

Headset::D3D12::D3D12SharedImages::D3D12SharedImages(ID3D12Device* in_device_ptr)
    :m_device_ptr          (in_device_ptr),
     m_event               (nullptr),
     m_fence_handle        (nullptr),
     m_generation          (0),
     m_served_generation   (0),
     m_texture_handle_array()
{
    /* Stub */
}

Headset::D3D12::D3D12SharedImages::~D3D12SharedImages()
{
    release_images();

    if (m_event != nullptr)
    {
        ::CloseHandle(m_event);
    }
}

std::unique_ptr<Headset::D3D12::D3D12SharedImages> Headset::D3D12::D3D12SharedImages::create_ptr(ID3D12Device* in_device_ptr,
                                                                                                 std::string*  out_error_ptr)
{
    std::unique_ptr<D3D12SharedImages> result_ptr(new D3D12SharedImages(in_device_ptr) );

    result_ptr->m_event = ::CreateEventW(nullptr,
                                         FALSE, /* bManualReset  */
                                         FALSE, /* bInitialState */
                                         nullptr);

    if (result_ptr->m_event == nullptr)
    {
        *out_error_ptr = "an event cannot be made";

        result_ptr.reset();
    }

    return result_ptr;
}

HANDLE Headset::D3D12::D3D12SharedImages::get_fence_handle() const
{
    return m_fence_handle;
}

uint32_t Headset::D3D12::D3D12SharedImages::get_generation() const
{
    return m_generation;
}

HANDLE Headset::D3D12::D3D12SharedImages::get_texture_handle(const uint32_t& in_slot) const
{
    return m_texture_handle_array.at(in_slot);
}

ID3D12Resource* Headset::D3D12::D3D12SharedImages::get_texture_ptr(const Stereo::Transport::FrameInfo& in_info) const
{
    ID3D12Resource* result_ptr = nullptr;

    if (m_generation              != 0            &&
        in_info.shared_generation == m_generation &&
        in_info.slot              <  Stereo::Transport::FrameChannel::N_SLOTS)
    {
        result_ptr = m_texture_ptr_array.at(in_info.slot).Get();
    }

    return result_ptr;
}

bool Headset::D3D12::D3D12SharedImages::make(const Stereo::Transport::IFrameImporter&      in_importer,
                                             const Stereo::Transport::SharedImagesRequest& in_request,
                                             std::string*                                  out_error_ptr)
{
    bool                are_made    = false;
    D3D12_RESOURCE_DESC description = {};
    bool                result      = false;

    release_images();

    description.DepthOrArraySize = 1;
    description.Dimension        = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    description.Flags            = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
    description.Format           = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.Height           = in_request.height;
    description.MipLevels        = 1;
    description.SampleDesc.Count = 1;
    description.Width            = in_request.width;

    are_made = make_fence(in_importer.get_shared_fence_name(in_request.generation) );

    if (are_made == false)
    {
        *out_error_ptr = "a shared fence cannot be made";

        goto end;
    }

    for (uint32_t n_slot = 0;
                  n_slot < Stereo::Transport::FrameChannel::N_SLOTS;
                ++n_slot)
    {
        if (are_made)
        {
            const std::wstring texture_name = in_importer.get_shared_texture_name(in_request.generation,
                                                                                  n_slot);

            are_made = make_texture(description,
                                    texture_name,
                                    n_slot);
        }
    }

    if (are_made == false)
    {
        *out_error_ptr = "a shared texture cannot be made";

        goto end;
    }

    m_generation = in_request.generation;
    result       = true;

end:
    if (result == false)
    {
        release_images();
    }

    return result;
}

bool Headset::D3D12::D3D12SharedImages::make_fence(const std::wstring& in_name)
{
    HRESULT hresult = m_device_ptr->CreateFence(0, /* InitialValue */
                                                D3D12_FENCE_FLAG_SHARED,
                                                IID_PPV_ARGS(&m_fence_ptr) );

    if (SUCCEEDED(hresult) )
    {
        hresult = m_device_ptr->CreateSharedHandle(m_fence_ptr.Get(),
                                                   nullptr, /* pAttributes */
                                                   GENERIC_ALL,
                                                   in_name.c_str(),
                                                  &m_fence_handle);
    }

    return SUCCEEDED(hresult);
}

bool Headset::D3D12::D3D12SharedImages::make_texture(const D3D12_RESOURCE_DESC& in_description,
                                                     const std::wstring&        in_name,
                                                     const uint32_t&            in_slot)
{
    D3D12_HEAP_PROPERTIES heap = {};

    heap.Type = D3D12_HEAP_TYPE_DEFAULT;

    HRESULT hresult = m_device_ptr->CreateCommittedResource(&heap,
                                                             D3D12_HEAP_FLAG_SHARED,
                                                            &in_description,
                                                             D3D12_RESOURCE_STATE_COMMON,
                                                             nullptr, /* pOptimizedClearValue */
                                                             IID_PPV_ARGS(&m_texture_ptr_array.at(in_slot) ));

    if (SUCCEEDED(hresult) )
    {
        hresult = m_device_ptr->CreateSharedHandle(m_texture_ptr_array.at(in_slot).Get(),
                                                   nullptr, /* pAttributes */
                                                   GENERIC_ALL,
                                                   in_name.c_str(),
                                                  &m_texture_handle_array.at(in_slot) );
    }

    return SUCCEEDED(hresult);
}

void Headset::D3D12::D3D12SharedImages::release_images()
{
    for (uint32_t n_slot = 0;
                  n_slot < Stereo::Transport::FrameChannel::N_SLOTS;
                ++n_slot)
    {
        m_texture_ptr_array.at(n_slot).Reset();

        if (m_texture_handle_array.at(n_slot) != nullptr)
        {
            ::CloseHandle(m_texture_handle_array.at(n_slot) );

            m_texture_handle_array.at(n_slot) = nullptr;
        }
    }

    m_fence_ptr.Reset();

    if (m_fence_handle != nullptr)
    {
        ::CloseHandle(m_fence_handle);

        m_fence_handle = nullptr;
    }

    m_generation = 0;
}

bool Headset::D3D12::D3D12SharedImages::serve_request(Stereo::Transport::IFrameImporter* inout_importer_ptr,
                                                      std::string*                       out_error_ptr)
{
    Stereo::Transport::SharedImagesRequest request;
    bool                                   result = true;

    const bool is_asked = inout_importer_ptr->get_shared_images_request(&request);

    if (is_asked                                  &&
        request.generation != m_served_generation)
    {
        m_served_generation = request.generation;

        result = make(*inout_importer_ptr,
                      request,
                      out_error_ptr);

        if (result)
        {
            const D3D12_RESOURCE_DESC            description  = m_texture_ptr_array.at(0)->GetDesc();
            const D3D12_RESOURCE_ALLOCATION_INFO allocation   = m_device_ptr->GetResourceAllocationInfo(0, /* visibleMask      */
                                                                                                        1, /* numResourceDescs */
                                                                                                       &description);
            const LUID                           adapter_luid = m_device_ptr->GetAdapterLuid();
            Stereo::Transport::SharedImagesOffer offer;

            static_assert(sizeof(adapter_luid) == sizeof(offer.adapter_luid),
                          "A LUID is 8 bytes");

            ::memcpy(&offer.adapter_luid,
                     &adapter_luid,
                     sizeof(adapter_luid) );

            offer.generation      = m_generation;
            offer.n_texture_bytes = allocation.SizeInBytes;

            inout_importer_ptr->set_shared_images_offer(offer);
        }
    }

    return result;
}

bool Headset::D3D12::D3D12SharedImages::wait_for_image(const Stereo::Transport::FrameInfo& in_info)
{
    constexpr uint32_t TIMEOUT_N_MILLISECONDS = 500;

    bool result = false;

    if (get_texture_ptr(in_info) != nullptr)
    {
        result = (m_fence_ptr->GetCompletedValue() >= in_info.shared_value);

        if (result == false)
        {
            const HRESULT hresult = m_fence_ptr->SetEventOnCompletion(in_info.shared_value,
                                                                      m_event);

            if (SUCCEEDED(hresult) )
            {
                ::WaitForSingleObject(m_event,
                                      TIMEOUT_N_MILLISECONDS);

                /* An event of a wait that timed out can still fire later, so the value is what says whether the card is there. */
                result = (m_fence_ptr->GetCompletedValue() >= in_info.shared_value);
            }
        }
    }

    return result;
}

bool Headset::D3D12::D3D12SharedImages::wait_for_image_on_queue(ID3D12CommandQueue*                 in_queue_ptr,
                                                                const Stereo::Transport::FrameInfo& in_info) const
{
    bool result = false;

    if (get_texture_ptr(in_info) != nullptr)
    {
        const HRESULT hresult = in_queue_ptr->Wait(m_fence_ptr.Get(),
                                                   in_info.shared_value);

        result = SUCCEEDED(hresult);
    }

    return result;
}
