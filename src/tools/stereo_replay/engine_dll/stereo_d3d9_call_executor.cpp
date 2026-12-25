/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo_d3d9_call_executor.h"

#include "common/argument_reader.h"
#include "common/vtable.h"
#include "overlay_chunk_source.h"
#include <algorithm>
#include <cstring>

Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::StereoD3D9CallExecutor(::Replay::ReplayEngineDLL::ObjectRemapper* in_remapper_ptr)
    :D3D9CallExecutor   (in_remapper_ptr),
     m_has_shader_edits (false),
     m_is_depth_measured(false),
     m_n_frame          (0),
     m_shown_eye        (Analysis::Recipe::Eye::LEFT),
     m_draw_shift_binder(m_shader_table),
     m_eye_call_repeater(m_shader_table)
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
    std::vector<uint32_t> code_word_vec;
    void*                 live_shader_ptr  = nullptr;
    std::vector<uint32_t> patched_word_vec;
    bool                  result           = false;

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

    if (get_created_object(in_call,
                           CREATED_SHADER_ARGUMENT,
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
    std::vector<uint32_t> code_word_vec;
    void*                 live_shader_ptr  = nullptr;
    std::vector<uint32_t> patched_word_vec;
    bool                  result           = false;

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

    if (get_created_object(in_call,
                           CREATED_SHADER_ARGUMENT,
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
    bool result = false;

    const auto make_call_func = [&]()
    {
        return D3D9CallExecutor::execute(in_call,
                                         in_chunk_source,
                                         out_error_ptr);
    };

    /* A call that failed has written nothing. */
    const bool did_succeed = did_call_succeed(in_call);
    const auto function    = (did_succeed) ? in_call.func
                                           : APIInterceptor::APIFUNCTION_COUNT;

    switch (function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR:
        {
            /* Clear(self, Count, pRects, Flags, Color, Z, Stencil) */
            constexpr size_t COUNT_ARGUMENT = 1;
            constexpr size_t FLAGS_ARGUMENT = 3;

            const DWORD    flags        = in_call.arg_in_vec.at(FLAGS_ARGUMENT).get_u32();
            const uint32_t n_rectangles = in_call.arg_in_vec.at(COUNT_ARGUMENT).get_u32();

            result = m_eye_call_repeater.make_clear(make_call_func,
                                                    n_rectangles,
                                                    flags,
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
            result = m_eye_call_repeater.make_draw(make_call_func,
                                                   m_n_frame,
                                                   out_error_ptr);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT:
        {
            /* StretchRect(self, pSourceSurface, pSourceRect, pDestSurface, pDestRect, Filter) */
            constexpr size_t DESTINATION_ARGUMENT           = 3;
            constexpr size_t DESTINATION_RECTANGLE_ARGUMENT = 4;
            constexpr size_t FILTER_ARGUMENT                = 5;
            constexpr size_t SOURCE_ARGUMENT                = 1;
            constexpr size_t SOURCE_RECTANGLE_ARGUMENT      = 2;

            void*       destination_ptr           = nullptr;
            const RECT* destination_rectangle_ptr = nullptr;
            const auto  filter                    = static_cast<Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE>(in_call.arg_in_vec.at(FILTER_ARGUMENT).get_u32() );
            void*       source_ptr                = nullptr;
            const RECT* source_rectangle_ptr      = nullptr;

            result = get_given_object(in_call,
                                      DESTINATION_ARGUMENT,
                                     &destination_ptr,
                                      out_error_ptr);

            if (result)
            {
                result = get_given_object(in_call,
                                          SOURCE_ARGUMENT,
                                         &source_ptr,
                                          out_error_ptr);
            }

            if (result)
            {
                result = get_given_structure(in_call,
                                             in_chunk_source,
                                             DESTINATION_RECTANGLE_ARGUMENT,
                                            &destination_rectangle_ptr,
                                             out_error_ptr);
            }

            if (result)
            {
                result = get_given_structure(in_call,
                                             in_chunk_source,
                                             SOURCE_RECTANGLE_ARGUMENT,
                                            &source_rectangle_ptr,
                                             out_error_ptr);
            }

            if (result)
            {
                result = m_eye_call_repeater.make_copy(make_call_func,
                                                       static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(source_ptr),
                                                       source_rectangle_ptr,
                                                       static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(destination_ptr),
                                                       destination_rectangle_ptr,
                                                       filter,
                                                       m_n_frame,
                                                       out_error_ptr);
            }

            break;
        }

        default:
        {
            result = prepare_unrepeated_call(in_call,
                                             out_error_ptr);

            if (result)
            {
                result = make_call_func();
            }

            if (result     &&
                did_succeed)
            {
                result = follow_call(in_call,
                                     in_chunk_source,
                                     out_error_ptr);
            }

            break;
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

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::follow_call(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                    const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                    std::string*                                   out_error_ptr)
{
    void* object_ptr = nullptr;
    bool  result     = true;

    switch (in_call.func)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
        {
            auto* const device_ptr = static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(get_context().get_device_ptr() );

            result = m_eye_call_repeater.on_device_reset(device_ptr,
                                                         out_error_ptr);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATERENDERTARGET:
        {
            /* CreateOffscreenPlainSurface(self, Width, Height, Format, Pool, ppSurface, pSharedHandle); the others have two arguments more before the surface. */
            constexpr size_t PLAIN_SURFACE_ARGUMENT  = 5;
            constexpr size_t TARGET_SURFACE_ARGUMENT = 7;

            const bool is_plain = (in_call.func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE);

            result = get_created_object(in_call,
                                        (is_plain) ? PLAIN_SURFACE_ARGUMENT
                                                   : TARGET_SURFACE_ARGUMENT,
                                       &object_ptr,
                                        out_error_ptr);

            if (object_ptr != nullptr)
            {
                m_eye_call_repeater.on_surface_created(static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(object_ptr) );
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATETEXTURE:
        {
            /* CreateTexture(self, Width, Height, Levels, Usage, Format, Pool, ppTexture, pSharedHandle) */
            constexpr size_t TEXTURE_ARGUMENT = 7;

            result = get_created_object(in_call,
                                        TEXTURE_ARGUMENT,
                                       &object_ptr,
                                        out_error_ptr);

            if (object_ptr != nullptr)
            {
                m_eye_call_repeater.on_texture_created(static_cast<Interception::Hooks::D3D9::IDirect3DTexture9*>(object_ptr) );
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE:
        {
            /* SetDepthStencilSurface(self, pNewZStencil) */
            result = get_given_object(in_call,
                                      1, /* in_n_argument */
                                     &object_ptr,
                                      out_error_ptr);

            if (result)
            {
                result = m_eye_call_repeater.on_depth_buffer_set(static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(object_ptr),
                                                                 out_error_ptr);
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER:
        {
            /* SetPixelShader(self, pShader) and SetVertexShader(self, pShader) */
            result = get_given_object(in_call,
                                      1, /* in_n_argument */
                                     &object_ptr,
                                      out_error_ptr);

            if (in_call.func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADER)
            {
                m_eye_call_repeater.on_pixel_shader_set(object_ptr);
            }
            else
            {
                m_eye_call_repeater.on_vertex_shader_set(object_ptr);
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF:
        {
            /* SetPixelShaderConstantF(self, StartRegister, pConstantData, Vector4fCount), and SetVertexShaderConstantF() with the same arguments: the dumper adds the data after them. */
            constexpr size_t COUNT_ARGUMENT          = 3;
            constexpr size_t DATA_ARGUMENT           = 4;
            constexpr size_t START_REGISTER_ARGUMENT = 1;

            const Capture::APIDumpLoader::DataChunk* chunk_ptr     = nullptr;
            Analysis::Recipe::ShaderBinding          first_binding;
            const uint32_t                           n_constants   = in_call.arg_in_vec.at(COUNT_ARGUMENT).get_u32();
            const size_t                             n_bytes       = n_constants * sizeof(Analysis::Recipe::ShaderConstantTable::Constant);

            first_binding.index = in_call.arg_in_vec.at(START_REGISTER_ARGUMENT).get_u32();
            first_binding.kind  = (in_call.func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF) ? Analysis::Recipe::ShaderBindingKind::PS_FLOAT_CONSTANT
                                                                                                                             : Analysis::Recipe::ShaderBindingKind::VS_FLOAT_CONSTANT;

            if (in_call.arg_in_vec.size() > DATA_ARGUMENT)
            {
                const auto& data_argument = in_call.arg_in_vec.at(DATA_ARGUMENT);

                if (data_argument.type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
                {
                    chunk_ptr = in_chunk_source.get_data_chunk_ptr(data_argument.get_data_chunk_id() );
                }
            }

            result = (chunk_ptr         != nullptr &&
                      chunk_ptr->size() >= n_bytes);

            if (result)
            {
                m_eye_call_repeater.on_constants_set(first_binding,
                                                     n_constants,
                                                     reinterpret_cast<const float*>(chunk_ptr->data() ) );
            }
            else
            {
                *out_error_ptr = "The workload does not have the constants that the application gave to a shader.";
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERSTATE:
        {
            /* SetRenderState(self, State, Value) */
            const auto  state = static_cast<Interception::Hooks::D3D9::D3DRENDERSTATETYPE>(in_call.arg_in_vec.at(1).get_u32() );
            const DWORD value = in_call.arg_in_vec.at(2).get_u32();

            m_eye_call_repeater.on_render_state_set(state,
                                                    value);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERTARGET:
        {
            /* SetRenderTarget(self, RenderTargetIndex, pRenderTarget) */
            const uint32_t n_target = in_call.arg_in_vec.at(1).get_u32();

            result = get_given_object(in_call,
                                      2, /* in_n_argument */
                                     &object_ptr,
                                      out_error_ptr);

            if (result)
            {
                m_eye_call_repeater.on_render_target_set(n_target,
                                                         static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(object_ptr) );
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT:
        {
            /* SetScissorRect(self, pRect) */
            const RECT* rectangle_ptr = nullptr;

            result = get_given_structure(in_call,
                                         in_chunk_source,
                                         1, /* in_n_argument */
                                        &rectangle_ptr,
                                         out_error_ptr);

            if (rectangle_ptr != nullptr)
            {
                m_eye_call_repeater.on_scissor_set(*rectangle_ptr);
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETTEXTURE:
        {
            /* SetTexture(self, Stage, pTexture) */
            const uint32_t sampler = in_call.arg_in_vec.at(1).get_u32();

            result = get_given_object(in_call,
                                      2, /* in_n_argument */
                                     &object_ptr,
                                      out_error_ptr);

            if (result)
            {
                m_eye_call_repeater.on_texture_set(sampler,
                                                   static_cast<Interception::Hooks::D3D9::IDirect3DBaseTexture9*>(object_ptr) );
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT:
        {
            /* SetViewport(self, pViewport) */
            const Interception::Hooks::D3D9::D3DVIEWPORT9* viewport_ptr = nullptr;

            result = get_given_structure(in_call,
                                         in_chunk_source,
                                         1, /* in_n_argument */
                                        &viewport_ptr,
                                         out_error_ptr);

            if (viewport_ptr != nullptr)
            {
                m_eye_call_repeater.on_viewport_set(*viewport_ptr);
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

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::get_created_object(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                           const size_t&                                in_n_argument,
                                                                           void**                                       out_live_object_ptr_ptr,
                                                                           std::string*                                 out_error_ptr) const
{
    bool result = true;

    *out_live_object_ptr_ptr = nullptr;

    if (in_call.arg_out_vec.size() > in_n_argument)
    {
        result = get_context().get_live_object(in_call.arg_out_vec.at(in_n_argument),
                                               out_live_object_ptr_ptr,
                                               out_error_ptr);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::get_given_object(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                         const size_t&                                in_n_argument,
                                                                         void**                                       out_live_object_ptr_ptr,
                                                                         std::string*                                 out_error_ptr) const
{
    const auto& argument = in_call.arg_in_vec.at(in_n_argument);
    bool        result   = true;

    *out_live_object_ptr_ptr = nullptr;

    if (argument.get_ptr_as_u64() != 0)
    {
        result = get_context().get_live_object(argument,
                                               out_live_object_ptr_ptr,
                                               out_error_ptr);
    }

    return result;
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

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::prepare_unrepeated_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                                std::string*                                 out_error_ptr)
{
    bool result = true;

    switch (in_call.func)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_BEGINSTATEBLOCK:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATESTATEBLOCK:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSTATEBLOCK9_APPLY:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSTATEBLOCK9_CAPTURE:
        {
            *out_error_ptr = "The application uses state blocks. The replay cannot make its draws for both eyes, as the list shader_edits.pixel_shaders of the recipe asks.";
            result         = false;

            break;
        }

        /* ColorFill(self, pSurface, pRect, color) */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_COLORFILL:
        /* UpdateSurface(self, pSourceSurface, pSourceRect, pDestinationSurface, pDestPoint) */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATESURFACE:
        /* UpdateTexture(self, pSourceTexture, pDestinationTexture) */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATETEXTURE:
        {
            constexpr size_t FILLED_ARGUMENT  = 1;
            constexpr size_t SURFACE_ARGUMENT = 3;
            constexpr size_t TEXTURE_ARGUMENT = 2;

            const size_t n_argument  = (in_call.func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_COLORFILL)     ? FILLED_ARGUMENT
                                     : (in_call.func == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATESURFACE) ? SURFACE_ARGUMENT
                                                                                                                         : TEXTURE_ARGUMENT;
            void*        written_ptr = nullptr;

            result = get_given_object(in_call,
                                      n_argument,
                                     &written_ptr,
                                      out_error_ptr);

            if (result)
            {
                result = m_eye_call_repeater.check_unrepeated_write(written_ptr,
                                                                    out_error_ptr);
            }

            break;
        }

        /* The application gets what is bound. */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETTEXTURE:
        {
            result = m_eye_call_repeater.bind_left_copies(out_error_ptr);

            break;
        }

        /* The device cannot be reset while there are objects of the replay on it, and they keep it alive. */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RELEASE:
        {
            uint32_t n_references = 1;

            if (in_call.returned_value_ptr != nullptr)
            {
                APIInterceptor::read_number(*in_call.returned_value_ptr,
                                            &n_references);
            }

            if (n_references == 0)
            {
                m_eye_call_repeater.release();
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
        {
            m_eye_call_repeater.release();

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::read_depth(const Stereo::Core::PixelRect& in_picture,
                                                                   std::vector<float>*            out_depth_f32_vec_ptr,
                                                                   std::string*                   out_error_ptr)
{
    Interception::Hooks::D3D9::D3DSURFACE_DESC          description = {};
    auto* const                                         device_ptr  = static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(get_context().get_device_ptr() );
    Stereo::Core::PixelRect                             picture     = in_picture;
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

    /* The viewport of the application can reach past the depth buffer. */
    picture.x      = (std::min)(picture.x,
                                description.Width);
    picture.y      = (std::min)(picture.y,
                                description.Height);
    picture.height = (std::min)(picture.height,
                                description.Height - picture.y);
    picture.width  = (std::min)(picture.width,
                                description.Width - picture.x);

    result = m_depth_sampler.sample(device_ptr,
                                    texture_ptr,
                                    description.Width,
                                    description.Height,
                                    picture,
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
