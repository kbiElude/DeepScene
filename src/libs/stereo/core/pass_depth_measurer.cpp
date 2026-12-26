/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/pass_depth_measurer.h"
#include "analysis/api_dump_analysis/draw_measurer.h"
#include <limits>

/* Where a projection matrix (column-major, as OpenGL has it) keeps what the depth of a draw is measured with. */
constexpr size_t PROJECTION_X_SCALE_INDEX = 0;
constexpr size_t PROJECTION_Z_SCALE_INDEX = 10;
constexpr size_t PROJECTION_Z_SHIFT_INDEX = 14;

Stereo::Core::PassDepthMeasurer::PassDepthMeasurer(const bool&  in_is_measuring,
                                                   const float& in_near_fraction)
    :m_has_perspective_draws(false),

     m_is_measuring         (in_is_measuring),
     m_measurer             (true /* in_allow_avx2 */),
     m_near_fraction        (in_near_fraction),
     m_projection_f32mat    ()
{
    /* Stub */
}

void Stereo::Core::PassDepthMeasurer::add_pending(const uint32_t& in_slot,
                                                  const bool&     in_is_depth_unwritten)
{
    m_ledger.add_pending(in_slot,
                         m_projection_f32mat.at(PROJECTION_X_SCALE_INDEX),
                         m_projection_f32mat.at(PROJECTION_Z_SCALE_INDEX),
                         m_projection_f32mat.at(PROJECTION_Z_SHIFT_INDEX),
                         in_is_depth_unwritten);
}

void Stereo::Core::PassDepthMeasurer::add_result(const PendingDepthRead& in_read,
                                                 const float*            in_depth_ptr,
                                                 const size_t&           in_n_depths)
{
    const auto range = measure(in_depth_ptr,
                               in_n_depths,
                               in_read.z_scale,
                               in_read.z_shift,
                               in_read.is_depth_unwritten);

    if (range.has_depth)
    {
        m_ledger.add_result(in_read,
                            range);
    }
}

void Stereo::Core::PassDepthMeasurer::add_result_now(const float*  in_depth_ptr,
                                                     const size_t& in_n_depths,
                                                     const bool&   in_is_depth_unwritten)
{
    const auto range = measure(in_depth_ptr,
                               in_n_depths,
                               m_projection_f32mat.at(PROJECTION_Z_SCALE_INDEX),
                               m_projection_f32mat.at(PROJECTION_Z_SHIFT_INDEX),
                               in_is_depth_unwritten);

    if (range.has_depth)
    {
        m_ledger.add_result_now(range,
                                m_projection_f32mat.at(PROJECTION_X_SCALE_INDEX) );
    }
}

void Stereo::Core::PassDepthMeasurer::end_frame(const uint32_t& in_lag)
{
    m_ledger.end_frame(in_lag);
}

bool Stereo::Core::PassDepthMeasurer::end_pass()
{
    const bool result = m_has_perspective_draws;

    m_has_perspective_draws = false;


    return result;
}

void Stereo::Core::PassDepthMeasurer::forget_pending()
{
    m_ledger.forget_pending();
}


bool Stereo::Core::PassDepthMeasurer::needs_projection() const
{
    return (m_is_measuring          == true &&
            m_has_perspective_draws == false);
}

void Stereo::Core::PassDepthMeasurer::on_affected_draw(const std::array<float, 16>& in_projection_f32mat)
{
    if (needs_projection() )
    {
        m_projection_f32mat = in_projection_f32mat;

        /* A projection that is not perspective carries no depth information. */
        m_has_perspective_draws = Analysis::APIDumpAnalysis::DrawMeasurer::is_perspective_projection(m_projection_f32mat);
    }
}

bool Stereo::Core::PassDepthMeasurer::pop_pending(const bool&       in_only_older_frames,
                                                  PendingDepthRead* out_read_ptr)
{
    return m_ledger.pop_pending(in_only_older_frames,
                                out_read_ptr);
}

bool Stereo::Core::PassDepthMeasurer::take_ready(DepthRange* out_range_ptr,
                                                 float*      out_x_scale_ptr)
{
    return m_ledger.take_ready(out_range_ptr,
                               out_x_scale_ptr);
}

Stereo::Core::DepthRange Stereo::Core::PassDepthMeasurer::measure(const float*  in_depth_ptr,
                                                                  const size_t& in_n_depths,
                                                                  const float&  in_z_scale,
                                                                  const float&  in_z_shift,
                                                                  const bool&   in_is_depth_unwritten)
{
    /* A depth array larger than N_DEPTHS_LOOKED_AT_WHOLE is a whole depth buffer (the small copy could not be made), so every fourth pixel is measured. The small copy is measured at every pixel. */
    constexpr size_t N_DEPTHS_LOOKED_AT_WHOLE = 100000;
    constexpr size_t N_PIXELS_BETWEEN_SAMPLES = 4;

    const size_t step = (in_n_depths > N_DEPTHS_LOOKED_AT_WHOLE) ? N_PIXELS_BETWEEN_SAMPLES
                                                                 : 1;

    DepthRange result = m_measurer.measure(in_depth_ptr,
                                           in_n_depths,
                                           step,
                                           in_z_scale,
                                           in_z_shift,
                                           m_near_fraction,
                                           in_is_depth_unwritten); /* in_is_small_share_enough */

    if (in_is_depth_unwritten)
    {
        result.far_depth          = std::numeric_limits<float>::infinity();
        result.is_depth_unwritten = true;
    }

    return result;
}
