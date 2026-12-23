/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_host_memory_exporter.h"

#include "d3d_format_bgra8_converter.h"

Stereo::ConverterDLL::D3D9HostMemoryExporter::D3D9HostMemoryExporter(Stereo::Transport::FrameChannel*     inout_channel_ptr,
                                                                     const Analysis::Recipe::FramePacing& in_frame_pacing)
    :ThreadedHostMemoryExporterBase(inout_channel_ptr,
                                    in_frame_pacing),
     m_device_ptr                  (nullptr)
{
    /* Stub */
}

Stereo::ConverterDLL::D3D9HostMemoryExporter::~D3D9HostMemoryExporter()
{
    stop_threads();
}

bool Stereo::ConverterDLL::D3D9HostMemoryExporter::lock_images(const uint32_t&  in_n_set,
                                                               LockedEyeImages* out_images_ptr)
{
    auto&          readback_surface  = m_readback_surface_array.at(in_n_set);
    const auto&    description       = readback_surface.get_description();
    const uint32_t eye_width         = description.Width / N_EYES;
    const uint32_t format            = static_cast<uint32_t>(description.Format); /* a format that a back buffer can have is the same in Direct3D 8 */
    const uint32_t n_bytes_per_pixel = Replay::ReplayEngineDLL::D3DFormatBgra8Converter::get_bytes_per_pixel(format);
    uint32_t       pitch             = 0;
    const uint8_t* pixel_ptr         = nullptr;
    bool           result            = false;

    if (n_bytes_per_pixel != 0)
    {
        result = readback_surface.lock(&pixel_ptr,
                                       &pitch);
    }

    if (result)
    {
        for (uint32_t n_eye = 0;
                      n_eye < N_EYES;
                    ++n_eye)
        {
            auto& image = out_images_ptr->eye_array.at(n_eye);

            image.format    = format;
            image.height    = description.Height;
            image.pitch     = pitch;
            image.pixel_ptr = pixel_ptr + static_cast<size_t>(n_eye) * eye_width * n_bytes_per_pixel;
            image.width     = eye_width;
        }

        out_images_ptr->n_eyes = N_EYES;
    }

    return result;
}

bool Stereo::ConverterDLL::D3D9HostMemoryExporter::request_images(const Stereo::Transport::ExportSource& in_source,
                                                                  const uint32_t&                        in_n_set)
{
    auto* const device_ptr = static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*> (in_source.api_device_ptr);
    auto* const target_ptr = static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(in_source.left_surface_ptr);

    if (m_device_ptr != in_source.api_device_ptr)
    {
        m_device_ptr = in_source.api_device_ptr;
        m_functions  = D3D9DriverFunctions::load(device_ptr);
    }

    return m_readback_surface_array.at(in_n_set).request_copy(m_functions,
                                                              device_ptr,
                                                              target_ptr);
}

void Stereo::ConverterDLL::D3D9HostMemoryExporter::unlock_images(const uint32_t& in_n_set)
{
    m_readback_surface_array.at(in_n_set).unlock();
}
