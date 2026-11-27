/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "shared_preview_images.h"
#include <dxgi.h>
#include <string.h>

Stereo::Presenter::SharedPreviewImages::SharedPreviewImages()
    :m_adapter_luid    (0),
     m_copy_fence_value(0),
     m_event           (nullptr),
     m_fence_handle    (nullptr),
     m_generation      (0)
{
    /* Stub */
}

Stereo::Presenter::SharedPreviewImages::~SharedPreviewImages()
{
    release_images();

    if (m_event != nullptr)
    {
        ::CloseHandle(m_event);
    }
}

bool Stereo::Presenter::SharedPreviewImages::copy(const Stereo::Transport::FrameInfo& in_info,
                                                  ID3D11Texture2D*                    in_destination_ptr)
{
    constexpr uint32_t COPY_TIMEOUT_N_MILLISECONDS    = 1000;
    constexpr uint32_t WRITTEN_TIMEOUT_N_MILLISECONDS = 500;

    bool result = false;

    if (m_generation          == 0                            ||
        in_info.shared_generation != m_generation             ||
        in_info.slot          >= Stereo::Transport::N_CHANNEL_SLOTS)
    {
        goto end;
    }

    {
        /* The wait is made by the CPU, with a limit: a producer that ended before it signalled would leave a wait of the card without one. */
        const bool is_written = wait_for_fence(m_written_fence_ptr.Get(),
                                               in_info.shared_value,
                                               WRITTEN_TIMEOUT_N_MILLISECONDS);

        if (is_written == false)
        {
            goto end;
        }
    }

    if (FAILED(m_context_ptr->Wait(m_written_fence_ptr.Get(),
                                   in_info.shared_value) ))
    {
        goto end;
    }

    m_context_ptr->CopyResource(in_destination_ptr,
                                m_slot_array.at(in_info.slot).texture_ptr.Get() );

    if (FAILED(m_context_ptr->Signal(m_copy_fence_ptr.Get(),
                                     ++m_copy_fence_value) ))
    {
        goto end;
    }

    m_context_ptr->Flush();

    result = wait_for_fence(m_copy_fence_ptr.Get(),
                            m_copy_fence_value,
                            COPY_TIMEOUT_N_MILLISECONDS);

end:
    return result;
}

std::unique_ptr<Stereo::Presenter::SharedPreviewImages> Stereo::Presenter::SharedPreviewImages::create_ptr(ID3D11Device*        in_device_ptr,
                                                                                                           ID3D11DeviceContext* in_context_ptr,
                                                                                                           std::string*         out_error_ptr)
{
    std::unique_ptr<SharedPreviewImages> result_ptr(new SharedPreviewImages() );
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter_ptr;
    Microsoft::WRL::ComPtr<IDXGIDevice>  dxgi_device_ptr;
    HRESULT                              hresult = S_OK;
    bool                                 is_made = false;

    hresult = in_device_ptr->QueryInterface(IID_PPV_ARGS(&result_ptr->m_device_ptr) );

    if (FAILED(hresult) )
    {
        *out_error_ptr = "the window's Direct3D 11 device has no fences";

        goto end;
    }

    hresult = in_context_ptr->QueryInterface(IID_PPV_ARGS(&result_ptr->m_context_ptr) );

    if (FAILED(hresult) )
    {
        *out_error_ptr = "the window's Direct3D 11 context has no fences";

        goto end;
    }

    hresult = in_device_ptr->QueryInterface(IID_PPV_ARGS(&dxgi_device_ptr) );

    if (FAILED(hresult) )
    {
        *out_error_ptr = "the graphics card of the window cannot be found";

        goto end;
    }

    hresult = dxgi_device_ptr->GetAdapter(&adapter_ptr);

    if (FAILED(hresult) )
    {
        *out_error_ptr = "the graphics card of the window cannot be found";

        goto end;
    }

    hresult = ::D3D12CreateDevice(adapter_ptr.Get(),
                                  D3D_FEATURE_LEVEL_11_0,
                                  IID_PPV_ARGS(&result_ptr->m_d3d12_device_ptr) );

    if (FAILED(hresult) )
    {
        *out_error_ptr = "a Direct3D 12 device cannot be made on the window's graphics card";

        goto end;
    }

    hresult = result_ptr->m_device_ptr->CreateFence(0, /* InitialValue */
                                                    D3D11_FENCE_FLAG_NONE,
                                                    IID_PPV_ARGS(&result_ptr->m_copy_fence_ptr) );

    if (FAILED(hresult) )
    {
        *out_error_ptr = "a fence cannot be made";

        goto end;
    }

    {
        const LUID adapter_luid = result_ptr->m_d3d12_device_ptr->GetAdapterLuid();

        static_assert(sizeof(adapter_luid) == sizeof(result_ptr->m_adapter_luid),
                      "A LUID is 8 bytes");

        ::memcpy(&result_ptr->m_adapter_luid,
                 &adapter_luid,
                 sizeof(adapter_luid) );
    }

    result_ptr->m_event = ::CreateEventW(nullptr,
                                         FALSE, /* bManualReset  */
                                         FALSE, /* bInitialState */
                                         nullptr);

    if (result_ptr->m_event == nullptr)
    {
        *out_error_ptr = "an event cannot be made";

        goto end;
    }

    is_made = true;

end:
    if (is_made == false)
    {
        result_ptr.reset();
    }

    return result_ptr;
}

bool Stereo::Presenter::SharedPreviewImages::make(const Stereo::Transport::IFrameImporter&      in_importer,
                                                  const Stereo::Transport::SharedImagesRequest& in_request,
                                                  Stereo::Transport::SharedImagesOffer*         out_offer_ptr,
                                                  std::string*                                  out_error_ptr)
{
    D3D12_HEAP_PROPERTIES heap        = {};
    D3D12_RESOURCE_DESC   description = {};
    bool                  result      = false;
    bool                  are_made    = false;

    release_images();

    heap.Type = D3D12_HEAP_TYPE_DEFAULT;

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
                  n_slot < Stereo::Transport::N_CHANNEL_SLOTS;
                ++n_slot)
    {
        if (are_made)
        {
            const std::wstring texture_name = in_importer.get_shared_texture_name(in_request.generation,
                                                                                  n_slot);

            are_made = make_texture(description,
                                    heap,
                                    texture_name,
                                   &m_slot_array.at(n_slot) );
        }
    }

    if (are_made == false)
    {
        *out_error_ptr = "a shared texture cannot be made";

        goto end;
    }

    {
        const D3D12_RESOURCE_ALLOCATION_INFO allocation = m_d3d12_device_ptr->GetResourceAllocationInfo(0, /* visibleMask      */
                                                                                                        1, /* numResourceDescs */
                                                                                                       &description);

        m_generation = in_request.generation;

        out_offer_ptr->adapter_luid    = m_adapter_luid;
        out_offer_ptr->generation      = in_request.generation;
        out_offer_ptr->n_texture_bytes = allocation.SizeInBytes;
    }

    result = true;

end:
    if (result == false)
    {
        release_images();
    }

    return result;
}

bool Stereo::Presenter::SharedPreviewImages::make_fence(const std::wstring& in_name)
{
    HRESULT hresult = m_d3d12_device_ptr->CreateFence(0, /* InitialValue */
                                                      D3D12_FENCE_FLAG_SHARED,
                                                      IID_PPV_ARGS(&m_written_d3d12_fence_ptr) );

    if (SUCCEEDED(hresult) )
    {
        hresult = m_d3d12_device_ptr->CreateSharedHandle(m_written_d3d12_fence_ptr.Get(),
                                                         nullptr, /* pAttributes */
                                                         GENERIC_ALL,
                                                         in_name.c_str(),
                                                        &m_fence_handle);
    }

    if (SUCCEEDED(hresult) )
    {
        hresult = m_device_ptr->OpenSharedFence(m_fence_handle,
                                                IID_PPV_ARGS(&m_written_fence_ptr) );
    }

    return SUCCEEDED(hresult);
}

bool Stereo::Presenter::SharedPreviewImages::make_texture(const D3D12_RESOURCE_DESC&   in_description,
                                                          const D3D12_HEAP_PROPERTIES& in_heap,
                                                          const std::wstring&          in_name,
                                                          SharedPreviewSlot*           out_slot_ptr)
{
    HRESULT hresult = m_d3d12_device_ptr->CreateCommittedResource(&in_heap,
                                                                   D3D12_HEAP_FLAG_SHARED,
                                                                  &in_description,
                                                                   D3D12_RESOURCE_STATE_COMMON,
                                                                   nullptr, /* pOptimizedClearValue */
                                                                   IID_PPV_ARGS(&out_slot_ptr->resource_ptr) );

    if (SUCCEEDED(hresult) )
    {
        hresult = m_d3d12_device_ptr->CreateSharedHandle(out_slot_ptr->resource_ptr.Get(),
                                                         nullptr, /* pAttributes */
                                                         GENERIC_ALL,
                                                         in_name.c_str(),
                                                        &out_slot_ptr->handle);
    }

    if (SUCCEEDED(hresult) )
    {
        hresult = m_device_ptr->OpenSharedResource1(out_slot_ptr->handle,
                                                    IID_PPV_ARGS(&out_slot_ptr->texture_ptr) );
    }

    return SUCCEEDED(hresult);
}

void Stereo::Presenter::SharedPreviewImages::release_images()
{
    for (SharedPreviewSlot& slot : m_slot_array)
    {
        slot.texture_ptr.Reset ();
        slot.resource_ptr.Reset();

        if (slot.handle != nullptr)
        {
            ::CloseHandle(slot.handle);

            slot.handle = nullptr;
        }
    }

    m_written_fence_ptr.Reset      ();
    m_written_d3d12_fence_ptr.Reset();

    if (m_fence_handle != nullptr)
    {
        ::CloseHandle(m_fence_handle);

        m_fence_handle = nullptr;
    }

    m_generation = 0;
}

bool Stereo::Presenter::SharedPreviewImages::wait_for_fence(ID3D11Fence*    in_fence_ptr,
                                                            const uint64_t& in_value,
                                                            const uint32_t& in_timeout_n_milliseconds) const
{
    bool result = (in_fence_ptr->GetCompletedValue() >= in_value);

    if (result == false)
    {
        if (SUCCEEDED(in_fence_ptr->SetEventOnCompletion(in_value,
                                                         m_event) ))
        {
            ::WaitForSingleObject(m_event,
                                  in_timeout_n_milliseconds);

            /* An event of a wait that timed out can still fire later, so the value is what says whether the card is there. */
            result = (in_fence_ptr->GetCompletedValue() >= in_value);
        }
    }

    return result;
}
