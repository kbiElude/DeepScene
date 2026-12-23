/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "d3d8_host_memory_exporter.h"

#include "common/vtable.h"
#include "interception/hooks/D3D8/types.h"

Stereo::ConverterDLL::D3D8HostMemoryExporter::D3D8HostMemoryExporter(Stereo::Transport::FrameChannel*     inout_channel_ptr,
                                                                     const Analysis::Recipe::FramePacing& in_frame_pacing)
    :ThreadedHostMemoryExporterBase(inout_channel_ptr,
                                    in_frame_pacing)
{
    /* Stub */
}

Stereo::ConverterDLL::D3D8HostMemoryExporter::~D3D8HostMemoryExporter()
{
    stop_threads();

    for (auto& set : m_staging_set_array)
    {
        for (auto& staging : set.staging_array)
        {
            unlock_staging (&staging);
            release_staging(&staging);
        }
    }
}

bool Stereo::ConverterDLL::D3D8HostMemoryExporter::ensure_staging(void*                                             in_device_ptr,
                                                                  const Interception::Hooks::D3D8::D3DSURFACE_DESC& in_description,
                                                                  Staging*                                          inout_staging_ptr)
{
    bool         result        = false;
    void** const device_vtable = APIInterceptor::get_vtable_ptr(in_device_ptr);

    if (inout_staging_ptr->surface_ptr        != nullptr               &&
        inout_staging_ptr->description.Width  == in_description.Width  &&
        inout_staging_ptr->description.Height == in_description.Height &&
        inout_staging_ptr->description.Format == in_description.Format)
    {
        result = true;

        goto end;
    }

    unlock_staging (inout_staging_ptr);
    release_staging(inout_staging_ptr);

    /* The surface may not be lockable, but a system-memory copy of it always is. */
    if (SUCCEEDED(APIInterceptor::get_method_ptr<Interception::Hooks::D3D8::PFN_IDIRECT3DDEVICE8_CREATEIMAGESURFACE>(device_vtable,
                                                                                                                     Interception::Hooks::D3D8::VTABLE_INDEX_IDIRECT3DDEVICE8_CREATEIMAGESURFACE)(static_cast<Interception::Hooks::D3D8::IDirect3DDevice8*>(in_device_ptr),
                                                                                                                                                                                                  in_description.Width,
                                                                                                                                                                                                  in_description.Height,
                                                                                                                                                                                                  in_description.Format,
                                                                                                                                                                                                 &inout_staging_ptr->surface_ptr) ))
    {
        inout_staging_ptr->description = in_description;
        result                         = true;
    }

end:
    return result;
}

bool Stereo::ConverterDLL::D3D8HostMemoryExporter::lock_images(const uint32_t&  in_n_set,
                                                               LockedEyeImages* out_images_ptr)
{
    bool  result = true;
    auto& set    = m_staging_set_array.at(in_n_set);

    for (uint32_t n_eye = 0;
                  n_eye < set.n_eyes && result;
                ++n_eye)
    {
        auto& image   = out_images_ptr->eye_array.at(n_eye);
        auto& staging = set.staging_array.at        (n_eye);

        image.format = staging.description.Format;
        image.height = staging.description.Height;
        image.width  = staging.description.Width;

        result = lock_staging(&staging,
                              &image.pixel_ptr,
                              &image.pitch);
    }

    out_images_ptr->n_eyes = set.n_eyes;

    return result;
}

bool Stereo::ConverterDLL::D3D8HostMemoryExporter::lock_staging(Staging*        inout_staging_ptr,
                                                                const uint8_t** out_bits_ptr_ptr,
                                                                uint32_t*       out_pitch_ptr)
{
    Interception::Hooks::D3D8::D3DLOCKED_RECT locked_rect = {};
    bool                                      result      = false;
    void** const                              vtable      = APIInterceptor::get_vtable_ptr(inout_staging_ptr->surface_ptr);

    if (SUCCEEDED(APIInterceptor::get_method_ptr<Interception::Hooks::D3D8::PFN_IDIRECT3DSURFACE8_LOCKRECT>(vtable,
                                                                                                            Interception::Hooks::D3D8::VTABLE_INDEX_IDIRECT3DSURFACE8_LOCKRECT)(inout_staging_ptr->surface_ptr,
                                                                                                                                                                               &locked_rect,
                                                                                                                                                                                nullptr,
                                                                                                                                                                                Interception::Hooks::D3D8::D3DLOCK_READONLY) ))
    {
        *out_bits_ptr_ptr            = static_cast<const uint8_t*>(locked_rect.pBits);
        *out_pitch_ptr               = static_cast<uint32_t>(locked_rect.Pitch);
        inout_staging_ptr->is_locked = true;
        result                       = true;
    }

    return result;
}

void Stereo::ConverterDLL::D3D8HostMemoryExporter::release_staging(Staging* inout_staging_ptr)
{
    if (inout_staging_ptr->surface_ptr != nullptr)
    {
        void** const vtable = APIInterceptor::get_vtable_ptr(inout_staging_ptr->surface_ptr);

        APIInterceptor::get_method_ptr<Interception::Hooks::D3D8::PFN_IDIRECT3DSURFACE8_RELEASE>(vtable,
                                                                                                 Interception::Hooks::D3D8::VTABLE_INDEX_IDIRECT3DSURFACE8_RELEASE)(inout_staging_ptr->surface_ptr);
    }

    *inout_staging_ptr = Staging();
}

bool Stereo::ConverterDLL::D3D8HostMemoryExporter::request_images(const Stereo::Transport::ExportSource& in_source,
                                                                  const uint32_t&                        in_n_set)
{
    Interception::Hooks::D3D8::IDirect3DSurface8*                  back_buffer_ptr   = nullptr;
    std::array<Interception::Hooks::D3D8::D3DSURFACE_DESC, N_EYES> description_array;
    uint32_t                                                       n_eyes            = (in_source.right_surface_ptr != nullptr) ? 2 : 1;
    bool                                                           result            = false;
    auto&                                                          set               = m_staging_set_array.at(in_n_set);
    std::array<void*, N_EYES>                                      surface_ptr_array = {in_source.left_surface_ptr, in_source.right_surface_ptr};
    void** const                                                   device_vtable     = APIInterceptor::get_vtable_ptr(in_source.api_device_ptr);

    const auto copy_rects_func      = APIInterceptor::get_method_ptr<Interception::Hooks::D3D8::PFN_IDIRECT3DDEVICE8_COPYRECTS>    (device_vtable,
                                                                                                                                    Interception::Hooks::D3D8::VTABLE_INDEX_IDIRECT3DDEVICE8_COPYRECTS);
    const auto get_back_buffer_func = APIInterceptor::get_method_ptr<Interception::Hooks::D3D8::PFN_IDIRECT3DDEVICE8_GETBACKBUFFER>(device_vtable,
                                                                                                                                    Interception::Hooks::D3D8::VTABLE_INDEX_IDIRECT3DDEVICE8_GETBACKBUFFER);

    if (surface_ptr_array.at(0) == nullptr)
    {
        if (FAILED(get_back_buffer_func(static_cast<Interception::Hooks::D3D8::IDirect3DDevice8*>(in_source.api_device_ptr),
                                        0, /* BackBuffer */
                                        Interception::Hooks::D3D8::D3DBACKBUFFER_TYPE_MONO,
                                       &back_buffer_ptr) ))
        {
            goto end;
        }

        surface_ptr_array.at(0) = back_buffer_ptr;
    }

    /* Reads the size and format of each eye and makes sure each eye has a surface in system memory. The surface this set held for the previous
     * frame is reused if the size and format are the same.
     */
    for (uint32_t n_eye = 0;
                  n_eye < n_eyes;
                ++n_eye)
    {
        void** const surface_vtable = APIInterceptor::get_vtable_ptr(surface_ptr_array.at(n_eye) );

        if (FAILED(APIInterceptor::get_method_ptr<Interception::Hooks::D3D8::PFN_IDIRECT3DSURFACE8_GETDESC>(surface_vtable,
                                                                                                            Interception::Hooks::D3D8::VTABLE_INDEX_IDIRECT3DSURFACE8_GETDESC)(static_cast<Interception::Hooks::D3D8::IDirect3DSurface8*>(surface_ptr_array.at(n_eye) ),
                                                                                                                                                                              &description_array.at(n_eye) ) ))
        {
            goto end;
        }

        if (ensure_staging(in_source.api_device_ptr,
                           description_array.at(n_eye),
                          &set.staging_array.at(n_eye) ) == false)
        {
            goto end;
        }
    }

    if (n_eyes == 2)
    {
        const auto& left_description  = description_array.at(0);
        const auto& right_description = description_array.at(1);

        if (left_description.Width  != right_description.Width ||
            left_description.Height != right_description.Height)
        {
            goto end;
        }
    }

    /* Both copies are requested before either is waited for, so that the GPU makes them one after the other with no CPU work in between. */
    for (uint32_t n_eye = 0;
                  n_eye < n_eyes;
                ++n_eye)
    {
        if (FAILED(copy_rects_func(static_cast<Interception::Hooks::D3D8::IDirect3DDevice8*> (in_source.api_device_ptr),
                                   static_cast<Interception::Hooks::D3D8::IDirect3DSurface8*>(surface_ptr_array.at(n_eye) ),
                                   nullptr,
                                   0,
                                   set.staging_array.at(n_eye).surface_ptr,
                                   nullptr) ))
        {
            goto end;
        }
    }

    set.n_eyes = n_eyes;
    result     = true;

end:
    if (back_buffer_ptr != nullptr)
    {
        void** const vtable = APIInterceptor::get_vtable_ptr(back_buffer_ptr);

        APIInterceptor::get_method_ptr<Interception::Hooks::D3D8::PFN_IDIRECT3DSURFACE8_RELEASE>(vtable,
                                                                                                 Interception::Hooks::D3D8::VTABLE_INDEX_IDIRECT3DSURFACE8_RELEASE)(back_buffer_ptr);
    }

    return result;
}

void Stereo::ConverterDLL::D3D8HostMemoryExporter::unlock_images(const uint32_t& in_n_set)
{
    for (auto& staging : m_staging_set_array.at(in_n_set).staging_array)
    {
        unlock_staging(&staging);
    }
}

void Stereo::ConverterDLL::D3D8HostMemoryExporter::unlock_staging(Staging* inout_staging_ptr)
{
    if (inout_staging_ptr->is_locked)
    {
        void** const vtable = APIInterceptor::get_vtable_ptr(inout_staging_ptr->surface_ptr);

        APIInterceptor::get_method_ptr<Interception::Hooks::D3D8::PFN_IDIRECT3DSURFACE8_UNLOCKRECT>(vtable,
                                                                                                    Interception::Hooks::D3D8::VTABLE_INDEX_IDIRECT3DSURFACE8_UNLOCKRECT)(inout_staging_ptr->surface_ptr);

        inout_staging_ptr->is_locked = false;
    }
}
