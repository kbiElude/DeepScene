/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_I_DEPTH_READER_H
#define STEREO_REPLAY_ENGINEDLL_I_DEPTH_READER_H

#include "stereo/core/types.h"
#include <string>
#include <vector>

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* An executor that can read the depth of what was drawn. */
            class IDepthReader
            {
            public:
                virtual ~IDepthReader() = default;

                /* Reads the depth buffer (0 near, 1 far) as live playback measures it: a small copy of the picture where one can be made, else the whole of it.
                 * in_picture is where the scene is drawn; the OpenGL executor reads its whole window instead, as live playback does. Returns false if there is nothing
                 * to read. The error is set only if reading should have worked, and the replay then has to stop.
                 */
                virtual bool read_depth(const Stereo::Core::PixelRect& in_picture,
                                        std::vector<float>*            out_depth_f32_vec_ptr,
                                        std::string*                   out_error_ptr) = 0;
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_I_DEPTH_READER_H */
