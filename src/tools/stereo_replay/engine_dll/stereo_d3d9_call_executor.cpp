/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo_d3d9_call_executor.h"

#include "common/argument_reader.h"
#include "common/vtable.h"
#include "overlay_chunk_source.h"
#include <cstring>

Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::StereoD3D9CallExecutor(::Replay::ReplayEngineDLL::ObjectRemapper* in_remapper_ptr)
    :D3D9CallExecutor     (in_remapper_ptr),
     m_has_shader_edits   (false),
     m_is_depth_measured  (false),
     m_n_frame            (0),
     m_shown_eye          (Analysis::Recipe::Eye::LEFT),
     m_draw_shift_binder  (m_shader_table),
     m_eye_call_repeater  (m_shader_table),
     m_eye_call_dispatcher(m_shader_table,
                          &m_eye_call_repeater)
{
    /* Stub */
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::begin_frame(const float& in_eye_separation,
                                                                    const float& in_convergence_distance)
{
    m_eye_call_repeater.begin_frame(in_eye_separation,
                                    in_convergence_distance);
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::bind_readable_depth(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                            std::string*                                 out_error_ptr)
{
    void* const device_ptr = get_context().get_device_ptr();
    bool        result     = true;

    switch (in_call.func)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE:
        {
            if (device_ptr != nullptr)
            {
                result = m_readable_depth_binder.bind(static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(device_ptr),
                                                      out_error_ptr);
            }

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::create_pixel_shader(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                            const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                            std::string*                                   out_error_ptr)
{
    const ReplayD3D9CallArguments arguments(in_call,
                                            in_chunk_source,
                                            get_context() );
    std::vector<uint32_t>         code_word_vec;
    void*                         live_shader_ptr  = nullptr;
    std::vector<uint32_t>         patched_word_vec;
    bool                          result           = false;

    if (get_code_words(in_call,
                       in_chunk_source,
                      &code_word_vec,
                       out_error_ptr) == false)
    {
        goto end;
    }

    if (m_shader_table.edit_pixel_shader(code_word_vec,
                                        &patched_word_vec,
                                         out_error_ptr) == false)
    {
        goto end;
    }

    if (execute_with_code(in_call,
                          in_chunk_source,
                          patched_word_vec,
                          out_error_ptr) == false)
    {
        goto end;
    }

    if (arguments.get_created_object(CREATED_SHADER_ARGUMENT,
                                    &live_shader_ptr,
                                     out_error_ptr) == false)
    {
        goto end;
    }

    if (live_shader_ptr != nullptr)
    {
        m_shader_table.add_pixel_shader(live_shader_ptr,
                                        code_word_vec);
    }

    result = true;

end:
    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::create_vertex_shader(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                             const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                             std::string*                                   out_error_ptr)
{
    const ReplayD3D9CallArguments arguments(in_call,
                                            in_chunk_source,
                                            get_context() );
    std::vector<uint32_t>         code_word_vec;
    void*                         live_shader_ptr  = nullptr;
    std::vector<uint32_t>         patched_word_vec;
    bool                          result           = false;

    if (get_code_words(in_call,
                       in_chunk_source,
                      &code_word_vec,
                       out_error_ptr) == false)
    {
        goto end;
    }

    if (m_shader_table.edit_vertex_shader(code_word_vec,
                                         &patched_word_vec,
                                          out_error_ptr) == false)
    {
        goto end;
    }

    if (execute_with_code(in_call,
                          in_chunk_source,
                          patched_word_vec,
                          out_error_ptr) == false)
    {
        goto end;
    }

    if (arguments.get_created_object(CREATED_SHADER_ARGUMENT,
                                    &live_shader_ptr,
                                     out_error_ptr) == false)
    {
        goto end;
    }

    if (live_shader_ptr != nullptr)
    {
        m_shader_table.add_vertex_shader(live_shader_ptr,
                                         code_word_vec);
    }

    result = true;

end:
    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::did_call_succeed(const Capture::APIDumpLoader::DumpedAPICall& in_call)
{
    bool    result         = false;
    int32_t returned_value = 0;

    if (in_call.returned_value_ptr != nullptr)
    {
        const bool is_read = APIInterceptor::read_number(*in_call.returned_value_ptr,
                                                         &returned_value);

        result = (is_read             &&
                  returned_value >= 0);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::execute(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                std::string*                                   out_error_ptr)
{
    const bool are_both_eyes_made = makes_both_eyes();
    bool       is_executed        = false;
    bool       result             = true;

    /* The draws for both eyes need the depth buffers of the application, which has made those of its scene so that they can be read. */
    const bool uses_readable_twins = (m_is_depth_measured         &&
                                      are_both_eyes_made == false);

    if (uses_readable_twins                                                                             &&
        in_call.func        == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE)
    {
        /* The application would get the surface of the replay. */
        *out_error_ptr = "The application asks for its depth buffer, which the replay cannot give it while the depth is measured.";
        result         = false;
    }

    if (m_has_shader_edits &&
        result)
    {
        switch (in_call.func)
        {
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEPIXELSHADER:
            {
                is_executed = true;
                result      = create_pixel_shader(in_call,
                                                  in_chunk_source,
                                                  out_error_ptr);

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER:
            {
                is_executed = true;
                result      = create_vertex_shader(in_call,
                                                   in_chunk_source,
                                                   out_error_ptr);

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVEUP:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVE:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVEUP:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWRECTPATCH:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWTRIPATCH:
            {
                auto* const device_ptr = static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(get_context().get_device_ptr() );

                if (device_ptr         != nullptr &&
                    are_both_eyes_made == false)
                {
                    result = m_draw_shift_binder.bind(device_ptr,
                                                      m_eye_shift,
                                                      Stereo::Core::HalfPixelCorrection(), /* in_half_pixel_correction: nothing is enlarged */
                                                      m_n_frame,
                                                      out_error_ptr);
                }

                break;
            }

            /* These can change the constant of the shift, and the shaders. */
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSTATEBLOCK9_APPLY:
            {
                m_draw_shift_binder.on_state_replaced();

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF:
            {
                /* SetPixelShaderConstantF(self, StartRegister, pConstantData, Vector4fCount), and SetVertexShaderConstantF() with the same arguments. */
                constexpr size_t COUNT_ARGUMENT          = 3;
                constexpr size_t START_REGISTER_ARGUMENT = 1;

                const bool     is_of_pixel_shader = (in_call.func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF);
                const uint32_t n_registers        = in_call.arg_in_vec.at(COUNT_ARGUMENT).get_u32         ();
                const uint32_t start_register     = in_call.arg_in_vec.at(START_REGISTER_ARGUMENT).get_u32();

                /* The dispatcher checks this if both eyes are made. */
                if (are_both_eyes_made)
                {
                    result = true;
                }
                else
                if (is_of_pixel_shader)
                {
                    result = m_shader_table.check_pixel_constant_write(start_register,
                                                                       n_registers,
                                                                       m_n_frame,
                                                                       out_error_ptr);
                }
                else
                {
                    result = m_shader_table.check_constant_write(start_register,
                                                                 n_registers,
                                                                 m_n_frame,
                                                                 out_error_ptr);
                }

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADER:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER:
            {
                m_draw_shift_binder.on_shaders_changed();

                break;
            }

            default:
            {
                break;
            }
        }
    }

    if (is_executed == false &&
        result)
    {
        if (are_both_eyes_made)
        {
            result = execute_for_both_eyes(in_call,
                                           in_chunk_source,
                                           out_error_ptr);
        }
        else
        {
            result = D3D9CallExecutor::execute(in_call,
                                               in_chunk_source,
                                               out_error_ptr);
        }
    }

    if (uses_readable_twins &&
        result)
    {
        result = bind_readable_depth(in_call,
                                     out_error_ptr);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::execute_for_both_eyes(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                              const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                              std::string*                                   out_error_ptr)
{
    const ReplayD3D9CallArguments arguments(in_call,
                                            in_chunk_source,
                                            get_context() );
    bool                          result = true;

    const auto make_call_func = [&]()
    {
        return D3D9CallExecutor::execute(in_call,
                                         in_chunk_source,
                                         out_error_ptr);
    };

    /* A call that failed has written nothing. */
    const bool did_succeed = did_call_succeed(in_call);
    auto       kind        = Stereo::D3D9::D3D9EyeCallDispatcher::get_kind(in_call.func);

    if (did_succeed == false                               &&
        kind        == Stereo::D3D9::EyeCallKind::REPEATED)
    {
        kind = Stereo::D3D9::EyeCallKind::UNRELATED;
    }

    if (kind == Stereo::D3D9::EyeCallKind::REPEATED)
    {
        result = m_eye_call_dispatcher.repeat_call(in_call.func,
                                                   arguments,
                                                   make_call_func,
                                                   m_n_frame,
                                                   out_error_ptr);
    }
    else
    {
        if (is_device_given_up(in_call) )
        {
            m_eye_call_repeater.release();
        }

        if (kind == Stereo::D3D9::EyeCallKind::PREPARED)
        {
            result = m_eye_call_dispatcher.prepare_call(in_call.func,
                                                        arguments,
                                                        out_error_ptr);
        }

        if (result)
        {
            result = make_call_func();
        }

        if (result     &&
            did_succeed)
        {
            result = follow_call(in_call,
                                 arguments,
                                 out_error_ptr);
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::execute_with_code(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                          const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                          const std::vector<uint32_t>&                   in_code_word_vec,
                                                                          std::string*                                   out_error_ptr)
{
    const uint8_t* const                    code_ptr     = reinterpret_cast<const uint8_t*>(in_code_word_vec.data() );
    const size_t                            code_n_bytes = in_code_word_vec.size() * sizeof(uint32_t);
    const Capture::APIDumpLoader::DataChunk chunk        (code_ptr,
                                                          code_ptr + code_n_bytes);
    OverlayChunkSource                      overlay      (in_chunk_source);

    overlay.set_chunk(in_call.arg_in_vec.at(CODE_ARGUMENT).get_data_chunk_id(),
                      chunk);

    return D3D9CallExecutor::execute(in_call,
                                     overlay,
                                     out_error_ptr);
}

Interception::Hooks::D3D9::IDirect3DTexture9* Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::find_depth_texture_ptr(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                                                                                        Interception::Hooks::D3D9::D3DSURFACE_DESC*  out_description_ptr) const
{
    Interception::Hooks::D3D9::IDirect3DTexture9* result_ptr = nullptr;

    if (makes_both_eyes() )
    {
        result_ptr = m_eye_call_repeater.find_depth_texture_ptr(out_description_ptr);
    }
    else
    {
        result_ptr = m_readable_depth_binder.find_bound_texture_ptr(in_device_ptr,
                                                                    out_description_ptr);
    }

    return result_ptr;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::follow_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                    const ReplayD3D9CallArguments&               in_arguments,
                                                                    std::string*                                 out_error_ptr)
{
    bool result = true;

    if (in_call.func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE  ||
        in_call.func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET)
    {
        auto* const device_ptr = static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(get_context().get_device_ptr() );

        result = m_eye_call_repeater.on_device_reset(device_ptr,
                                                     out_error_ptr);
    }
    else
    {
        result = m_eye_call_dispatcher.follow_call(in_call.func,
                                                   in_arguments,
                                                   m_n_frame,
                                                   out_error_ptr);
    }

    return result;
}

void* Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::get_back_buffer_ptr(void* in_device_ptr)
{
    auto* result_ptr = static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(D3D9CallExecutor::get_back_buffer_ptr(in_device_ptr) );

    if (result_ptr != nullptr &&
        makes_both_eyes() )
    {
        auto* const eye_surface_ptr = m_eye_call_repeater.get_eye_surface_ptr(result_ptr,
                                                                              m_shown_eye);

        /* The caller releases it. */
        if (eye_surface_ptr != result_ptr)
        {
            APIInterceptor::add_object_reference(eye_surface_ptr);
            APIInterceptor::release_object      (result_ptr);

            result_ptr = eye_surface_ptr;
        }
    }

    return result_ptr;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::get_code_words(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                       const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                       std::vector<uint32_t>*                         out_code_word_vec_ptr,
                                                                       std::string*                                   out_error_ptr)
{
    const Capture::APIDumpLoader::DataChunk* chunk_ptr = nullptr;

    if (in_call.arg_in_vec.size() > CODE_ARGUMENT)
    {
        const auto& code_argument = in_call.arg_in_vec.at(CODE_ARGUMENT);

        if (code_argument.type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
        {
            chunk_ptr = in_chunk_source.get_data_chunk_ptr(code_argument.get_data_chunk_id() );
        }
    }

    if (chunk_ptr != nullptr)
    {
        out_code_word_vec_ptr->resize(chunk_ptr->size() / sizeof(uint32_t) );

        std::memcpy(out_code_word_vec_ptr->data(),
                    chunk_ptr->data            (),
                    out_code_word_vec_ptr->size() * sizeof(uint32_t) );
    }
    else
    {
        *out_error_ptr = "The workload does not have the code of a shader.";
    }

    return (chunk_ptr != nullptr);
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::is_device_given_up(const Capture::APIDumpLoader::DumpedAPICall& in_call)
{
    bool result = (in_call.func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET);

    if (in_call.func               == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RELEASE &&
        in_call.returned_value_ptr != nullptr)
    {
        uint32_t n_references = 1;

        APIInterceptor::read_number(*in_call.returned_value_ptr,
                                    &n_references);

        result = (n_references == 0);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::is_measured_depth_unwritten() const
{
    const bool is_unwritten = m_eye_call_repeater.is_measured_depth_unwritten();
    const bool is_used      = makes_both_eyes();

    return (is_used      &&
            is_unwritten);
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::makes_both_eyes() const
{
    return (m_has_shader_edits                     &&
            m_shader_table.has_pixel_shader_list() );
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::on_frame_presented()
{
    D3D9CallExecutor::on_frame_presented();

    ++m_n_frame;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::read_depth(const Stereo::Core::PixelRect& in_picture,
                                                                   std::vector<float>*            out_depth_f32_vec_ptr,
                                                                   std::string*                   out_error_ptr)
{
    Interception::Hooks::D3D9::D3DSURFACE_DESC          description = {};
    auto* const                                         device_ptr  = static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(get_context().get_device_ptr() );
    bool                                                result      = false;
    Interception::Hooks::D3D9::IDirect3DTexture9*       texture_ptr = nullptr;

    if (device_ptr          == nullptr ||
        m_is_depth_measured == false)
    {
        goto end;
    }

    texture_ptr = find_depth_texture_ptr(device_ptr,
                                        &description);

    if (texture_ptr == nullptr)
    {
        *out_error_ptr = "The device has no depth buffer that can be read at the end of a pass whose depth is to be measured.";

        goto end;
    }

    result = m_depth_sampler.sample(device_ptr,
                                    texture_ptr,
                                    description.Width,
                                    description.Height,
                                    in_picture,
                                    out_error_ptr);

    if (result)
    {
        result = m_depth_sampler.read(out_depth_f32_vec_ptr,
                                      out_error_ptr);
    }

end:
    return result;
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::release_device_objects()
{
    m_depth_sampler.release        ();
    m_readable_depth_binder.release();

    D3D9CallExecutor::release_device_objects();
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::reset()
{
    m_eye_call_repeater.release();

    D3D9CallExecutor::reset();

    m_n_frame = 0;

    m_draw_shift_binder.on_state_replaced();
    m_shader_table.clear                 ();
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::restore_state()
{
    D3D9CallExecutor::restore_state();

    m_draw_shift_binder.on_state_replaced();
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::set_eye_shift(const Core::EyeShift& in_eye_shift)
{
    m_eye_shift = in_eye_shift;
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::set_is_depth_measured(const bool& in_is_depth_measured)
{
    m_is_depth_measured = in_is_depth_measured;
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::set_resolution_policy(const Core::ResolutionPolicy& in_policy)
{
    m_eye_call_repeater.set_resolution_policy(in_policy);
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::set_shader_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set)
{
    m_has_shader_edits = in_edit_set.is_enabled;

    m_draw_shift_binder.on_shaders_changed();
    m_eye_call_repeater.set_edit_set      (in_edit_set);
    m_shader_table.set_edit_set           (in_edit_set);
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::set_shown_eye(const Analysis::Recipe::Eye& in_eye)
{
    m_shown_eye = in_eye;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::take_scene_draw(Analysis::APIDumpAnalysis::DrawProjection* out_projection_ptr,
                                                                        Core::PixelRect*                           out_picture_ptr)
{
    return m_eye_call_repeater.take_scene_draw(out_projection_ptr,
                                               out_picture_ptr);
}
