/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The enums and the plain data types of the converter.
 */
#ifndef CONVERTERDLL_TYPES_H
#define CONVERTERDLL_TYPES_H

#include "stereo/core/depth_range_measurer.h"
#include "stereo/core/types.h"
#include <array>
#include <stdint.h>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The eye image (frame) and the rectangle of it that the application renders to (picture). The rest is black bars. */
        struct EyeLayout
        {
            uint32_t                frame_height = 0;
            uint32_t                frame_width  = 0;
            Stereo::Core::PixelRect picture;
        };

        /* What a renderer knows about the last frame, for placing the eyes. */
        struct EyeFrameReport
        {
            uint32_t                 depth_lag          = 0;     /* the frames that the depth lags behind its scene          */
            Stereo::Core::DepthRange depth_range;
            bool                     has_depth          = false;
            float                    projection_x_scale = 0.0f;  /* of the camera that the depth was measured with           */
            uint64_t                 scene_key          = 0;     /* the same for all frames if the renderer knows no scenes */
        };

        struct EyeRendererStatistics
        {
            uint32_t n_eye_textures = 0; /* textures that exist once for each eye  */
            uint64_t n_failed_draws = 0; /* that the device refused                */
            uint64_t n_scene_draws  = 0; /* made for each eye                      */
            uint64_t n_single_draws = 0; /* made once, because the eyes share them */
        };

        /* The image of one eye, in memory that the processor can read while its surface is locked. */
        struct LockedEyeImage
        {
            uint32_t       format    = 0; /* of Direct3D 8 (see D3DFormatBgra8Converter) */
            uint32_t       height    = 0;
            uint32_t       pitch     = 0; /* the bytes from one row to the next          */
            const uint8_t* pixel_ptr = nullptr;
            uint32_t       width     = 0;
        };

        /* The images of a frame. Follows LockedEyeImage, which it depends on. */
        struct LockedEyeImages
        {
            std::array<LockedEyeImage, 2> eye_array;
            uint32_t                      n_eyes    = 0; /* 1: only the left image is there */
        };

        /* Where the vertices of a draw are stored. */
        enum class DrawKind
        {
            STRIDED,           /* in arrays of the application, which a structure points to
 */
            VERTEX_BUFFER,     /* in a vertex buffer: they are read into the memory of the renderer, and from then on they are in memory
 */
            VERTICES_IN_MEMORY /* in one block of the memory of the application
 */
        };
    }
}

#endif /* CONVERTERDLL_TYPES_H */
