/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_I_PLAYBACK_CONTROLLER_H
#define STEREO_REPLAY_ENGINEDLL_I_PLAYBACK_CONTROLLER_H

#include "replay/replay_engine_dll/i_playback_controller.h"
#include "types.h"

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* Controls a replay from any thread, and sets the distance between the eyes and the replay speed. Play, pause, reset and
             * the status come from ::Replay::ReplayEngineDLL::IPlaybackController.
             */
            class IPlaybackController : public ::Replay::ReplayEngineDLL::IPlaybackController
            {
            public:
                /* See set_depth_strength(). */
                virtual float get_depth_strength() const = 0;

                /* The distance between the eyes, in the units of the application's camera. */
                virtual float get_eye_separation() const = 0;

                /* Sets the strength of the depth as live playback has it (1 is natural): above 0, the eyes follow the scenes as the live
                 * converter has them (see ReplaySceneDepth), and the eye separation does not count. 0, the initial value, leaves it to the
                 * eye separation. Takes effect from the next frame.
                 */
                virtual void set_depth_strength(const float& in_depth_strength) = 0;

                /* Sets the distance between the eyes for frames that are rendered for two eyes; 0 renders the same image for both.
                 * Takes effect from the next frame. A recipe does not contain the separation. It says in which direction the eyes move
                 * apart (an eye offset), and this value says how far. The initial value is 0.
                 */
                virtual void set_eye_separation(const float& in_eye_separation) = 0;

                /* The pace of the replay: 1 is the pace at which the dumped process presented its frames, 2 is twice as fast, 0 is as
                 * fast as the machine can go. Takes effect at once.
                 */
                virtual void set_speed(const double& in_speed) = 0;
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_I_PLAYBACK_CONTROLLER_H */
