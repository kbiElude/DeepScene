/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_FRAME_RUNNER_H
#define STEREO_REPLAY_ENGINEDLL_FRAME_RUNNER_H

#include "types.h"
#include "frame_buffer.h"
#include "i_call_executor.h"
#include <functional>
#include <vector>

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* Executes the calls of a buffered frame once or more (twice for the two eyes, or once per variant). The executor of a
             * call chooses when it runs through its ExecutionClass. State changes, draws, vertex spans and uploads run in every execution, calls that
             * create objects run in the first execution, and calls that destroy objects and the present run after the last one. The
             * begin function is called before each execution and the capture function after it, to hand out the back buffer.
             */
            class FrameRunner
            {
            public:
                typedef std::function<bool(const uint32_t& in_n_execution)> BeginFunc;
                typedef std::function<bool(const uint32_t& in_n_execution)> CaptureFunc;

                /* Executes in_call, the in_n_call-th call of the frame, as part of the execution in_n_execution. */
                typedef std::function<bool                                     (const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                                const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                                const size_t&                                  in_n_call,
                                                                                const uint32_t&                                in_n_execution)> ExecuteFunc;
                typedef std::function<::Replay::ReplayEngineDLL::ICallExecutor*(const Capture::APIDumpLoader::DumpedAPICall&   in_call)>        GetExecutorFunc;

                /* Makes the calls of a vertex span as part of the execution in_n_execution; the first of them is the in_n_first_call-th call of the frame. */
                typedef std::function<bool(const Stereo::OpenGL::RecordedCall* in_calls_ptr,
                                           const size_t&                       in_n_calls,
                                           const size_t&                       in_n_first_call,
                                           const uint32_t&                     in_n_execution)> ExecuteSpanFunc;

                /* What run() calls; all of them must be set. */
                struct Functions
                {
                    BeginFunc       begin_func;
                    CaptureFunc     capture_func;
                    ExecuteFunc     execute_func;
                    ExecuteSpanFunc execute_span_func;
                    GetExecutorFunc get_executor_func;
                };

                /* A frame is complete if it ends with the present. An incomplete frame (the workload ends in the middle of it) is
                 * executed once whatever the options say, and nothing is captured. If in_skips_repeated_calls is set, the frame is executed
                 * once without the calls that repeat. Calls that create or destroy objects still run, so that later frames find the
                 * objects they need. If in_keeps_order is set, the frame is executed once with each call in its place (see
                 * ICallExecutor::needs_recorded_order()), and captured as often as it would have been: every eye gets the same image.
                 * Returns false if a call fails, or if the begin or capture function does.
                 */
                static bool run(const FrameBuffer&                                            in_buffer,
                                const bool&                                                   in_is_complete,
                                const bool&                                                   in_keeps_order,
                                const bool&                                                   in_skips_repeated_calls,
                                const FrameExecutionOptions&                                  in_options,
                                const std::vector<::Replay::ReplayEngineDLL::ICallExecutor*>& in_executor_ptr_vec,
                                const Functions&                                              in_functions);
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_FRAME_RUNNER_H */
