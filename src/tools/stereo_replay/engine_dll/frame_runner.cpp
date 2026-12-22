/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "frame_runner.h"
#include "common/macros.h"
#include <algorithm>

bool Stereo::Replay::EngineDLL::FrameRunner::run(const FrameBuffer&                                            in_buffer,
                                                 const bool&                                                   in_is_complete,
                                                 const bool&                                                   in_skips_repeated_calls,
                                                 const FrameExecutionOptions&                                  in_options,
                                                 const std::vector<::Replay::ReplayEngineDLL::ICallExecutor*>& in_executor_ptr_vec,
                                                 const Functions&                                              in_functions)
{
    std::vector<::Replay::ReplayEngineDLL::ExecutionClass> class_vec;

    /* True if the frame is executed more than once: twice (one execution per eye) or once per variant. */
    const bool     is_repeated  = (in_is_complete                                    &&
                                   in_skips_repeated_calls == false                  &&
                                   (in_options.mode        == FrameExecution::TWICE  ||
                                    in_options.mode        == FrameExecution::VARIANTS) );
    const size_t   n_items      = in_buffer.get_item_vec().size();
    const uint32_t n_executions = (is_repeated) ? ( (in_options.mode == FrameExecution::TWICE) ? 2
                                                                                                : std::max<uint32_t>(1,
                                                                                                                     static_cast<uint32_t>(in_options.variant_vec.size() ) ) )
                                                : 1;
    bool           result       = false;

    /* The execution class of a call is the same in every execution, so it is looked up once. The calls of a vertex span draw. */
    class_vec.reserve(n_items);

    for (const auto& item : in_buffer.get_item_vec() )
    {
        auto execution_class = ::Replay::ReplayEngineDLL::ExecutionClass::EVERY_TIME;

        if (item.is_vertex_span == false)
        {
            const auto& call = in_buffer.get_call_vec().at(item.index);

            execution_class = in_functions.get_executor_func(call)->get_execution_class(call);
        }

        class_vec.push_back(execution_class);
    }

    if (is_repeated                &&
        in_options.restores_state)
    {
        for (const auto executor_ptr : in_executor_ptr_vec)
        {
            executor_ptr->save_state();
        }
    }

    for (uint32_t n_execution = 0;
                  n_execution < n_executions;
                ++n_execution)
    {
        if (in_functions.begin_func(n_execution) == false)
        {
            goto end;
        }

        if (n_execution               > 0 &&
            in_options.restores_state)
        {
            for (const auto executor_ptr : in_executor_ptr_vec)
            {
                executor_ptr->restore_state();
            }

            /* A restore consumes the saved state. Save it again unless this is the last execution, so that every execution starts
             * from the same state as the first one.
             */
            if (n_execution + 1 < n_executions)
            {
                for (const auto executor_ptr : in_executor_ptr_vec)
                {
                    executor_ptr->save_state();
                }
            }
        }

        for (size_t n_item = 0;
                    n_item < n_items;
                  ++n_item)
        {
            const FrameItem& item           = in_buffer.get_item_vec().at(n_item);
            bool             should_execute = false;

            switch (class_vec.at(n_item) )
            {
                case ::Replay::ReplayEngineDLL::ExecutionClass::EVERY_TIME:
                {
                    should_execute = (in_skips_repeated_calls == false);

                    break;
                }

                case ::Replay::ReplayEngineDLL::ExecutionClass::FIRST_TIME_ONLY:
                {
                    should_execute = (n_execution == 0);

                    break;
                }

                /* These calls run after the last execution (see the loop below). An incomplete frame has a single execution, so its
                 * calls of this class run here.
                 */
                case ::Replay::ReplayEngineDLL::ExecutionClass::AFTER_ALL:
                {
                    should_execute = (in_is_complete == false);

                    break;
                }

                default:
                {
                    AI_FAIL_UNSUPPORTED(class_vec.at(n_item) );

                    break;
                }
            }

            if (should_execute)
            {
                bool is_executed = false;

                if (item.is_vertex_span)
                {
                    const auto& first_call = in_buffer.get_recorded_call_vec().at(item.index);

                    is_executed = in_functions.execute_span_func(&first_call,
                                                                 item.n_calls,
                                                                 item.n_first_call,
                                                                 n_execution);
                }
                else
                {
                    const auto& call = in_buffer.get_call_vec().at(item.index);

                    is_executed = in_functions.execute_func(call,
                                                            in_buffer,
                                                            item.n_first_call,
                                                            n_execution);
                }

                if (is_executed == false)
                {
                    goto end;
                }
            }
        }

        if (in_is_complete)
        {
            if (in_functions.capture_func(n_execution) == false)
            {
                goto end;
            }
        }
    }

    if (in_is_complete)
    {
        for (size_t n_item = 0;
                    n_item < n_items;
                  ++n_item)
        {
            if (class_vec.at(n_item) == ::Replay::ReplayEngineDLL::ExecutionClass::AFTER_ALL)
            {
                const FrameItem& item = in_buffer.get_item_vec().at(n_item);
                const auto&      call = in_buffer.get_call_vec().at(item.index);

                if (in_functions.execute_func(call,
                                              in_buffer,
                                              item.n_first_call,
                                              n_executions - 1) == false)
                {
                    goto end;
                }
            }
        }
    }

    result = true;

end:
    return result;
}
