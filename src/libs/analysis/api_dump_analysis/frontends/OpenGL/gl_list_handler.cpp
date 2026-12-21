/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/OpenGL/gl_list_handler.h"
#include "analysis/api_dump_analysis/frontends/OpenGL/gl_argument_reader.h"
#include "analysis/api_dump_analysis/frontends/OpenGL/gl_list_classifier.h"
#include "analysis/api_dump_analysis/frontends/OpenGL/gl_vertex_reader.h"
#include "analysis/api_dump_index/gl_function_classifier.h"

Analysis::APIDumpAnalysis::Frontends::GLListHandler::GLListHandler()
    :m_list_depth        (0),
     m_n_unfollowed_calls(0)
{
    /* Stub */
}

void Analysis::APIDumpAnalysis::Frontends::GLListHandler::build_segments(GLDisplayList* inout_list_ptr)
{
    std::vector<GLRecordedSegment>& segment_vec = inout_list_ptr->segment_vec;

    segment_vec.clear();

    for (size_t n_call = 0;
                n_call < inout_list_ptr->call_vec.size();
              ++n_call)
    {
        GLVertexLayout vertex_layout;
        bool           is_extended = false;

        const bool is_vertex = GLVertexReader::find_layout(inout_list_ptr->call_vec.at(n_call).func,
                                                           &vertex_layout);

        if (segment_vec.empty() == false)
        {
            GLRecordedSegment& last_segment = segment_vec.back();

            if (last_segment.is_vertex_run == is_vertex)
            {
                last_segment.n_calls++;

                is_extended = true;
            }
        }

        if (is_extended == false)
        {
            GLRecordedSegment segment;

            segment.first_call_index = n_call;
            segment.is_vertex_run    = is_vertex;
            segment.n_calls          = 1;

            segment_vec.push_back(segment);
        }
    }
}

bool Analysis::APIDumpAnalysis::Frontends::GLListHandler::find_list_eye_dependence(const uint32_t&      in_list,
                                                                                   GLListEyeDependence* out_dependence_ptr) const
{
    const auto list_iterator = m_display_list_map.find(in_list);
    const bool result        = (list_iterator != m_display_list_map.end() );

    if (result)
    {
        *out_dependence_ptr = list_iterator->second->eye_dependence;
    }

    return result;
}

Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence Analysis::APIDumpAnalysis::Frontends::GLListHandler::get_call_eye_dependence(const APIInterceptor::APIFunction&                      in_function,
                                                                                                                                       const std::vector<APIInterceptor::APIFunctionArgument>& in_argument_vec) const
{
    GLListEyeDependence result = GLListClassifier::classify_call(in_function);

    if (in_function == APIInterceptor::APIFUNCTION_GL_GLCALLLIST)
    {
        uint32_t list     = 0;
        bool     is_found = false;

        if (in_argument_vec.empty() == false)
        {
            is_found = APIInterceptor::read_number(in_argument_vec.at(0),
                                                   &list);
        }

        /* A list that does not exist yet when the call is recorded could contain anything when it is created, so it is assumed to be the worst case. */
        result = GLListEyeDependence::EYE_DEPENDENT;

        if (is_found)
        {
            find_list_eye_dependence(list,
                                     &result);
        }
    }

    return result;
}

uint64_t Analysis::APIDumpAnalysis::Frontends::GLListHandler::get_n_unfollowed_calls() const
{
    return m_n_unfollowed_calls;
}

void Analysis::APIDumpAnalysis::Frontends::GLListHandler::handle_call_list(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                           const CallFunc&                              in_call_func,
                                                                           const VertexRunFunc&                         in_vertex_run_func)
{
    /* A list that calls itself, or lists that call each other, are not executed forever. */
    constexpr uint32_t MAX_LIST_DEPTH = 64;

    std::array<uint32_t, 1> list_array = {};

    if (GLArgumentReader::read_arguments(in_call,
                                         &list_array) == false)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        const auto list_iterator = m_display_list_map.find(list_array.at(0) );
        const bool is_defined    = (list_iterator != m_display_list_map.end() );
        const bool is_generated  = (m_generated_list_set.find(list_array.at(0) ) != m_generated_list_set.end() );

        if (is_defined == false &&
            is_generated)
        {
            /* A list that was generated and never compiled is empty: calling it does nothing. */
        }
        else
        if (is_defined   == false ||
            m_list_depth >= MAX_LIST_DEPTH)
        {
            m_n_unfollowed_calls++;
        }
        else
        {
            /* The handler holds a reference to the list, because a call inside the list may delete it. */
            const std::shared_ptr<GLDisplayList> list_ptr = list_iterator->second;

            /* One call object is reused for the whole list, so the memory for the arguments is allocated once and not for every recorded call. */
            Capture::APIDumpLoader::DumpedAPICall call;

            call.thread_id     = in_call.thread_id;
            call.timestamp_qpc = in_call.timestamp_qpc;

            ++m_list_depth;

            for (const auto& segment : list_ptr->segment_vec)
            {
                /* A run of vertex calls that the front end takes as a count is not made call by call. */
                const bool is_taken_as_count = (segment.is_vertex_run) ? in_vertex_run_func(segment.n_calls)
                                                                       : false;

                if (is_taken_as_count == false)
                {
                    const size_t end_call_index = segment.first_call_index + segment.n_calls;

                    for (size_t n_call = segment.first_call_index;
                                n_call < end_call_index;
                              ++n_call)
                    {
                        const GLRecordedCall& recorded_call = list_ptr->call_vec.at(n_call);

                        call.arg_in_vec = recorded_call.arg_in_vec;
                        call.func       = recorded_call.func;

                        in_call_func(call,
                                     list_ptr->workload);
                    }
                }
            }

            --m_list_depth;
        }
    }
}

void Analysis::APIDumpAnalysis::Frontends::GLListHandler::handle_delete_lists(const Capture::APIDumpLoader::DumpedAPICall& in_call)
{
    std::array<int32_t, 2> list_array = {};

    if (GLArgumentReader::read_arguments(in_call,
                                         &list_array) )
    {
        const int32_t first_list = list_array.at(0);
        const int32_t n_lists    = list_array.at(1);

        for (int32_t n_list = 0;
                     n_list < n_lists;
                   ++n_list)
        {
            m_display_list_map.erase (static_cast<uint32_t>(first_list + n_list) );
            m_generated_list_set.erase(static_cast<uint32_t>(first_list + n_list) );
        }
    }
    else
    {
        m_n_unfollowed_calls++;
    }
}

void Analysis::APIDumpAnalysis::Frontends::GLListHandler::handle_end_list(GLContextState* inout_state_ptr)
{
    GLListRecording& recording = inout_state_ptr->list_recording;

    if (recording.list_ptr != nullptr)
    {
        build_segments(recording.list_ptr.get() );

        m_display_list_map[recording.list_number] = recording.list_ptr;

        recording = GLListRecording();
    }
    else
    {
        m_n_unfollowed_calls++;
    }
}

void Analysis::APIDumpAnalysis::Frontends::GLListHandler::handle_gen_lists(const Capture::APIDumpLoader::DumpedAPICall& in_call)
{
    std::array<int32_t, 1> range_array   = {};
    uint32_t               first_list    = 0;
    bool                   is_first_read = false;
    const bool             is_range_read = GLArgumentReader::read_arguments(in_call,
                                                                            &range_array);

    if (is_range_read)
    {
        if (in_call.returned_value_ptr != nullptr)
        {
            is_first_read = APIInterceptor::read_number(*in_call.returned_value_ptr,
                                                        &first_list);
        }
    }

    if (is_first_read == false)
    {
        m_n_unfollowed_calls++;
    }
    else
    if (first_list != 0)
    {
        /* A call that fails returns 0 and generates nothing. */
        for (int32_t n_list = 0;
                     n_list < range_array.at(0);
                   ++n_list)
        {
            m_generated_list_set.insert(first_list + static_cast<uint32_t>(n_list) );
        }
    }
}

void Analysis::APIDumpAnalysis::Frontends::GLListHandler::handle_new_list(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                          GLContextState*                              inout_state_ptr)
{
    constexpr uint32_t COMPILE             = 0x1300;
    constexpr uint32_t COMPILE_AND_EXECUTE = 0x1301;

    std::array<uint32_t, 2> list_array  = {};
    bool                    is_followed = false;

    if (GLArgumentReader::read_arguments(in_call,
                                         &list_array) )
    {
        const uint32_t mode = list_array.at(1);

        /* The calls made while a list is being recorded are stored in the list. They are executed as well only if the mode says so. */
        if (mode == COMPILE ||
            mode == COMPILE_AND_EXECUTE)
        {
            GLListRecording& recording = inout_state_ptr->list_recording;

            recording.is_executing = (mode == COMPILE_AND_EXECUTE);
            recording.list_number  = list_array.at(0);
            recording.list_ptr     = std::make_shared<GLDisplayList>();
            is_followed            = true;
        }
    }

    if (is_followed == false)
    {
        m_n_unfollowed_calls++;
    }
}

void Analysis::APIDumpAnalysis::Frontends::GLListHandler::record_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                      const Capture::APIDumpLoader::Workload&      in_workload,
                                                                      GLContextState*                              inout_state_ptr)
{
    const GLListEyeDependence call_dependence = get_call_eye_dependence(in_call.func,
                                                                        in_call.arg_in_vec);
    const auto                kind            = Analysis::APIDumpIndex::GLFunctionClassifier::get_kind(in_call.func);
    GLDisplayList*            list_ptr        = inout_state_ptr->list_recording.list_ptr.get();

    list_ptr->eye_dependence = GLListClassifier::combine(list_ptr->eye_dependence,
                                                         call_dependence);

    /* The front end does nothing with the values for the vertices that follow. Stored, they would come between the vertex calls and break up their runs. */
    if (kind != Analysis::APIDumpIndex::GLFunctionKind::CURRENT_VALUE)
    {
        GLRecordedCall recorded_call;

        recorded_call.arg_in_vec = in_call.arg_in_vec;
        recorded_call.func       = in_call.func;

        /* The workload that holds the call is released before the list is called, so that the list keeps the data of the call itself. */
        for (auto& argument : recorded_call.arg_in_vec)
        {
            if (argument.type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
            {
                const auto chunk_ptr = Capture::APIDumpLoader::get_data_chunk_ptr(in_workload,
                                                                                  argument.get_data_chunk_id() );

                if (chunk_ptr != nullptr)
                {
                    const uint32_t chunk_id = static_cast<uint32_t>(list_ptr->workload.data_chunk_ptr_vec.size() );

                    list_ptr->workload.data_chunk_ptr_vec.emplace_back(new Capture::APIDumpLoader::DataChunk(*chunk_ptr) );

                    argument = APIInterceptor::APIFunctionArgument::create_data_chunk_id(chunk_id);
                }
                else
                {
                    /* The data is missing. The argument is not a chunk, so it cannot be mistaken for another chunk of the list. */
                    argument = APIInterceptor::APIFunctionArgument::create_void_ptr(nullptr);
                }
            }
        }

        list_ptr->call_vec.push_back(std::move(recorded_call) );
    }
}
