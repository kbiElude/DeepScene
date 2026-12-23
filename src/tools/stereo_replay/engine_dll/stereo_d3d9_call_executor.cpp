/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo_d3d9_call_executor.h"

#include "analysis/recipe/draw_shift_decider.h"
#include "analysis/recipe/shader_bytecode_patcher.h"
#include "common/vtable.h"
#include "overlay_chunk_source.h"
#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>

Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::StereoD3D9CallExecutor(::Replay::ReplayEngineDLL::ObjectRemapper* in_remapper_ptr)
    :D3D9CallExecutor       (in_remapper_ptr),
     m_is_depth_measured    (false),
     m_is_draw_shift_known  (false),
     m_is_draw_shifted      (true),
     m_n_frame              (0),
     m_needs_drawing_shaders(false)
{
    /* Stub */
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

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::check_constant_write(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                             std::string*                                 out_error_ptr) const
{
    /* SetVertexShaderConstantF(self, StartRegister, pConstantData, Vector4fCount) */
    constexpr size_t COUNT_ARGUMENT          = 3;
    constexpr size_t START_REGISTER_ARGUMENT = 1;

    const uint32_t n_registers    = in_call.arg_in_vec.at(COUNT_ARGUMENT).get_u32         ();
    const uint32_t shift_register = m_edit_set.eye_shift_binding.index;
    const uint32_t start_register = in_call.arg_in_vec.at(START_REGISTER_ARGUMENT).get_u32();

    const bool is_shift_written = (shift_register                  >= start_register &&
                                   shift_register - start_register <  n_registers);

    if (is_shift_written)
    {
        *out_error_ptr = "The application writes the vertex shader constant c"             +
                         std::to_string(shift_register)                                    +
                         " in frame "                                                      +
                         std::to_string(m_n_frame)                                         +
                         ". The recipe needs a register that the application does not use.";
    }

    return (is_shift_written == false);
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::create_pixel_shader(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                            const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                            std::string*                                   out_error_ptr)
{
    std::vector<uint32_t> code_word_vec;
    void*                 live_shader_ptr = nullptr;
    bool                  result          = false;

    if (get_code_words(in_call,
                       in_chunk_source,
                      &code_word_vec,
                       out_error_ptr) == false)
    {
        goto end;
    }

    if (D3D9CallExecutor::execute(in_call,
                                  in_chunk_source,
                                  out_error_ptr) == false)
    {
        goto end;
    }

    if (get_created_shader(in_call,
                          &live_shader_ptr,
                           out_error_ptr) == false)
    {
        goto end;
    }

    /* A new shader can be at the address of one that is gone. */
    if (live_shader_ptr != nullptr)
    {
        m_pixel_shader_hash_map[live_shader_ptr] = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(code_word_vec);
    }

    result = true;

end:
    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::create_vertex_shader(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                             const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                             std::string*                                   out_error_ptr)
{
    uint64_t                              code_hash        = 0;
    std::vector<uint32_t>                 code_word_vec;
    void*                                 live_shader_ptr  = nullptr;
    OverlayChunkSource                    overlay          (in_chunk_source);
    std::string                           patch_error;
    std::vector<uint32_t>                 patched_word_vec;
    bool                                  result           = false;
    const Analysis::Recipe::EditedShader* shader_ptr       = nullptr;

    if (get_code_words(in_call,
                       in_chunk_source,
                      &code_word_vec,
                       out_error_ptr) == false)
    {
        goto end;
    }

    code_hash  = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(code_word_vec);
    shader_ptr = Analysis::Recipe::ShaderBytecodePatcher::find_shader_ptr  (m_edit_set,
                                                                            code_hash);

    if (shader_ptr != nullptr)
    {
        if (Analysis::Recipe::ShaderBytecodePatcher::patch(code_word_vec,
                                                           shader_ptr->edit_vec,
                                                          &patched_word_vec,
                                                          &patch_error) == false)
        {
            *out_error_ptr = "The vertex shader "    +
                             get_hash_text(code_hash) +
                             " cannot be changed: "  +
                             patch_error;

            goto end;
        }

        {
            const uint8_t* const                     patched_code_ptr     = reinterpret_cast<const uint8_t*>(patched_word_vec.data() );
            const size_t                             patched_code_n_bytes = patched_word_vec.size() * sizeof(uint32_t);
            const Capture::APIDumpLoader::DataChunk  patched_chunk        (patched_code_ptr,
                                                                           patched_code_ptr + patched_code_n_bytes);

            overlay.set_chunk(in_call.arg_in_vec.at(CODE_ARGUMENT).get_data_chunk_id(),
                              patched_chunk);
        }
    }

    if (D3D9CallExecutor::execute(in_call,
                                  overlay,
                                  out_error_ptr) == false)
    {
        goto end;
    }

    if (get_created_shader(in_call,
                          &live_shader_ptr,
                           out_error_ptr) == false)
    {
        goto end;
    }

    /* A new shader can be at the address of one that is gone. */
    if (live_shader_ptr != nullptr)
    {
        CreatedVertexShader created_shader;

        created_shader.code_hash         = code_hash;
        created_shader.edited_shader_ptr = shader_ptr;

        m_vertex_shader_map[live_shader_ptr] = created_shader;
        m_needs_drawing_shaders              = (m_needs_drawing_shaders ||
                                                shader_ptr == nullptr);
    }

    result = true;

end:
    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::execute(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                std::string*                                   out_error_ptr)
{
    bool is_executed = false;
    bool result      = true;

    if (m_is_depth_measured                                                                             &&
        in_call.func        == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE)
    {
        /* The application would get the surface of the replay. */
        *out_error_ptr = "The application asks for its depth buffer, which the replay cannot give it while the depth is measured.";
        result         = false;
    }

    if (m_edit_set.is_enabled &&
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
                if (m_is_draw_shift_known == false)
                {
                    result = find_draw_shift(out_error_ptr);
                }

                if (result)
                {
                    result = write_eye_shift(out_error_ptr);
                }

                break;
            }

            /* These can change the constant of the shift, and the shaders. */
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSTATEBLOCK9_APPLY:
            {
                m_is_draw_shift_known = false;

                m_eye_shift_writer.forget();

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF:
            {
                result = check_constant_write(in_call,
                                              out_error_ptr);

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADER:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER:
            {
                m_is_draw_shift_known = false;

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
        result = D3D9CallExecutor::execute(in_call,
                                           in_chunk_source,
                                           out_error_ptr);
    }

    if (m_is_depth_measured &&
        result)
    {
        result = bind_readable_depth(in_call,
                                     out_error_ptr);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::find_draw_shift(std::string* out_error_ptr)
{
    void* const                                        device_ptr        = get_context().get_device_ptr();
    uint64_t                                           pixel_shader_hash = 0;
    Interception::Hooks::D3D9::IDirect3DPixelShader9*  pixel_shader_ptr  = nullptr;
    bool                                               result            = false;
    Interception::Hooks::D3D9::IDirect3DVertexShader9* vertex_shader_ptr = nullptr;

    m_is_draw_shifted = true;

    /* Ask the device: a state block can set the shaders, too. */
    if (m_needs_drawing_shaders &&
        device_ptr != nullptr)
    {
        auto* const typed_device_ptr = static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(device_ptr);

        const auto    get_pixel_shader_func_ptr  = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETPIXELSHADER>(device_ptr,
                                                                                                                                             Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETPIXELSHADER);
        const auto    get_vertex_shader_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETVERTEXSHADER>(device_ptr,
                                                                                                                                              Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVERTEXSHADER);
        const HRESULT pixel_shader_hresult       = get_pixel_shader_func_ptr (typed_device_ptr,
                                                                             &pixel_shader_ptr);
        const HRESULT vertex_shader_hresult      = get_vertex_shader_func_ptr(typed_device_ptr,
                                                                             &vertex_shader_ptr);

        if (pixel_shader_hresult  < 0 ||
            vertex_shader_hresult < 0)
        {
            *out_error_ptr = "The device does not say which shaders it draws with, and the recipe needs to know.";

            goto end;
        }
    }

    {
        const auto pixel_shader_iterator  = m_pixel_shader_hash_map.find(pixel_shader_ptr);
        const auto vertex_shader_iterator = m_vertex_shader_map.find    (vertex_shader_ptr);

        if (pixel_shader_iterator != m_pixel_shader_hash_map.end() )
        {
            pixel_shader_hash = pixel_shader_iterator->second;
        }

        if (vertex_shader_iterator != m_vertex_shader_map.end() )
        {
            const CreatedVertexShader& vertex_shader = vertex_shader_iterator->second;

            if (vertex_shader.edited_shader_ptr == nullptr)
            {
                *out_error_ptr = "A draw of frame "                                       +
                                 std::to_string(m_n_frame)                                +
                                 " uses the vertex shader "                               +
                                 get_hash_text(vertex_shader.code_hash)                   +
                                 ", which is not in the shader_edits list of the recipe.";

                goto end;
            }

            if (Analysis::Recipe::DrawShiftDecider::decide(*vertex_shader.edited_shader_ptr,
                                                           pixel_shader_hash,
                                                          &m_is_draw_shifted) == false)
            {
                *out_error_ptr = "A draw of frame "                                                        +
                                 std::to_string(m_n_frame)                                                 +
                                 " uses the vertex shader "                                                +
                                 get_hash_text(vertex_shader.code_hash)                                    +
                                 " with the pixel shader "                                                 +
                                 get_hash_text(pixel_shader_hash)                                          +
                                 ", which is not in the pixel_shaders list of the shader in the recipe.";

                goto end;
            }
        }
    }

    m_is_draw_shift_known = true;
    result                = true;

end:
    if (pixel_shader_ptr != nullptr)
    {
        APIInterceptor::release_object(pixel_shader_ptr);
    }

    if (vertex_shader_ptr != nullptr)
    {
        APIInterceptor::release_object(vertex_shader_ptr);
    }

    return result;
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

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::get_created_shader(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                           void**                                       out_live_shader_ptr_ptr,
                                                                           std::string*                                 out_error_ptr) const
{
    /* CreatePixelShader(self, pFunction, ppShader) and CreateVertexShader(self, pFunction, ppShader) */
    constexpr size_t SHADER_ARGUMENT = 2;

    bool result = true;

    *out_live_shader_ptr_ptr = nullptr;

    if (in_call.arg_out_vec.size() > SHADER_ARGUMENT)
    {
        result = get_context().get_live_object(in_call.arg_out_vec.at(SHADER_ARGUMENT),
                                               out_live_shader_ptr_ptr,
                                               out_error_ptr);
    }

    return result;
}

std::string Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::get_hash_text(const uint64_t& in_hash)
{
    char text[sizeof("0x0123456789abcdef")];

    std::snprintf(text,
                  sizeof(text),
                  "0x%016" PRIx64,
                  in_hash);

    return text;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::has_shift_by_pixel_shader(const Analysis::Recipe::ShaderEditSet& in_edit_set)
{
    bool result = false;

    for (const auto& shader : in_edit_set.shader_vec)
    {
        result |= (shader.shift_mode == Analysis::Recipe::ShaderShiftMode::BY_PIXEL_SHADER);
    }

    return result;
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
    Stereo::Core::PixelRect                             picture     = in_picture;
    bool                                                result      = false;
    Interception::Hooks::D3D9::IDirect3DTexture9*       texture_ptr = nullptr;

    if (device_ptr          == nullptr ||
        m_is_depth_measured == false)
    {
        goto end;
    }

    texture_ptr = m_readable_depth_binder.find_bound_texture_ptr(device_ptr,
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
        result = m_depth_sampler.read(device_ptr,
                                      out_depth_f32_vec_ptr,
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
    D3D9CallExecutor::reset();

    m_is_draw_shift_known   = false;
    m_n_frame               = 0;
    m_needs_drawing_shaders = has_shift_by_pixel_shader(m_edit_set);

    m_eye_shift_writer.forget    ();
    m_pixel_shader_hash_map.clear();
    m_vertex_shader_map.clear    ();
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::restore_state()
{
    D3D9CallExecutor::restore_state();

    m_is_draw_shift_known = false;

    m_eye_shift_writer.forget();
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
    m_edit_set              = in_edit_set;
    m_is_draw_shift_known   = false;
    m_needs_drawing_shaders = has_shift_by_pixel_shader(m_edit_set);

    /* It points to the shaders of the section that is gone. */
    m_vertex_shader_map.clear();
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::write_eye_shift(std::string* out_error_ptr)
{
    void* const device_ptr = get_context().get_device_ptr();
    bool        result     = true;

    if (device_ptr != nullptr)
    {
        const auto set_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF>(device_ptr,
                                                                                                                                          Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF);

        const Core::EyeShift draw_shift = (m_is_draw_shifted) ? m_eye_shift
                                                              : Core::EyeShift();

        result = m_eye_shift_writer.write(set_func_ptr,
                                          static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(device_ptr),
                                          m_edit_set.eye_shift_binding.index,
                                          draw_shift,
                                          out_error_ptr);
    }

    return result;
}
