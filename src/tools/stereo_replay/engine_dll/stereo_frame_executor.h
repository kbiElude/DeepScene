/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_STEREO_FRAME_EXECUTOR_H
#define STEREO_REPLAY_ENGINEDLL_STEREO_FRAME_EXECUTOR_H

#include "i_frame_executor.h"
#include "i_frame_image_sink.h"
#include "replay_scene_depth.h"
#include "draw_start_list.h"
#include "types.h"
#include "eye_matrix_binder.h"
#include "frame_buffer.h"
#include "hurried_frame_selector.h"
#include "modelview_keeper.h"
#include "frame_rewriter.h"
#include "i_both_eyes_executor.h"
#include "i_eye_shift_executor.h"
#include "slice_skipper.h"
#include "vertex_span_reader.h"
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        struct CompletedFrame;

        namespace Frontends
        {
            class AnalysisSession;
        }
    }
}

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            class StereoGLCallExecutor;

            /* Plays frames per eye as the recipe says: known frames are buffered and executed once or twice (matrix calls replaced,
             * screen-space draws shifted), others as read. With a recipe that has each draw made for both eyes at once, no frame is buffered.
             * The back buffer goes to the image sink and is kept per eye if frames carry it over.
             */
            class StereoFrameExecutor : public ::Replay::ReplayEngineDLL::IFrameExecutor
            {
            public:
                StereoFrameExecutor();
                ~StereoFrameExecutor();

                bool  execute_frame      (::Replay::ReplayEngineDLL::IFrameHost*  in_host_ptr,
                                          bool*                                   out_has_workload_ended_ptr) override;
                float get_depth_strength () const;
                float get_eye_separation () const;
                bool  is_per_eye_texture (const Capture::APIDumpLoader::APIGroup& in_group,
                                          const uint64_t&                         in_address) const;
                void  on_frame_presented () override;
                void  on_rewind          () override;
                void  set_depth_strength (const float&                            in_depth_strength);
                void  set_eye_separation (const float&                            in_eye_separation);
                void  set_frame_execution(const FrameExecutionOptions&            in_options);

                /* Hurried frames are not read back for the image sink. Not owned; may be null. */
                void set_hurry     (const HurriedFrameSelector* in_hurry_ptr);
                void set_image_sink(IFrameImageSink*  in_sink_ptr);

                /* Dead frames are played as read, not rewritten for the eyes. Not owned; may be null. */
                void set_slice_skipper(const SliceSkipper*             in_slice_skipper_ptr);
                void set_recipe       (const Analysis::Recipe::Recipe& in_recipe);

            private:
                typedef std::function<bool()>                                             CaptureFunc;
                typedef std::function<bool(const Capture::APIDumpLoader::DumpedAPICall&)> ExecuteCallFunc;

                struct EyeSnapshot
                {
                    bool                 has_pixels = false;
                    std::vector<uint8_t> pixel_u8_vec;
                };

                /* Back buffer left by each eye's last execution, for frames that carry it over. Replay thread only. */
                struct EyeHistory
                {
                    std::vector<uint8_t>       base_u8_vec; /* back buffer before the frame's first execution; start for an eye without history */
                    std::array<EyeSnapshot, 2> snapshot_array; /* left, right */
                };

                /* Gives a call that was read to the analysis. */
                void analyze_call          (const Capture::APIDumpLoader::DumpedAPICall& in_call);

                /* Tells m_both_eyes_executor_ptr where the eyes are for the frame. Fails the replay if nothing says where. */
                bool begin_both_eyes_frame();

                /* Does what the draws of a call need before its first call: the push, and for a draw that the eyes are not to move (attached to
                 * the camera, a protruding part, held at a fixed depth) the shift of the camera is taken off. in_n_last_draw is the last draw of the
                 * call. False if that cannot be done.
                 */
                bool begin_draw            (const Capture::APIDumpLoader::DumpedAPICall&     in_call,
                                            const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                            const size_t&                                    in_n_last_draw,
                                            const Analysis::Recipe::Eye&                     in_eye);
                bool begin_frame_execution (const bool&     in_uses_history,
                                            const uint32_t& in_n_execution);
                bool capture_execution     (const uint32_t& in_n_frame,
                                            const uint32_t& in_n_execution,
                                            const bool&     in_uses_history);

                /* Makes a call with m_both_eyes_executor_ptr, and measures the depth of the scene. */
                bool execute_both_eyes_call (const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                             const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source);

                /* Plays a frame with m_both_eyes_executor_ptr. Each call is made once and in its place, so there is nothing to buffer: a loading screen can be one frame of millions of calls. */
                bool execute_both_eyes_frame(const uint32_t& in_n_frame,
                                             bool*           out_has_workload_ended_ptr);
                bool execute_buffered_frame (const uint32_t& in_n_frame,
                                             bool*           out_has_workload_ended_ptr);

                /* Reads the calls of a frame and executes each before the next is read. in_capture_func runs before the call that ends the frame. */
                bool execute_calls_as_read  (const ExecuteCallFunc& in_execute_call_func,
                                             const CaptureFunc&     in_capture_func,
                                             bool*                  out_has_workload_ended_ptr);
                bool execute_direct_frame   (const uint32_t& in_n_frame,
                                             bool*           out_has_workload_ended_ptr);

                /* Shifts the draw's vertices for the eye if it is in screen space and the recipe says how; else executes it as is. */
                bool execute_draw_call     (const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                            const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                            const bool&                                    in_is_affected,
                                            const bool&                                    in_is_presented,
                                            const bool&                                    in_is_pushed,
                                            const uint64_t&                                in_cover_key,
                                            const Analysis::Recipe::Eye&                   in_eye,
                                            const uint32_t&                                in_pass_structure_id);
                bool execute_rewritten_call(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                            const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                            const size_t&                                  in_n_call,
                                            const uint32_t&                                in_n_execution);

                /* Makes the calls of a vertex span, unless the frame is rewritten and they belong to a draw that is left out. in_n_first_call: the position in the frame of
                 * the first of them.
                 */
                bool execute_vertex_span   (const Stereo::OpenGL::RecordedCall* in_calls_ptr,
                                            const size_t&                       in_n_calls,
                                            const size_t&                       in_n_first_call,
                                            const bool&                         in_is_rewritten);

                /* Executes the call that begins the camera of the affected draws, loading it with the eye shift (see ViewAnchorShift). */
                bool execute_view_anchor_call(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                              const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                              const Analysis::Recipe::Eye&                   in_eye);
                /* Sets the pass viewport moved right by in_shift_pixels (0 restores it), built from in_call. A draw that reaches the sides
                 * is widened (see PushShiftPlanner::make_viewport()).
                 */
                bool execute_viewport_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                           const Analysis::APIDumpAnalysis::Viewport&   in_viewport,
                                           const float&                                 in_shift_pixels,
                                           const bool&                                  in_is_side_reaching);

                /* Finds the cut call (see FrameExecutionOptions::truncates_after_draw): last call of the structure's draws in the pass. */
                void find_truncation_call(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                          const uint64_t&                                  in_truncate_pass_key,
                                          const uint64_t&                                  in_truncate_draw_key);

                /* Finds the calls that begin the camera of affected draws (m_view_anchor_call_index_set). Returns false and sets the reason
                 * if an affected draw has no such call or one call serves both affected and unaffected draws (the frame is not played).
                 */
                bool find_view_anchor_calls(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                            std::string*                                     out_error_ptr);
                /* The viewport that a pushed draw is moved from: the one the device has now (the program's, or its window's if it set none), asked of the
                 * executors; in_pass_viewport if no executor can tell. The viewport of the analysis is not used for a program that sets none, because it
                 * takes the size of its window from the call that created it, which is not the size the window of the replay has.
                 */
                Analysis::APIDumpAnalysis::Viewport find_base_viewport(const Analysis::APIDumpAnalysis::Viewport& in_pass_viewport) const;
                /* The executor whose shaders move the draws; nullptr if no executor of the replay does that. */
                /* nullptr if each eye needs an execution of its own (see IBothEyesExecutor). */
                IBothEyesExecutor* find_both_eyes_executor_ptr() const;
                /* The first call executor that has the interface; nullptr if none has it. */
                template<typename Interface>
                Interface* find_executor_ptr() const
                {
                    Interface* result_ptr = nullptr;

                    for (const auto executor_ptr : m_host_ptr->get_call_executor_ptr_vec() )
                    {
                        result_ptr = dynamic_cast<Interface*>(executor_ptr);

                        if (result_ptr != nullptr)
                        {
                            break;
                        }
                    }

                    return result_ptr;
                }

                /* Finds the calls that begin the draws that are played (see begin_draw()). */
                void find_draw_starts(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame);
                /* Finds the calls before a left-out draw's own call (glBegin, vertices) that are left out with it; a draw missing only its glEnd would still show. */
                void find_skipped_call_ranges(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame);
                /* Where the eyes are for a draw of a frame of the shape in_shape_key: with a depth strength, where live playback would have
                 * them for the draw last reported to m_scene_depth_ptr. Needs a recipe.
                 */
                DrawDepth get_draw_depth(const uint64_t& in_shape_key) const;
                /* Says what a frame that carries something over from the frame before needs: a back buffer for each eye, or to be played once for both eyes (see
                 * Analysis::Recipe::CarriedTexturePolicy). in_group: of the call that ends the frame. Returns false if the frame cannot be played for two eyes.
                 */
                bool get_eye_history_need    (const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                              const Capture::APIDumpLoader::APIGroup&          in_group,
                                              bool*                                            out_is_mono_ptr,
                                              bool*                                            out_needs_history_ptr,
                                              std::string*                                     out_error_ptr) const;

                /* The viewport of the pass of a draw, as the analysis has it. */
                const Analysis::APIDumpAnalysis::Viewport* get_pass_viewport_ptr(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                                 const Analysis::APIDumpAnalysis::DrawInstance&   in_draw) const;

                /* Returns the sideways viewport shift in pixels (see PushShiftPlanner) for a viewport that is in_viewport_width wide; 0 if the draw is not pushed. */
                float get_push_shift_pixels(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                            const Analysis::APIDumpAnalysis::DrawInstance&   in_draw,
                                            const Analysis::Recipe::DrawDecision&            in_decision,
                                            const Analysis::Recipe::Eye&                     in_eye,
                                            const float&                                     in_viewport_width) const;

                /* What is made of the call whose draws are given (see CallDrawClassCombiner): the class and the push of the call, the rest as of
                 * its last draw.
                 */
                Analysis::Recipe::DrawDecision decide_call_here(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                                const size_t&                                    in_n_first_draw,
                                                                const size_t&                                    in_n_end_draw) const;

                /* Makes the decision of every call that draws (m_call_decision_vec), because it is asked for many times in each execution. To be made again whenever the
                 * variant or m_unflattened_draw_call_set changes.
                 */
                void decide_calls(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame);

                /* RecipeApplier::decide_draw() adjusted for the variant (draws it leaves out are skipped). A draw sharing its camera with an
                 * affected draw cannot stay unshifted because of its cover key (see find_view_anchor_calls()).
                 */
                Analysis::Recipe::DrawDecision decide_draw_here(const uint64_t&                                in_pass_key,
                                                                const Analysis::APIDumpAnalysis::DrawInstance& in_draw) const;

                bool is_call_skipped(const uint64_t& in_call_index) const;

                /* See FrameVariant. */
                bool is_skipped_by_variant(const uint64_t& in_pass_key,
                                           const uint64_t& in_draw_key) const;

                /* Reads the depth of the pass that ends, if it is to be measured, for the scene depth. False, with the replay stopped, if reading should have worked. */
                bool measure_pass_depth();
                /* Makes m_frame_eye_shift_array. The shift is that of the whole frame, not of a draw: a draw can be tested for the very depth that another one has left, and both have to be at the
                 * same place.
                 */
                void plan_eye_shifts(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame);
                /* Finds left-out calls, the cut and camera-beginning calls for the variant (null: as the recipe says). False in the cases
                 * of find_view_anchor_calls().
                 */
                bool prepare_variant  (const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                       const FrameVariant*                              in_variant_ptr,
                                       std::string*                                     out_error_ptr);
                bool read_back_buffer (std::vector<uint8_t>*                            out_pixel_u8_vec_ptr,
                                       FrameImage*                                      out_image_ptr);
                /* Reads the calls of a frame into the buffer, and gives them to the analysis. The vertices of the OpenGL blocks are read as spans (see FrameItem) if there is an
                 * analysis, which knows whether a display list is being made, and no interceptor needs to see them. False if the workload ends before the frame does.
                 */
                bool read_frame       ();
                bool read_next_call   (const Capture::APIDumpLoader::DumpedAPICall**    out_call_ptr_ptr);
                /* What a call does to the pass whose depth is measured: a clear of the depth, or another depth buffer, ends it, and a block begins. False: see
                 * measure_pass_depth().
                 */
                bool read_pass_state  (const Capture::APIDumpLoader::DumpedAPICall&     in_call);
                /* Reads the model-view matrix of the device, unless the one that was read last still holds (see ModelviewKeeper); false if no executor can. in_thread_id: of
                 * the call that needs it.
                 */
                bool read_modelview   (const uint32_t&                                  in_thread_id,
                                       std::array<float, 16>*                           out_modelview_f32mat_ptr);
                /* Reads the projection of the device; false if no executor can. */
                bool read_projection  (std::array<float, 16>*                           out_projection_f32mat_ptr) const;
                /* For a draw held at a fixed depth whose camera begins with a call that loads the shift of the eye: takes the shift off the
                 * view matrix for this draw, and keeps the matrix to put back after it. Returns false if no executor can.
                 */
                bool remove_eye_shift (const Analysis::APIDumpAnalysis::DrawInstance&   in_draw,
                                       const Analysis::Recipe::Eye&                     in_eye);
                /* Reports an affected draw, with its projection, to the scene depth. */
                void report_affected_draw(const Capture::APIDumpLoader::DumpedAPICall&     in_call,
                                          const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                          const Analysis::APIDumpAnalysis::DrawInstance&   in_draw);
                /* Puts back the view matrix that remove_eye_shift() kept for the draw made by the call; true also if it kept none. */
                bool restore_view_matrix(const uint64_t&                                in_draw_call_index);
                /* Starts the analysis over, with what the recipe says of the shaders: the keys of the draws depend on it. */
                void reset_session();

                /* Sets m_frame_mode and m_frame_eye_separation for the frame. */
                void select_frame_mode(const uint32_t&                                  in_n_frame);
                void set_executors_eye(const Analysis::Recipe::Eye&                     in_eye);

                /* See IEyeExecutor::set_n_executions. */
                void set_executors_n_executions(const uint32_t& in_n_executions);

                bool write_back_buffer(const std::vector<uint8_t>& in_pixel_u8_vec);

                /* Whether the call clears the depth buffer, or gives the device another one. */
                static bool is_depth_replaced(const Capture::APIDumpLoader::DumpedAPICall& in_call);

                /* Whether the replay can keep a copy of a texture for each eye. in_group: of the call that ends the frame. */
                static bool can_copy_textures_per_eye(const Capture::APIDumpLoader::APIGroup& in_group);

                /* The projection of a Direct3D 9 draw as OpenGL has it (see DepthRangeMeasurer::make_opengl_projection() ). False if the analysis does not know a perspective one. */
                static bool find_draw_projection(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                                 const uint64_t&                                  in_call_index,
                                                 std::array<float, 16>*                           out_projection_f32mat_ptr);

                /* The draws that a call makes are the ones from find_call_begin() of any of them up to, not including, find_call_end() of the first. */
                static size_t find_call_begin(const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                              const size_t&                                    in_n_draw);
                static size_t find_call_end  (const Analysis::APIDumpAnalysis::CompletedFrame& in_frame,
                                              const size_t&                                    in_n_first_draw);

                std::set<uint64_t>                                                     m_attached_draw_call_set; /* current execution: own calls of the draws that are attached to the camera */
                std::array<float, 16>                                                  m_block_projection_f32mat; /* read at the glBegin of the current block */
                uint64_t                                                               m_boundary_timestamp_qpc; /* of the call that ended the current frame; 0: it has not ended */
                IBothEyesExecutor*                                                     m_both_eyes_executor_ptr; /* current frame; null: each eye has an execution of its own */
                std::vector<Analysis::Recipe::DrawDecision>                            m_call_decision_vec; /* current execution: by the first draw of a call (the entries of its other draws are not used) */
                DrawDepth                                                              m_current_anchor_depth; /* of the shift that the camera of the draws being played began with */
                std::vector<float>                                                     m_depth_f32_vec;
                std::atomic<float>                                                     m_depth_strength; /* any thread; read once per frame; 0: the eye separation counts */
                EyeHistory                                                             m_eye_history;
                std::atomic<float>                                                     m_eye_separation; /* any thread; read once per frame */
                IEyeShiftExecutor*                                                     m_eye_shift_executor_ptr; /* current frame; null: no shaders move the draws */
                FrameBuffer                                                            m_frame_buffer; /* current frame (replay thread only) */
                FrameExecutionOptions                                                  m_frame_execution;
                float                                                                  m_frame_depth_strength; /* strength of the current frame */
                float                                                                  m_frame_eye_separation; /* separation of the current frame */
                Core::EyeShiftArray                                                    m_frame_eye_shift_array; /* current frame: left, right */
                FrameExecution                                                         m_frame_mode; /* current frame; with VARIANTS: VARIANTS for the last frame, TWICE before it */
                StereoGLCallExecutor*                                                  m_gl_executor_ptr; /* current frame; null: the vertices are not read as spans */
                bool                                                                   m_has_block_projection;
                ::Replay::ReplayEngineDLL::IFrameHost*                                 m_host_ptr; /* current frame */
                const HurriedFrameSelector*                                            m_hurry_ptr;
                IFrameImageSink*                                                       m_image_sink_ptr;
                const SliceSkipper*                                                    m_slice_skipper_ptr;
                std::unique_ptr<EyeMatrixBinder>                                       m_matrix_binder_ptr;
                DrawStartList                                                          m_draw_start_list; /* current execution: first call of a draw -> index of the last draw of its call */
                ModelviewKeeper                                                        m_modelview_keeper;
                Core::PixelRect                                                        m_pass_picture; /* where the pass whose depth is measured is drawn: the viewport of its first affected draw */
                std::unique_ptr<Analysis::Recipe::RecipeApplier>                       m_recipe_applier_ptr;
                std::unique_ptr<FrameRewriter>                                         m_rewriter_ptr;
                std::map<uint64_t, Analysis::APIDumpAnalysis::Viewport>                m_saved_viewport_by_draw_call_map; /* current frame: own call of a pushed draw -> the viewport put back after it */
                std::map<uint64_t, std::array<float, 16> >                             m_saved_view_matrix_by_draw_call_map; /* current frame: own call of a draw whose eye shift was taken off -> the view matrix put back after it */
                std::unique_ptr<ReplaySceneDepth>                                      m_scene_depth_ptr; /* with a recipe */
                std::unique_ptr<Analysis::APIDumpAnalysis::Frontends::AnalysisSession> m_session_ptr;
                uint64_t                                                               m_truncate_after_call; /* current frame: later calls are left out; UINT64_MAX: no cut */
                std::vector<std::pair<uint64_t, uint64_t> >                            m_skipped_call_range_vec; /* current frame: (first, last) call ranges, in call order */
                std::set<uint64_t>                                                     m_unflattened_draw_call_set; /* current frame: calls of cover-key-pushed draws that keep the rules (shared camera with affected draws) */
                std::set<uint64_t>                                                     m_view_anchor_call_index_set; /* current frame: calls that begin the affected draws' camera */
                const FrameVariant*                                                    m_variant_ptr; /* current execution in VARIANTS mode; null otherwise */
                VertexSpanReader                                                       m_vertex_span_reader; /* current frame */
                bool                                                                   m_was_carried_frame_mono; /* the frame before was played once because of CarriedTexturePolicy::MONO */
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_STEREO_FRAME_EXECUTOR_H */
