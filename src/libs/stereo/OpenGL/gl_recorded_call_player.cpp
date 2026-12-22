/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/OpenGL/gl_recorded_call_player.h"

#include "common/macros.h"

bool Stereo::OpenGL::GLRecordedCallPlayer::find_layout(const APIInterceptor::APIFunction& in_function,
                                                       RecordedCallLayout*                out_layout_ptr)
{
    bool result = true;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_GL_GLCOLOR3F:     *out_layout_ptr = {false, RecordedCallKind::COLOR3,    3}; break;
        case APIInterceptor::APIFUNCTION_GL_GLCOLOR3FV:    *out_layout_ptr = {true,  RecordedCallKind::COLOR3,    3}; break;
        case APIInterceptor::APIFUNCTION_GL_GLCOLOR4F:     *out_layout_ptr = {false, RecordedCallKind::COLOR4,    4}; break;
        case APIInterceptor::APIFUNCTION_GL_GLCOLOR4FV:    *out_layout_ptr = {true,  RecordedCallKind::COLOR4,    4}; break;
        case APIInterceptor::APIFUNCTION_GL_GLNORMAL3F:    *out_layout_ptr = {false, RecordedCallKind::NORMAL3,   3}; break;
        case APIInterceptor::APIFUNCTION_GL_GLNORMAL3FV:   *out_layout_ptr = {true,  RecordedCallKind::NORMAL3,   3}; break;
        case APIInterceptor::APIFUNCTION_GL_GLTEXCOORD2F:  *out_layout_ptr = {false, RecordedCallKind::TEXCOORD2, 2}; break;
        case APIInterceptor::APIFUNCTION_GL_GLTEXCOORD2FV: *out_layout_ptr = {true,  RecordedCallKind::TEXCOORD2, 2}; break;
        case APIInterceptor::APIFUNCTION_GL_GLVERTEX2F:    *out_layout_ptr = {false, RecordedCallKind::VERTEX2,   2}; break;
        case APIInterceptor::APIFUNCTION_GL_GLVERTEX2FV:   *out_layout_ptr = {true,  RecordedCallKind::VERTEX2,   2}; break;
        case APIInterceptor::APIFUNCTION_GL_GLVERTEX3F:    *out_layout_ptr = {false, RecordedCallKind::VERTEX3,   3}; break;
        case APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV:   *out_layout_ptr = {true,  RecordedCallKind::VERTEX3,   3}; break;

        default:
        {
            result = false;

            break;
        }
    }

    return result;
}

bool Stereo::OpenGL::GLRecordedCallPlayer::is_vertex(const RecordedCallKind& in_kind)
{
    return (in_kind == RecordedCallKind::VERTEX2 ||
            in_kind == RecordedCallKind::VERTEX3);
}

void Stereo::OpenGL::GLRecordedCallPlayer::play(const GLVertexFunctions& in_functions,
                                                const RecordedCall*      in_calls_ptr,
                                                const size_t&            in_n_calls)
{
    for (size_t n_call = 0;
                n_call < in_n_calls;
              ++n_call)
    {
        const RecordedCall& call = in_calls_ptr[n_call];

        const float* value_ptr = call.value_fp32vec4.data();

        switch (call.kind)
        {
            case RecordedCallKind::COLOR3:
            {
                in_functions.color3f_func_ptr(value_ptr[0], value_ptr[1], value_ptr[2]);

                break;
            }

            case RecordedCallKind::COLOR4:
            {
                in_functions.color4f_func_ptr(value_ptr[0], value_ptr[1], value_ptr[2], value_ptr[3]);

                break;
            }

            case RecordedCallKind::NORMAL3:
            {
                in_functions.normal3f_func_ptr(value_ptr[0], value_ptr[1], value_ptr[2]);

                break;
            }

            case RecordedCallKind::TEXCOORD2:
            {
                in_functions.tex_coord2f_func_ptr(value_ptr[0], value_ptr[1]);

                break;
            }

            case RecordedCallKind::VERTEX2:
            {
                in_functions.vertex2f_func_ptr(value_ptr[0], value_ptr[1]);

                break;
            }

            case RecordedCallKind::VERTEX3:
            {
                in_functions.vertex3f_func_ptr(value_ptr[0], value_ptr[1], value_ptr[2]);

                break;
            }

            default:
            {
                AI_FAIL_UNSUPPORTED(call.kind);

                break;
            }
        }
    }
}
