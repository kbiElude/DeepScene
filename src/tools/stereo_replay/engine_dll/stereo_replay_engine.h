/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_STEREO_REPLAY_ENGINE_H
#define STEREO_REPLAY_ENGINEDLL_STEREO_REPLAY_ENGINE_H

#include "replay_engine.h"
#include "i_replay_engine.h"
#include "hurried_frame_selector.h"
#include "gl_texture_parameter_cache.h"
#include "paced_frame_executor.h"
#include "present_skipper.h"
#include "slice_skipper.h"
#include "stereo_frame_executor.h"
#include <memory>

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            class StereoD3D9CallExecutor;

            /* The stereo replay engine. It wraps the base replay engine (::Replay::ReplayEngineDLL::ReplayEngine). Frames are played
             * for the eyes of a recipe at the pace of the dumped process, Direct3D 7 and OpenGL calls are executed for two eyes, and the vertex shaders of Direct3D 9
             * are changed as the recipe says.
             */
            class StereoReplayEngine : public IReplayEngine,
                                       public IPlaybackController
            {
            public:
                StereoReplayEngine();
                ~StereoReplayEngine();

                void                 add_call_interceptor       (ICallInterceptor*               in_interceptor_ptr)          override;
                void                 add_replay_observer        (IReplayObserver*                in_observer_ptr)             override;
                float                get_depth_strength         ()                                                   const    override;
                float                get_eye_separation         ()                                                   const    override;
                IPlaybackController* get_playback_controller_ptr()                                                            override;
                PlaybackStatus       get_status                 ()                                                   const    override;
                bool                 load                       (const char*                     in_filename_ptr,
                                                                 std::string*                    out_error_ptr)               override;
                void                 pause                      ()                                                            override;
                void                 play                       ()                                                            override;
                void                 play_to_frame              (const uint32_t&                 in_n_frame)                  override;
                void                 remove_call_interceptor    (ICallInterceptor*               in_interceptor_ptr)          override;
                void                 remove_replay_observer     (IReplayObserver*                in_observer_ptr)             override;
                void                 reset                      ()                                                            override;
                bool                 set_dependencies_file      (const char*                     in_filename_ptr,
                                                                 std::string*                    out_error_ptr)               override;
                void                 set_depth_strength         (const float&                    in_depth_strength)           override;
                void                 set_eye_separation         (const float&                    in_eye_separation)           override;
                void                 set_frame_execution        (const FrameExecutionOptions&    in_options)                  override;
                void                 set_frame_image_sink       (IFrameImageSink*                in_sink_ptr)                 override;
                void                 set_picture_scale          (const float&                    in_scale)                    override;
                void                 set_recipe                 (const Analysis::Recipe::Recipe& in_recipe)                   override;
                void                 set_speed                  (const double&                   in_speed)                    override;
                void                 set_windows_visible        (const bool&                     in_are_visible)              override;

            private:
                /* Gives the engine where the segments of the loaded workload start, from the index file kept next to it (the filters of a seek need that), once; does
                 * nothing while there is no index of this workload, so that the engine reads the workload in full.
                 */
                void set_segment_starts_of_workload();

                /* The members are declared so that m_engine is destroyed first. Its thread uses the other members, so it must stop
                 * before they are destroyed.
                 */
                std::shared_ptr<StereoD3D9CallExecutor>              m_d3d9_executor_ptr;
                Analysis::APIDumpDependencies::DependencyFileContent m_dependencies;
                HurriedFrameSelector                                 m_hurry;
                bool                                                 m_has_dependencies;
                bool                                                 m_has_seek_target;    /* a seek that uses the dependencies was requested; m_seek_target_frame is its target frame */
                bool                                                 m_has_segment_starts; /* the engine was given the segment starts of the loaded workload */
                PresentSkipper                                       m_present_skipper;
                uint32_t                                             m_seek_target_frame;
                SliceSkipper                                         m_slice_skipper;
                GLTextureParameterCache                              m_texture_parameter_cache;
                std::string                                          m_workload_filename;  /* the loaded workload; the dependencies file is checked against it */
                StereoFrameExecutor                                  m_stereo_executor;
                PacedFrameExecutor                                   m_paced_executor;

                ::Replay::ReplayEngineDLL::ReplayEngine m_engine;
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_STEREO_REPLAY_ENGINE_H */
