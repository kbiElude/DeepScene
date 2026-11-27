/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "preview_sink.h"
#include <d3d11.h>
#include <string.h>

Stereo::Presenter::PreviewSink::PreviewSink(ID3D11Device*          in_device_ptr,
                                            ID3D11DeviceContext*   in_context_ptr,
                                            const SizeChangedFunc& in_size_changed_func)
    :m_context_ptr      (in_context_ptr),
     m_device_ptr       (in_device_ptr),
     m_height           (0),
     m_kind             (Stereo::Transport::TransportKind::NONE),
     m_last_frame_index (UINT64_MAX),
     m_shared_images_ptr(nullptr),
     m_size_changed_func(in_size_changed_func),
     m_texture_ptr      (nullptr),
     m_view_ptr         (nullptr),
     m_width            (0)
{
    /* Stub */
}

Stereo::Presenter::PreviewSink::~PreviewSink()
{
    release_texture();
}

void Stereo::Presenter::PreviewSink::ensure_texture(const Stereo::Transport::FrameInfo& in_info)
{
    if (in_info.width  != m_width  ||
        in_info.height != m_height ||
        in_info.kind   != m_kind)
    {
        const bool           is_new_size = (in_info.width  != m_width ||
                                            in_info.height != m_height);
        const bool           is_shared   = (in_info.kind == Stereo::Transport::TransportKind::SHARED_TEXTURE);
        D3D11_TEXTURE2D_DESC description = {};

        release_texture();

        description.ArraySize        = 1;
        description.BindFlags        = D3D11_BIND_SHADER_RESOURCE;
        description.CPUAccessFlags   = (is_shared) ? 0
                                                   : D3D11_CPU_ACCESS_WRITE;
        description.Format           = (is_shared) ? DXGI_FORMAT_R8G8B8A8_UNORM
                                                   : DXGI_FORMAT_B8G8R8A8_UNORM;
        description.Height           = in_info.height;
        description.MipLevels        = 1;
        description.SampleDesc.Count = 1;
        description.Usage            = (is_shared) ? D3D11_USAGE_DEFAULT
                                                   : D3D11_USAGE_DYNAMIC;
        description.Width            = in_info.width;

        bool          is_created     = false;
        const HRESULT texture_result = m_device_ptr->CreateTexture2D(&description,
                                                                     nullptr,
                                                                    &m_texture_ptr);

        if (SUCCEEDED(texture_result) )
        {
            const HRESULT view_result = m_device_ptr->CreateShaderResourceView(m_texture_ptr,
                                                                               nullptr,
                                                                              &m_view_ptr);

            is_created = SUCCEEDED(view_result);
        }

        if (is_created)
        {
            m_height = in_info.height;
            m_kind   = in_info.kind;
            m_width  = in_info.width;

            if (is_new_size         &&
                m_size_changed_func)
            {
                m_size_changed_func(m_width,
                                    m_height);
            }
        }
        else
        {
            release_texture();
        }
    }
}

uint32_t Stereo::Presenter::PreviewSink::get_height() const

{
    return m_height;
}

ID3D11ShaderResourceView* Stereo::Presenter::PreviewSink::get_view_ptr() const
{
    return m_view_ptr;
}

uint32_t Stereo::Presenter::PreviewSink::get_width() const
{
    return m_width;
}

void Stereo::Presenter::PreviewSink::on_frame(const Stereo::Transport::ImportedFrame& in_frame)
{
    const Stereo::Transport::FrameInfo& info = in_frame.info;

    /* A frame that was already taken is not taken again. */
    if (info.frame_index != m_last_frame_index)
    {
        ensure_texture(info);

        if (m_texture_ptr != nullptr)
        {
            if (info.kind == Stereo::Transport::TransportKind::SHARED_TEXTURE)
            {
                if (m_shared_images_ptr != nullptr)
                {
                    m_shared_images_ptr->copy(info,
                                              m_texture_ptr);

                    /* A frame that cannot be copied is not tried again, since trying can wait for the graphics card. */
                    m_last_frame_index = info.frame_index;
                }
            }
            else
            {
                upload(in_frame);
            }
        }
    }
}

void Stereo::Presenter::PreviewSink::release_texture()
{
    if (m_view_ptr != nullptr)
    {
        m_view_ptr->Release();

        m_view_ptr = nullptr;
    }

    if (m_texture_ptr != nullptr)
    {
        m_texture_ptr->Release();

        m_texture_ptr = nullptr;
    }

    m_height = 0;
    m_kind   = Stereo::Transport::TransportKind::NONE;
    m_width  = 0;
}

void Stereo::Presenter::PreviewSink::set_shared_images(SharedPreviewImages* in_shared_images_ptr)
{
    m_shared_images_ptr = in_shared_images_ptr;
}

void Stereo::Presenter::PreviewSink::upload(const Stereo::Transport::ImportedFrame& in_frame)
{
    constexpr uint32_t BYTES_PER_PIXEL = 4;

    const Stereo::Transport::FrameInfo& info   = in_frame.info;
    D3D11_MAPPED_SUBRESOURCE            mapped = {};

    if (SUCCEEDED(m_context_ptr->Map(m_texture_ptr,
                                     0, /* subresource */
                                     D3D11_MAP_WRITE_DISCARD,
                                     0, /* flags */
                                    &mapped) ))
    {
        for (uint32_t n_row = 0;
                      n_row < info.height;
                    ++n_row)
        {
            ::memcpy(static_cast<uint8_t*>(mapped.pData) + static_cast<size_t>(n_row) * mapped.RowPitch,
                     in_frame.pixel_ptr                  + static_cast<size_t>(n_row) * info.pitch,
                     static_cast<size_t>(info.width) * BYTES_PER_PIXEL);
        }

        m_context_ptr->Unmap(m_texture_ptr,
                             0);

        m_last_frame_index = info.frame_index;
    }
}
