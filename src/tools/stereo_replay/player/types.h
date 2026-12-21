/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Types of the player.
 */
#ifndef STEREO_REPLAY_PLAYER_TYPES_H
#define STEREO_REPLAY_PLAYER_TYPES_H

#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace Replay
    {
        namespace Player
        {
            /* The eyes the frames are rendered for, when a recipe is played. */
            enum class EyeMode
            {
                BOTH,
                LEFT,
                RIGHT
            };

            /* How the window shows the images of the two eyes (the eyes are rendered for both, see EyeMode). */
            enum class PreviewView
            {
                ABSOLUTE_DIFFERENCE, /* how much the eyes differ, grey and amplified */
                ANAGLYPH_COLOR,      /* red-cyan, for glasses */
                ANAGLYPH_GRAY,       /* red-cyan from the brightness of the eyes: grey where they agree */
                BLEND,               /* the average of the eyes: an offset shows as a double edge */
                BLINK,               /* the left eye and the right eye in turn: an offset shows as a jump */
                SIDE_BY_SIDE         /* left | right */
            };

            struct Options
            {
                std::string deps_filename;                   /* the dependencies file that a seek uses to leave frames out; empty: the file named like the workload, if it exists */
                float       depth_strength      = 0.0f;      /* if has_depth_strength */
                EyeMode     eye_mode            = EyeMode::BOTH;
                float       eye_separation      = 0.0f;      /* if has_eye_separation */
                uint32_t    first_frame         = 0;
                bool        has_depth_strength  = false;
                bool        has_eye_mode        = false;
                bool        has_eye_separation  = false;
                bool        has_frame_range     = false;
                bool        has_preview_view    = false;
                bool        is_console          = false;
                uint32_t    last_frame          = 0;
                PreviewView preview_view        = PreviewView::SIDE_BY_SIDE; /* if has_preview_view */
                std::string recipe_filename;
                std::string workload_path;
            };
        }
    }
}

#endif /* STEREO_REPLAY_PLAYER_TYPES_H */
