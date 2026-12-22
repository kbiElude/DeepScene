/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "vertex_span_reader.h"

#include "capture/api_dump_loader/api_info.h"
#include "common/argument_reader.h"
#include "stereo/OpenGL/gl_recorded_call_player.h"
#include <string.h>

Stereo::Replay::EngineDLL::VertexSpanReader::VertexSpanReader()
    :m_is_open  (false),
     m_thread_id(0)
{
    /* Stub */
}

void Stereo::Replay::EngineDLL::VertexSpanReader::close()
{
    m_is_open = false;
}

void Stereo::Replay::EngineDLL::VertexSpanReader::on_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                          const bool&                                  in_opens_block)
{
    if (in_opens_block)
    {
        m_is_open   = true;
        m_thread_id = in_call.thread_id;
    }
    else
    if (m_is_open)
    {
        const auto group = Capture::APIDumpLoader::get_api_group(in_call.func);

        /* Another API can make another context current, and a display list that is being made keeps its calls. */
        if (group        != Capture::APIDumpLoader::APIGroup::GL        ||
            in_call.func == APIInterceptor::APIFUNCTION_GL_GLBEGIN      ||
            in_call.func == APIInterceptor::APIFUNCTION_GL_GLEND        ||
            in_call.func == APIInterceptor::APIFUNCTION_GL_GLNEWLIST)
        {
            m_is_open = false;
        }
    }
}

bool Stereo::Replay::EngineDLL::VertexSpanReader::read(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                       const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                       Stereo::OpenGL::RecordedCall*                  out_call_ptr) const
{
    Stereo::OpenGL::RecordedCallLayout layout;
    bool                               result = false;

    if (m_is_open                        &&
        m_thread_id == in_call.thread_id)
    {
        result = Stereo::OpenGL::GLRecordedCallPlayer::find_layout(in_call.func,
                                                                  &layout);
    }

    if (result)
    {
        out_call_ptr->kind           = layout.kind;
        out_call_ptr->value_fp32vec4 = {};

        if (layout.is_vector)
        {
            const Capture::APIDumpLoader::DataChunk* chunk_ptr = nullptr;
            const size_t                             n_bytes   = layout.n_values * sizeof(float);

            if (in_call.arg_in_vec.empty()    == false                                &&
                in_call.arg_in_vec.at(0).type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
            {
                const uint32_t chunk_id = in_call.arg_in_vec.at(0).get_data_chunk_id();

                chunk_ptr = in_chunk_source.get_data_chunk_ptr(chunk_id);
            }

            result = (chunk_ptr         != nullptr &&
                      chunk_ptr->size() >= n_bytes);

            if (result)
            {
                ::memcpy(out_call_ptr->value_fp32vec4.data(),
                         chunk_ptr->data(),
                         n_bytes);
            }
        }
        else
        {
            result = (in_call.arg_in_vec.size() >= layout.n_values);

            for (uint32_t n_value = 0;
                          n_value < layout.n_values && result;
                        ++n_value)
            {
                result = APIInterceptor::read_number(in_call.arg_in_vec.at          (n_value),
                                                    &out_call_ptr->value_fp32vec4.at(n_value) );
            }
        }
    }

    return result;
}
