/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "gl_block_recorder.h"

#include "gl_driver_functions.h"
#include "stereo/OpenGL/gl_recorded_call_player.h"

Stereo::ConverterDLL::GLBlockRecorder::GLBlockRecorder()
    :m_mode(0)
{
    /* Stub */
}

void Stereo::ConverterDLL::GLBlockRecorder::add(const Stereo::OpenGL::RecordedCallKind& in_kind,
                                                const std::array<float, 4>&             in_value_fp32vec4)
{
    Stereo::OpenGL::RecordedCall call;

    call.kind           = in_kind;
    call.value_fp32vec4 = in_value_fp32vec4;

    m_call_vec.push_back(call);
}

void Stereo::ConverterDLL::GLBlockRecorder::begin(const uint32_t& in_mode)
{
    m_call_vec.clear();

    m_mode = in_mode;
}

const std::vector<Stereo::OpenGL::RecordedCall>& Stereo::ConverterDLL::GLBlockRecorder::get_calls() const
{
    return m_call_vec;
}

uint32_t Stereo::ConverterDLL::GLBlockRecorder::get_mode() const
{
    return m_mode;
}

void Stereo::ConverterDLL::GLBlockRecorder::play() const
{
    play_block(m_mode,
               m_call_vec.data(),
               m_call_vec.size() );
}

void Stereo::ConverterDLL::GLBlockRecorder::play_block(const uint32_t&                     in_mode,
                                                       const Stereo::OpenGL::RecordedCall* in_calls_ptr,
                                                       const size_t&                       in_n_calls)
{
    const auto& driver = GLDriverFunctions::get();

    driver.begin_func_ptr(in_mode);

    play_span(in_calls_ptr,
              in_n_calls);

    driver.end_func_ptr();
}

void Stereo::ConverterDLL::GLBlockRecorder::play_calls() const
{
    play_span(m_call_vec.data(),
              m_call_vec.size() );
}

void Stereo::ConverterDLL::GLBlockRecorder::play_span(const Stereo::OpenGL::RecordedCall* in_calls_ptr,
                                                      const size_t&                       in_n_calls)
{
    const auto& functions = get_vertex_functions();

    Stereo::OpenGL::GLRecordedCallPlayer::play(functions,
                                               in_calls_ptr,
                                               in_n_calls);
}

const Stereo::OpenGL::GLVertexFunctions& Stereo::ConverterDLL::GLBlockRecorder::get_vertex_functions()
{
    static const Stereo::OpenGL::GLVertexFunctions result = []()
    {
        const auto&                       driver = GLDriverFunctions::get();
        Stereo::OpenGL::GLVertexFunctions functions;

        functions.color3f_func_ptr     = driver.color3f_func_ptr;
        functions.color4f_func_ptr     = driver.color4f_func_ptr;
        functions.normal3f_func_ptr    = driver.normal3f_func_ptr;
        functions.tex_coord2f_func_ptr = driver.tex_coord2f_func_ptr;
        functions.vertex2f_func_ptr    = driver.vertex2f_func_ptr;
        functions.vertex3f_func_ptr    = driver.vertex3f_func_ptr;

        return functions;
    }();

    return result;
}
