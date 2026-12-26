/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_scene_depth_reader.h"

#include "stereo/core/depth_range_measurer.h"

constexpr uint32_t Stereo::ConverterDLL::D3D9SceneDepthReader::DEPTH_LAG;

Stereo::ConverterDLL::D3D9SceneDepthReader::D3D9SceneDepthReader(const bool&  in_is_measuring,
                                                                 const float& in_near_fraction)
    :m_measurer(in_is_measuring,
                in_near_fraction)
{
    /* Stub */
}

bool Stereo::ConverterDLL::D3D9SceneDepthReader::end_frame(std::string* out_error_ptr)
{
    Stereo::Core::PendingDepthRead read;
    bool                           result = true;

    bool is_popped = m_measurer.pop_pending(true, /* in_only_older_frames */
                                           &read);

    while (is_popped)
    {
        auto& slot = m_slot_vec.at(read.slot);

        result = slot.sampler_ptr->read(&m_depth_f32_vec,
                                         out_error_ptr);

        if (result)
        {
            m_measurer.add_result(read,
                                  m_depth_f32_vec.data(),
                                  m_depth_f32_vec.size() );
        }

        slot.is_used = false;
        is_popped    = false;

        if (result)
        {
            is_popped = m_measurer.pop_pending(true, /* in_only_older_frames */
                                              &read);
        }
    }

    m_measurer.end_frame(DEPTH_LAG);

    return result;
}

bool Stereo::ConverterDLL::D3D9SceneDepthReader::end_pass(Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                                                          Interception::Hooks::D3D9::IDirect3DTexture9* in_depth_texture_ptr,
                                                          const uint32_t&                               in_texture_width,
                                                          const uint32_t&                               in_texture_height,
                                                          const bool&                                   in_is_depth_unwritten,
                                                          std::string*                                  out_error_ptr)
{
    const bool is_to_be_read = m_measurer.end_pass();
    bool       result        = true;

    if (is_to_be_read)
    {
        if (in_depth_texture_ptr == nullptr)
        {
            *out_error_ptr = "The application draws its scene without a depth buffer, so its depth cannot be measured";
            result         = false;
        }
        else
        {
            const uint32_t n_slot = find_free_slot();
            auto&          slot   = m_slot_vec.at(n_slot);

            result = slot.sampler_ptr->sample(in_device_ptr,
                                              in_depth_texture_ptr,
                                              in_texture_width,
                                              in_texture_height,
                                              m_picture,
                                              out_error_ptr);

            if (result)
            {
                slot.is_used = true;

                m_measurer.add_pending(n_slot,
                                       in_is_depth_unwritten);
            }
        }
    }

    return result;
}

uint32_t Stereo::ConverterDLL::D3D9SceneDepthReader::find_free_slot()
{
    uint32_t result = 0;

    while (result < m_slot_vec.size() &&
           m_slot_vec.at(result).is_used)
    {
        ++result;
    }

    if (result == m_slot_vec.size() )
    {
        Slot slot;

        slot.sampler_ptr.reset(new Stereo::D3D9::D3D9DepthSampler() );

        m_slot_vec.push_back(std::move(slot) );
    }

    return result;
}

bool Stereo::ConverterDLL::D3D9SceneDepthReader::needs_projection() const
{
    return m_measurer.needs_projection();
}

void Stereo::ConverterDLL::D3D9SceneDepthReader::on_scene_draw(const Analysis::APIDumpAnalysis::DrawProjection& in_projection,
                                                               const Stereo::Core::PixelRect&                   in_picture)
{
    const auto projection_f32mat = Stereo::Core::DepthRangeMeasurer::make_opengl_projection(in_projection.x_scale,
                                                                                            in_projection.z_scale,
                                                                                            in_projection.z_shift);

    m_picture = in_picture;

    m_measurer.on_affected_draw(projection_f32mat);
}

void Stereo::ConverterDLL::D3D9SceneDepthReader::release()
{
    m_measurer.forget_pending();
    m_slot_vec.clear         ();
}

bool Stereo::ConverterDLL::D3D9SceneDepthReader::take_frame_depth(Stereo::Core::DepthRange* out_depth_range_ptr,
                                                                  float*                    out_projection_x_scale_ptr)
{
    return m_measurer.take_ready(out_depth_range_ptr,
                                 out_projection_x_scale_ptr);
}
