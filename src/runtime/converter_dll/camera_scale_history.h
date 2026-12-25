/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_CAMERA_SCALE_HISTORY_H
#define STEREO_CONVERTERDLL_CAMERA_SCALE_HISTORY_H

#include "analysis/api_dump_analysis/types.h"
#include <vector>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The horizontal scales of the cameras of the last frames: the depth of a frame is known later than its draws, and has to meet the camera that it was drawn with. */
        class CameraScaleHistory
        {
        public:
            CameraScaleHistory();

            /* A draw of the frame being made. */
            void add_draw(const Analysis::APIDumpAnalysis::DrawProjection& in_projection);

            void end_frame();

            /* The scale of the frame that ended last, and of the one before that; 0 if there is none. */
            float get_last_x_scale       () const;
            float get_second_last_x_scale() const;

        private:
            std::vector<Analysis::APIDumpAnalysis::DrawProjection> m_draw_projection_vec; /* of the frame being made */
            float                                                  m_last_x_scale;
            float                                                  m_second_last_x_scale;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_CAMERA_SCALE_HISTORY_H */
