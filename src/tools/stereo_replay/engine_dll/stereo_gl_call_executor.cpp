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
#include <algorithm>
#include <string.h>
#include <vector>
#include <Windows.h>

const unsigned int Stereo::Replay::EngineDLL::StereoGLCallExecutor::TEXTURE_2D         = 0x0DE1;
const unsigned int Stereo::Replay::EngineDLL::StereoGLCallExecutor::TEXTURE_BINDING_2D = 0x8069;

Stereo::Replay::EngineDLL::StereoGLCallExecutor::StereoGLCallExecutor(::Replay::ReplayEngineDLL::ObjectRemapper* in_remapper_ptr)
    :GLCallExecutor  (in_remapper_ptr),
     m_eye           (Analysis::Recipe::Eye::LEFT),
     m_is_replicating(false),
     m_n_executions  (1),
     m_remapper_ptr  (in_remapper_ptr)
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
