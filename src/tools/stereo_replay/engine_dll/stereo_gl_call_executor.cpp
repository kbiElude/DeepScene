/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/OpenGL/gl_matrix_math.h"
#include "capture/api_dump_names/function_names.h"
#include "common/api_function_argument.h"
#include "gl_texture_parameter_cache.h"
#include "object_remapper.h"
#include "stereo_gl_call_executor.h"
#include "stereo/OpenGL/gl_recorded_call_player.h"
#include "stereo/OpenGL/gl_render_target_operations.h"
#include <algorithm>
#include <string.h>
#include <vector>
#include <Windows.h>

const unsigned int Stereo::Replay::EngineDLL::StereoGLCallExecutor::TEXTURE_2D         = 0x0DE1;
const unsigned int Stereo::Replay::EngineDLL::StereoGLCallExecutor::TEXTURE_BINDING_2D = 0x8069;

Stereo::Replay::EngineDLL::StereoGLCallExecutor::StereoGLCallExecutor(::Replay::ReplayEngineDLL::ObjectRemapper* in_remapper_ptr)
    :GLCallExecutor        (in_remapper_ptr),
     m_eye                 (Analysis::Recipe::Eye::LEFT),
     m_has_vertex_functions(false),
     m_is_replicating      (false),
     m_n_executions        (1),
     m_remapper_ptr        (in_remapper_ptr)
{
    /* Stub */
}

void Stereo::Replay::EngineDLL::StereoGLCallExecutor::apply_eye()
{
    constexpr unsigned int ACTIVE_TEXTURE    = 0x84E0;
    constexpr unsigned int MAX_TEXTURE_UNITS = 0x84E2;
    constexpr unsigned int TEXTURE0          = 0x84C0;

    /* Only the first MAX_N_UNITS texture units are checked, because programs written for fixed-function GL do not use more. */
    constexpr int MAX_N_UNITS = 8;

    PFNACTIVETEXTUREPROC active_texture_func_ptr = nullptr;
    PFNBINDTEXTUREPROC   bind_func_ptr           = nullptr;
    PFNGETINTEGERVPROC   get_integerv_func_ptr   = nullptr;
    int                  active_unit             = 0;
    int                  n_units                 = 1;

    /* Nothing has a copy per eye (every program that is not OpenGL, and many that are): nothing is looked up. */
    if (m_twin_map.empty() )
    {
        goto end;
    }

    active_texture_func_ptr = reinterpret_cast<PFNACTIVETEXTUREPROC>(get_proc_ptr("glActiveTexture") );
    bind_func_ptr           = reinterpret_cast<PFNBINDTEXTUREPROC>   (get_proc_ptr("glBindTexture") );
    get_integerv_func_ptr   = reinterpret_cast<PFNGETINTEGERVPROC>   (get_proc_ptr("glGetIntegerv") );

    /* Map the program's texture names to the copies of the current eye. */
    for (const auto& twin_pair : m_twin_map)
    {
        m_remapper_ptr->add(::Replay::ReplayEngineDLL::ObjectKind::TEXTURE,
                            twin_pair.first,
                            (m_eye == Analysis::Recipe::Eye::RIGHT) ? twin_pair.second.right_live_name
                                                                    : twin_pair.second.left_live_name);
    }

    if (::wglGetCurrentContext() == nullptr ||
        bind_func_ptr            == nullptr ||
        get_integerv_func_ptr    == nullptr)
    {
        goto end;
    }

    /* Each unit still has the previous eye's copy bound. Bind the copy of the current eye in its place. */
    if (active_texture_func_ptr != nullptr)
    {
        get_integerv_func_ptr(ACTIVE_TEXTURE,
                             &active_unit);
        get_integerv_func_ptr(MAX_TEXTURE_UNITS,
                             &n_units);

        n_units = (std::min)((std::max)(n_units,
                                        1),
                             MAX_N_UNITS);
    }

    for (int n_unit = 0;
             n_unit < n_units;
           ++n_unit)
    {
        int bound_name = 0;

        if (active_texture_func_ptr != nullptr)
        {
            active_texture_func_ptr(TEXTURE0 + static_cast<unsigned int>(n_unit) );
        }

        get_integerv_func_ptr(TEXTURE_BINDING_2D,
                             &bound_name);

        for (const auto& twin_pair : m_twin_map)
        {
            if (bound_name == static_cast<int>(twin_pair.second.left_live_name)  ||
                bound_name == static_cast<int>(twin_pair.second.right_live_name) )
            {
                bind_func_ptr(TEXTURE_2D,
                              (m_eye == Analysis::Recipe::Eye::RIGHT) ? twin_pair.second.right_live_name
                                                                      : twin_pair.second.left_live_name);

                break;
            }
        }
    }

    if (active_texture_func_ptr != nullptr)
    {
        active_texture_func_ptr(static_cast<unsigned int>(active_unit) );
    }

end:
    return;
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::changes_bound_texture(const APIInterceptor::APIFunction& in_function)
{
    static const char* const prefix_ptr_array[] =
    {
        "glCompressedTexImage",
        "glCompressedTexSubImage",
        "glCopyTexImage",
        "glCopyTexSubImage",
        "glGenerateMipmap",
        "glTexImage",
        "glTexParameter",
        "glTexStorage",
        "glTexSubImage"
    };

    /* Built once, by function: the answer depends on the function alone, and this is asked for every call. */
    static const std::vector<bool> is_changing_vec = [&]()
    {
        std::vector<bool> result_vec(static_cast<size_t>(APIInterceptor::APIFUNCTION_COUNT),
                                     false);

        for (size_t n_function = 0;
                    n_function < result_vec.size();
                  ++n_function)
        {
            const char* name_ptr = Capture::APIDumpNames::get_function_name(static_cast<APIInterceptor::APIFunction>(n_function) );

            for (const char* prefix_ptr : prefix_ptr_array)
            {
                if (name_ptr != nullptr                   &&
                    ::strncmp(name_ptr,
                              prefix_ptr,
                              ::strlen(prefix_ptr) ) == 0)
                {
                    result_vec.at(n_function) = true;

                    break;
                }
            }
        }

        return result_vec;
    }();

    const size_t index = static_cast<size_t>(in_function);

    return (index < is_changing_vec.size() &&
            is_changing_vec.at(index) );
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::execute(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                              const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                              std::string*                                   out_error_ptr)
{
    std::vector<std::pair<uint32_t, uint32_t> > other_copy_vec; /* the dumped name and the live name of the other eye's copy of each texture that is deleted */
    bool                                        result = false;

    /* A call that is replicated for the other eye is executed as it is, without any further per-eye handling. */
    if (m_is_replicating)
    {
        result = GLCallExecutor::execute(in_call,
                                         in_chunk_source,
                                         out_error_ptr);

        goto end;
    }

    /* Deleting a texture that has a copy per eye also deletes the other eye's copy. The call itself deletes the copy of the current
     * eye, and the remapper forgets it. Remember the other copies now and delete them after the call.
     */
    if (in_call.func == APIInterceptor::APIFUNCTION_GL_GLDELETETEXTURES &&
        m_twin_map.empty() == false                                     &&
        in_call.arg_in_vec.size() > 1                                   &&
        in_call.arg_in_vec.at(1).type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
    {
        const auto* chunk_ptr = in_chunk_source.get_data_chunk_ptr(in_call.arg_in_vec.at(1).get_data_chunk_id() );

        for (size_t n_name = 0;
                    chunk_ptr != nullptr                                       &&
                    (n_name + 1) * sizeof(uint32_t) <= chunk_ptr->size();
                  ++n_name)
        {
            uint32_t dumped_name = 0;

            ::memcpy(&dumped_name,
                     chunk_ptr->data() + n_name * sizeof(uint32_t),
                     sizeof(uint32_t) );

            const auto twin_iterator = m_twin_map.find(dumped_name);

            if (twin_iterator != m_twin_map.end() )
            {
                other_copy_vec.push_back({dumped_name,
                                          (m_eye == Analysis::Recipe::Eye::RIGHT) ? twin_iterator->second.left_live_name
                                                                                  : twin_iterator->second.right_live_name});
            }
        }
    }

    result = GLCallExecutor::execute(in_call,
                                     in_chunk_source,
                                     out_error_ptr);

    if (result == false)
    {
        goto end;
    }

    if (other_copy_vec.empty() == false)
    {
        const auto delete_func_ptr = reinterpret_cast<PFNDELETETEXTURESPROC>(get_proc_ptr("glDeleteTextures") );

        for (const auto& other_copy : other_copy_vec)
        {
            if (delete_func_ptr != nullptr)
            {
                delete_func_ptr(1,
                               &other_copy.second);
            }

            m_twin_map.erase(other_copy.first);
        }
    }
    else
    if (changes_bound_texture(in_call.func) &&
        ::wglGetCurrentContext() != nullptr &&
        get_proc_ptr("glGetIntegerv") != nullptr)
    {
        const auto get_integerv_func_ptr = reinterpret_cast<PFNGETINTEGERVPROC>(get_proc_ptr("glGetIntegerv") );

        int      bound_name   = 0;
        uint64_t dumped_value = 0;
        bool     has_dumped   = false;

        get_integerv_func_ptr(TEXTURE_BINDING_2D,
                             &bound_name);

        /* The bound texture is either a copy of a texture that has a copy per eye, or an ordinary texture of the program. */
        for (const auto& twin_pair : m_twin_map)
        {
            if (static_cast<uint32_t>(bound_name) == twin_pair.second.left_live_name ||
                static_cast<uint32_t>(bound_name) == twin_pair.second.right_live_name)
            {
                dumped_value = twin_pair.first;
                has_dumped   = true;

                break;
            }
        }

        if (has_dumped == false &&
            bound_name != 0)
        {
            has_dumped = m_remapper_ptr->find_dumped(::Replay::ReplayEngineDLL::ObjectKind::TEXTURE,
                                                     static_cast<uint64_t>(bound_name),
                                                    &dumped_value);
        }

        if (has_dumped                             &&
            m_twin_map.count(static_cast<uint32_t>(dumped_value) ) == 0 &&
            m_per_eye_predicate                    &&
            m_per_eye_predicate(dumped_value) )
        {
            make_twin(static_cast<uint32_t>(dumped_value),
                      static_cast<uint32_t>(bound_name) );
        }

        if (has_dumped                             &&
            m_n_executions == 1                    &&
            m_twin_map.count(static_cast<uint32_t>(dumped_value) ) != 0)
        {
            result = replicate_for_other_eye(in_call,
                                             in_chunk_source,
                                             static_cast<uint32_t>(dumped_value),
                                             out_error_ptr);
        }
    }

end:
    return result;
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::execute_vertex_span(const Stereo::OpenGL::RecordedCall* in_calls_ptr,
                                                                          const size_t&                       in_n_calls,
                                                                          std::string*                        out_error_ptr)
{
    bool result = false;

    if (::wglGetCurrentContext() == nullptr)
    {
        *out_error_ptr = "Vertices are given while no GL context is current.";

        goto end;
    }

    /* The driver is asked once, as for the other functions. */
    if (m_has_vertex_functions == false)
    {
        m_has_vertex_functions = find_vertex_functions(&m_vertex_functions);
    }

    if (m_has_vertex_functions == false)
    {
        *out_error_ptr = "The driver does not have all of the functions that give vertices.";

        goto end;
    }

    Stereo::OpenGL::GLRecordedCallPlayer::play(m_vertex_functions,
                                               in_calls_ptr,
                                               in_n_calls);

    result = true;

end:
    return result;
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::find_render_target_functions(Stereo::OpenGL::GLRenderTargetFunctions* out_functions_ptr)
{
    typedef Stereo::OpenGL::GLRenderTargetFunctions Functions;

    auto& result = *out_functions_ptr;

    result.bind_framebuffer_func_ptr         = reinterpret_cast<Functions::BindFramebufferFunc>        (get_proc_ptr("glBindFramebuffer") );
    result.bind_renderbuffer_func_ptr        = reinterpret_cast<Functions::BindRenderbufferFunc>       (get_proc_ptr("glBindRenderbuffer") );
    result.blit_framebuffer_func_ptr         = reinterpret_cast<Functions::BlitFramebufferFunc>        (get_proc_ptr("glBlitFramebuffer") );
    result.check_framebuffer_status_func_ptr = reinterpret_cast<Functions::CheckFramebufferStatusFunc> (get_proc_ptr("glCheckFramebufferStatus") );
    result.delete_framebuffers_func_ptr      = reinterpret_cast<Functions::DeleteFramebuffersFunc>     (get_proc_ptr("glDeleteFramebuffers") );
    result.delete_renderbuffers_func_ptr     = reinterpret_cast<Functions::DeleteRenderbuffersFunc>    (get_proc_ptr("glDeleteRenderbuffers") );
    result.disable_func_ptr                  = reinterpret_cast<Functions::DisableFunc>                (get_proc_ptr("glDisable") );
    result.enable_func_ptr                   = reinterpret_cast<Functions::EnableFunc>                 (get_proc_ptr("glEnable") );
    result.framebuffer_renderbuffer_func_ptr = reinterpret_cast<Functions::FramebufferRenderbufferFunc>(get_proc_ptr("glFramebufferRenderbuffer") );
    result.gen_framebuffers_func_ptr         = reinterpret_cast<Functions::GenFramebuffersFunc>        (get_proc_ptr("glGenFramebuffers") );
    result.gen_renderbuffers_func_ptr        = reinterpret_cast<Functions::GenRenderbuffersFunc>       (get_proc_ptr("glGenRenderbuffers") );
    result.get_integerv_func_ptr             = reinterpret_cast<Functions::GetIntegervFunc>            (get_proc_ptr("glGetIntegerv") );
    result.is_enabled_func_ptr               = reinterpret_cast<Functions::IsEnabledFunc>              (get_proc_ptr("glIsEnabled") );
    result.pixel_storei_func_ptr             = reinterpret_cast<Functions::PixelStoreiFunc>            (get_proc_ptr("glPixelStorei") );
    result.read_pixels_func_ptr              = reinterpret_cast<Functions::ReadPixelsFunc>             (get_proc_ptr("glReadPixels") );
    result.renderbuffer_storage_func_ptr     = reinterpret_cast<Functions::RenderbufferStorageFunc>    (get_proc_ptr("glRenderbufferStorage") );

    return (result.bind_framebuffer_func_ptr         != nullptr &&
            result.bind_renderbuffer_func_ptr        != nullptr &&
            result.check_framebuffer_status_func_ptr != nullptr &&
            result.delete_framebuffers_func_ptr      != nullptr &&
            result.delete_renderbuffers_func_ptr     != nullptr &&
            result.disable_func_ptr                  != nullptr &&
            result.enable_func_ptr                   != nullptr &&
            result.framebuffer_renderbuffer_func_ptr != nullptr &&
            result.gen_framebuffers_func_ptr         != nullptr &&
            result.gen_renderbuffers_func_ptr        != nullptr &&
            result.get_integerv_func_ptr             != nullptr &&
            result.is_enabled_func_ptr               != nullptr &&
            result.pixel_storei_func_ptr             != nullptr &&
            result.read_pixels_func_ptr              != nullptr &&
            result.renderbuffer_storage_func_ptr     != nullptr);
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::find_vertex_functions(Stereo::OpenGL::GLVertexFunctions* out_functions_ptr)
{
    typedef Stereo::OpenGL::GLVertexFunctions Functions;

    auto& result = *out_functions_ptr;

    result.color3f_func_ptr     = reinterpret_cast<Functions::Color3fFunc>   (get_proc_ptr("glColor3f") );
    result.color4f_func_ptr     = reinterpret_cast<Functions::Color4fFunc>   (get_proc_ptr("glColor4f") );
    result.normal3f_func_ptr    = reinterpret_cast<Functions::Normal3fFunc>  (get_proc_ptr("glNormal3f") );
    result.tex_coord2f_func_ptr = reinterpret_cast<Functions::TexCoord2fFunc>(get_proc_ptr("glTexCoord2f") );
    result.vertex2f_func_ptr    = reinterpret_cast<Functions::Vertex2fFunc>  (get_proc_ptr("glVertex2f") );
    result.vertex3f_func_ptr    = reinterpret_cast<Functions::Vertex3fFunc>  (get_proc_ptr("glVertex3f") );

    return (result.color3f_func_ptr     != nullptr &&
            result.color4f_func_ptr     != nullptr &&
            result.normal3f_func_ptr    != nullptr &&
            result.tex_coord2f_func_ptr != nullptr &&
            result.vertex2f_func_ptr    != nullptr &&
            result.vertex3f_func_ptr    != nullptr);
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::make_twin(const uint32_t& in_dumped_name,
                                                                const uint32_t& in_live_name)
{
    const auto bind_func_ptr         = reinterpret_cast<PFNBINDTEXTUREPROC>      (get_proc_ptr("glBindTexture") );
    const auto gen_func_ptr          = reinterpret_cast<PFNGENTEXTURESPROC>      (get_proc_ptr("glGenTextures") );
    const auto get_error_func_ptr    = reinterpret_cast<PFNGETERRORPROC>         (get_proc_ptr("glGetError") );
    const auto get_parameter_func_ptr= reinterpret_cast<PFNGETTEXPARAMETERIVPROC>(get_proc_ptr("glGetTexParameteriv") );
    const auto set_parameter_func_ptr= reinterpret_cast<PFNTEXPARAMETERIPROC>    (get_proc_ptr("glTexParameteri") );

    /* The copy takes over the texture parameters that GLTextureParameterCache tracks, so that a call the cache leaves out is also
     * one that the twin would not have changed.
     */
    const auto&      parameter_vec = GLTextureParameterCache::get_cached_parameters();
    const size_t     n_parameters  = parameter_vec.size();
    std::vector<int> value_vec(n_parameters);
    unsigned int     fresh_name    = 0;
    bool             result        = false;
    TextureTwin      twin;

    if (bind_func_ptr          == nullptr ||
        gen_func_ptr           == nullptr ||
        get_parameter_func_ptr == nullptr ||
        set_parameter_func_ptr == nullptr)
    {
        goto end;
    }

    gen_func_ptr(1,
                &fresh_name);

    if (fresh_name == 0)
    {
        goto end;
    }

    /* The parameters are read from the texture that is bound, and set on the copy. */
    for (size_t n_parameter = 0;
                n_parameter < n_parameters;
              ++n_parameter)
    {
        const unsigned int parameter = parameter_vec.at(n_parameter);
        int&               value     = value_vec.at    (n_parameter);

        get_parameter_func_ptr(TEXTURE_2D,
                               parameter,
                              &value);
    }

    bind_func_ptr(TEXTURE_2D,
                  fresh_name);

    for (size_t n_parameter = 0;
                n_parameter < n_parameters;
              ++n_parameter)
    {
        const unsigned int parameter = parameter_vec.at(n_parameter);
        const int          value     = value_vec.at    (n_parameter);

        set_parameter_func_ptr(TEXTURE_2D,
                               parameter,
                               value);
    }

    bind_func_ptr(TEXTURE_2D,
                  in_live_name);

    /* A parameter that the driver does not support leaves a GL error. The program did not cause it, so clear it. */
    while (get_error_func_ptr != nullptr &&
           get_error_func_ptr() != 0)
    {
    }

    twin.left_live_name  = (m_eye == Analysis::Recipe::Eye::RIGHT) ? fresh_name
                                                                   : in_live_name;
    twin.right_live_name = (m_eye == Analysis::Recipe::Eye::RIGHT) ? in_live_name
                                                                   : fresh_name;

    m_twin_map[in_dumped_name] = twin;


    result = true;

end:
    return result;
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::premultiply_view_matrix(const std::array<float, 16>& in_matrix,
                                                                              std::array<float, 16>*       out_previous_matrix_ptr)
{
    constexpr unsigned int MODELVIEW_MATRIX = 0x0BA6;

    bool result = false;

    const auto get_floatv_func_ptr = reinterpret_cast<PFNGETFLOATVPROC>(get_proc_ptr("glGetFloatv") );

    if (::wglGetCurrentContext() != nullptr &&
        get_floatv_func_ptr      != nullptr)
    {
        get_floatv_func_ptr(MODELVIEW_MATRIX,
                            out_previous_matrix_ptr->data() );

        const auto product = Analysis::APIDumpAnalysis::Frontends::GLMatrixMath::multiply(in_matrix,
                                                                                          *out_previous_matrix_ptr);

        result = set_view_matrix(product);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::read_depth(const Stereo::Core::PixelRect& in_picture,
                                                                 std::vector<float>*            out_depth_f32_vec_ptr,
                                                                 std::string*                   out_error_ptr)
{
    (void) in_picture;
    (void) out_error_ptr;

    constexpr unsigned int DRAW_FRAMEBUFFER          = 0x8CA9;
    constexpr unsigned int DRAW_FRAMEBUFFER_BINDING  = 0x8CA6;
    constexpr unsigned int PIXEL_PACK_BUFFER         = 0x88EB;
    constexpr unsigned int PIXEL_PACK_BUFFER_BINDING = 0x88ED;
    constexpr unsigned int READ_FRAMEBUFFER          = 0x8CA8;
    constexpr unsigned int READ_FRAMEBUFFER_BINDING  = 0x8CAA;
    constexpr unsigned int RENDERBUFFER              = 0x8D41;
    constexpr unsigned int RENDERBUFFER_BINDING      = 0x8CA7;
    constexpr uint32_t     RGBA8                     = 0x8058;

    typedef void (APIENTRY* BindBufferFunc)(unsigned int, unsigned int);

    Stereo::OpenGL::GLRenderTargetFunctions functions;
    Stereo::Core::PixelRect                 picture;
    RECT                                    client_rect          = {};
    bool                                    result               = false;
    int                                     saved_draw_framebuffer = 0;
    int                                     saved_pack_buffer      = 0;
    int                                     saved_read_framebuffer = 0;
    int                                     saved_renderbuffer     = 0;

    const auto get_error_func_ptr = reinterpret_cast<PFNGETERRORPROC>(get_proc_ptr("glGetError") );
    const HDC  device             = ::wglGetCurrentDC();

    if (::wglGetCurrentContext() == nullptr ||
        device                   == nullptr ||
        get_error_func_ptr       == nullptr)
    {
        goto end;
    }

    if (find_render_target_functions(&functions) == false)
    {
        goto end;
    }

    /* The picture of the program is what its window shows. */
    if (::GetClientRect(::WindowFromDC(device),
                       &client_rect) == FALSE)
    {
        goto end;
    }

    picture.height = static_cast<uint32_t>(client_rect.bottom - client_rect.top);
    picture.width  = static_cast<uint32_t>(client_rect.right  - client_rect.left);

    if (picture.height == 0 ||
        picture.width  == 0)
    {
        goto end;
    }

    {
        const auto bind_buffer_func_ptr = reinterpret_cast<BindBufferFunc>(get_proc_ptr("glBindBuffer") );

        functions.get_integerv_func_ptr(DRAW_FRAMEBUFFER_BINDING,
                                       &saved_draw_framebuffer);
        functions.get_integerv_func_ptr(READ_FRAMEBUFFER_BINDING,
                                       &saved_read_framebuffer);
        functions.get_integerv_func_ptr(RENDERBUFFER_BINDING,
                                       &saved_renderbuffer);

        /* The depth goes to memory of the replay, not to a buffer of the program. */
        if (bind_buffer_func_ptr != nullptr)
        {
            functions.get_integerv_func_ptr(PIXEL_PACK_BUFFER_BINDING,
                                           &saved_pack_buffer);

            bind_buffer_func_ptr(PIXEL_PACK_BUFFER,
                                 0);
        }

        const bool is_sampler_ready = m_depth_sampler.ensure(functions,
                                                             RGBA8,
                                                             picture);

        if (is_sampler_ready)
        {
            while (get_error_func_ptr() != 0)
            {
                /* Errors of earlier calls are not those of the copy. */
            }

            m_depth_sampler.sample(functions,
                                   0, /* in_source_framebuffer */
                                   picture);

            /* A window whose depth has another format cannot be copied from. */
            if (get_error_func_ptr() == 0)
            {
                out_depth_f32_vec_ptr->resize(static_cast<size_t>(m_depth_sampler.get_width() ) * m_depth_sampler.get_height() );

                m_depth_sampler.read(functions,
                                     out_depth_f32_vec_ptr->data() );

                result = true;
            }
        }

        if (result == false)
        {
            out_depth_f32_vec_ptr->resize(static_cast<size_t>(picture.width) * picture.height);

            functions.bind_framebuffer_func_ptr(READ_FRAMEBUFFER,
                                                0);

            Stereo::OpenGL::GLRenderTargetOperations::read_depth(functions,
                                                                 0, /* in_x */
                                                                 0, /* in_y */
                                                                 picture.width,
                                                                 picture.height,
                                                                 out_depth_f32_vec_ptr->data() );

            result = (get_error_func_ptr() == 0);
        }

        functions.bind_framebuffer_func_ptr (DRAW_FRAMEBUFFER,
                                             static_cast<unsigned int>(saved_draw_framebuffer) );
        functions.bind_framebuffer_func_ptr (READ_FRAMEBUFFER,
                                             static_cast<unsigned int>(saved_read_framebuffer) );
        functions.bind_renderbuffer_func_ptr(RENDERBUFFER,
                                             static_cast<unsigned int>(saved_renderbuffer) );

        if (bind_buffer_func_ptr != nullptr)
        {
            bind_buffer_func_ptr(PIXEL_PACK_BUFFER,
                                 static_cast<unsigned int>(saved_pack_buffer) );
        }
    }

end:
    return result;
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::read_modelview(std::array<float, 16>* out_modelview_f32mat_ptr)
{
    constexpr unsigned int MODELVIEW_MATRIX = 0x0BA6;

    bool result = false;

    const auto get_floatv_func_ptr = reinterpret_cast<PFNGETFLOATVPROC>(get_proc_ptr("glGetFloatv") );

    if (::wglGetCurrentContext() != nullptr &&
        get_floatv_func_ptr      != nullptr)
    {
        get_floatv_func_ptr(MODELVIEW_MATRIX,
                            out_modelview_f32mat_ptr->data() );

        result = true;
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::read_projection(std::array<float, 16>* out_projection_f32mat_ptr)
{
    constexpr unsigned int PROJECTION_MATRIX = 0x0BA7;

    bool result = false;

    const auto get_floatv_func_ptr = reinterpret_cast<PFNGETFLOATVPROC>(get_proc_ptr("glGetFloatv") );

    if (::wglGetCurrentContext() != nullptr &&
        get_floatv_func_ptr      != nullptr)
    {
        get_floatv_func_ptr(PROJECTION_MATRIX,
                            out_projection_f32mat_ptr->data() );

        result = true;
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::read_viewport(Analysis::APIDumpAnalysis::Viewport* out_viewport_ptr)
{
    constexpr unsigned int VIEWPORT = 0x0BA2;

    int  viewport_i32vec4[4] = {};
    bool result              = false;

    const auto get_integerv_func_ptr = reinterpret_cast<PFNGETINTEGERVPROC>(get_proc_ptr("glGetIntegerv") );

    if (::wglGetCurrentContext() != nullptr &&
        get_integerv_func_ptr    != nullptr)
    {
        get_integerv_func_ptr(VIEWPORT,
                              viewport_i32vec4);

        out_viewport_ptr->height = static_cast<float>(viewport_i32vec4[3]);
        out_viewport_ptr->width  = static_cast<float>(viewport_i32vec4[2]);
        out_viewport_ptr->x      = static_cast<float>(viewport_i32vec4[0]);
        out_viewport_ptr->y      = static_cast<float>(viewport_i32vec4[1]);
        result                   = true;
    }

    return result;
}

void Stereo::Replay::EngineDLL::StereoGLCallExecutor::reset()
{
    GLCallExecutor::reset();

    m_twin_map.clear();

    m_has_vertex_functions = false;

    /* Its target went with the context. */
    m_depth_sampler = Stereo::OpenGL::GLDepthSampler();
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::replicate_for_other_eye(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                              const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                              const uint32_t&                                in_dumped_name,
                                                                              std::string*                                   out_error_ptr)
{
    const auto bind_func_ptr = reinterpret_cast<PFNBINDTEXTUREPROC>(get_proc_ptr("glBindTexture") );
    const auto twin_iterator = m_twin_map.find(in_dumped_name);

    bool result = false;

    if (bind_func_ptr == nullptr ||
        twin_iterator == m_twin_map.end() )
    {
        goto end;
    }

    {
        const uint32_t current_name = (m_eye == Analysis::Recipe::Eye::RIGHT) ? twin_iterator->second.right_live_name
                                                                               : twin_iterator->second.left_live_name;
        const uint32_t other_name   = (m_eye == Analysis::Recipe::Eye::RIGHT) ? twin_iterator->second.left_live_name
                                                                               : twin_iterator->second.right_live_name;

        m_is_replicating = true;

        bind_func_ptr(TEXTURE_2D,
                      other_name);

        result = execute(in_call,
                         in_chunk_source,
                         out_error_ptr);

        bind_func_ptr(TEXTURE_2D,
                      current_name);

        m_is_replicating = false;
    }

end:
    return result;
}

void Stereo::Replay::EngineDLL::StereoGLCallExecutor::restore_state()
{
    GLCallExecutor::restore_state();

    /* Restoring the state rebinds the textures the program had bound before, so bind the copies of this eye again. */
    apply_eye();
}

void Stereo::Replay::EngineDLL::StereoGLCallExecutor::set_eye(const Analysis::Recipe::Eye& in_eye)
{
    m_eye = in_eye;

    apply_eye();
}

void Stereo::Replay::EngineDLL::StereoGLCallExecutor::set_n_executions(const uint32_t& in_n_executions)
{
    m_n_executions = in_n_executions;
}

void Stereo::Replay::EngineDLL::StereoGLCallExecutor::set_per_eye_predicate(const PerEyePredicate& in_predicate)
{
    m_per_eye_predicate = in_predicate;
}

bool Stereo::Replay::EngineDLL::StereoGLCallExecutor::set_view_matrix(const std::array<float, 16>& in_matrix)
{
    constexpr unsigned int MATRIX_MODE = 0x0BA0;
    constexpr unsigned int MODELVIEW   = 0x1700;

    int  matrix_mode = 0;
    bool result      = false;

    const auto get_integerv_func_ptr = reinterpret_cast<PFNGETINTEGERVPROC>(get_proc_ptr("glGetIntegerv") );
    const auto load_matrix_func_ptr  = reinterpret_cast<PFNLOADMATRIXFPROC>(get_proc_ptr("glLoadMatrixf") );
    const auto matrix_mode_func_ptr  = reinterpret_cast<PFNMATRIXMODEPROC> (get_proc_ptr("glMatrixMode") );

    if (::wglGetCurrentContext() != nullptr &&
        get_integerv_func_ptr    != nullptr &&
        load_matrix_func_ptr     != nullptr &&
        matrix_mode_func_ptr     != nullptr)
    {
        /* The program may have another matrix stack selected, which stays selected. */
        get_integerv_func_ptr(MATRIX_MODE,
                              &matrix_mode);

        matrix_mode_func_ptr(MODELVIEW);
        load_matrix_func_ptr(in_matrix.data() );
        matrix_mode_func_ptr(static_cast<unsigned int>(matrix_mode) );

        result = true;
    }

    return result;
}
