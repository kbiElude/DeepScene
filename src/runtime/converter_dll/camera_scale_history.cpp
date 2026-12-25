/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "camera_scale_history.h"

#include "analysis/api_dump_analysis/draw_measurer.h"

Stereo::ConverterDLL::CameraScaleHistory::CameraScaleHistory()
    :m_last_x_scale       (0.0f),
     m_second_last_x_scale(0.0f)
{
    /* Stub */
}

void Stereo::ConverterDLL::CameraScaleHistory::add_draw(const Analysis::APIDumpAnalysis::DrawProjection& in_projection)
{
    m_draw_projection_vec.push_back(in_projection);
}

void Stereo::ConverterDLL::CameraScaleHistory::end_frame()
{
    m_second_last_x_scale = m_last_x_scale;
    m_last_x_scale        = Analysis::APIDumpAnalysis::DrawMeasurer::get_median_x_scale(m_draw_projection_vec);

    m_draw_projection_vec.clear();
}

float Stereo::ConverterDLL::CameraScaleHistory::get_last_x_scale() const
{
    return m_last_x_scale;
}

float Stereo::ConverterDLL::CameraScaleHistory::get_second_last_x_scale() const
{
    return m_second_last_x_scale;
}
