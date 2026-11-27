/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "shared_preview_images.h"
#include <dxgi.h>

Stereo::Presenter::SharedPreviewImages::SharedPreviewImages()
    :m_copy_fence_value(0),
     m_event           (nullptr),
     m_open_generation (0)
{
    /* Stub */
}

Stereo::Presenter::SharedPreviewImages::~SharedPreviewImages()
{
    if (m_event != nullptr)
    {
        ::CloseHandle(m_event);
    }
}

bool Stereo::Presenter::SharedPreviewImages::copy(const Stereo::Transport::FrameInfo& in_info,
                                                  ID3D11Texture2D*                    in_destination_ptr)
{
    constexpr uint32_t COPY_TIMEOUT_N_MILLISECONDS = 1000;

    HRESULT hresult = S_OK;
    bool    result  = false;

    /* The wait is made by the CPU, with a limit: a producer that ended before it signalled would leave a wait of the card without one. */
    if (m_images_ptr->wait_for_image(in_info) == false)
    {
        goto end;
    }

    if (open_images() == false)
    {
        goto end;
    }

    hresult = m_context_ptr->Wait(m_written_fence_ptr.Get(),
                                  in_info.shared_value);

    if (FAILED(hresult) )
    {
        goto end;
    }

    m_context_ptr->CopyResource(in_destination_ptr,
                                m_texture_ptr_array.at(in_info.slot).Get() );

    hresult = m_context_ptr->Signal(m_copy_fence_ptr.Get(),
                                    ++m_copy_fence_value);

    if (FAILED(hresult) )
    {
        goto end;
    }

    m_context_ptr->Flush();

    if (m_copy_fence_ptr->GetCompletedValue() < m_copy_fence_value)
    {
        hresult = m_copy_fence_ptr->SetEventOnCompletion(m_copy_fence_value,
                                                         m_event);

        if (FAILED(hresult) )
        {
            goto end;
        }

        ::WaitForSingleObject(m_event,
                              COPY_TIMEOUT_N_MILLISECONDS);
    }

    result = (m_copy_fence_ptr->GetCompletedValue() >= m_copy_fence_value);

end:
    return result;
}

std::unique_ptr<Stereo::Presenter::SharedPreviewImages> Stereo::Presenter::SharedPreviewImages::create_ptr(ID3D11Device*        in_device_ptr,
                                                                                                           ID3D11DeviceContext* in_context_ptr,
                                                                                                           std::string*         out_error_ptr)
{
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter_ptr;
    Microsoft::WRL::ComPtr<IDXGIDevice>  dxgi_device_ptr;
    HRESULT                              hresult = S_OK;
    bool                                 is_made = false;
    std::unique_ptr<SharedPreviewImages> result_ptr(new SharedPreviewImages() );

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

    result_ptr->m_images_ptr = Headset::D3D12::D3D12SharedImages::create_ptr(result_ptr->m_d3d12_device_ptr.Get(),
                                                                             out_error_ptr);

    if (result_ptr->m_images_ptr == nullptr)
    {
        goto end;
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

bool Stereo::Presenter::SharedPreviewImages::open_images()
{
    const uint32_t generation = m_images_ptr->get_generation();
    HRESULT        hresult    = S_OK;

    if (generation != m_open_generation)
    {
        m_open_generation = 0;

        hresult = m_device_ptr->OpenSharedFence(m_images_ptr->get_fence_handle(),
                                                IID_PPV_ARGS(&m_written_fence_ptr) );

        for (uint32_t n_slot = 0;
                      n_slot < Stereo::Transport::FrameChannel::N_SLOTS;
                    ++n_slot)
        {
            if (SUCCEEDED(hresult) )
            {
                hresult = m_device_ptr->OpenSharedResource1(m_images_ptr->get_texture_handle(n_slot),
                                                            IID_PPV_ARGS(&m_texture_ptr_array.at(n_slot) ));
            }
        }

        if (SUCCEEDED(hresult) )
        {
            m_open_generation = generation;
        }
    }

    return (m_open_generation != 0);
}

bool Stereo::Presenter::SharedPreviewImages::serve_request(Stereo::Transport::IFrameImporter* inout_importer_ptr,
                                                           std::string*                       out_error_ptr)
{
    return m_images_ptr->serve_request(inout_importer_ptr,
                                       out_error_ptr);
}
