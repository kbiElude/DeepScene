/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo_d3d9_call_executor.h"

#include "analysis/recipe/shader_bytecode_patcher.h"
#include "common/vtable.h"
#include "overlay_chunk_source.h"
#include <cinttypes>
#include <cstdio>
#include <cstring>

Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::StereoD3D9CallExecutor(::Replay::ReplayEngineDLL::ObjectRemapper* in_remapper_ptr)
    :D3D9CallExecutor(in_remapper_ptr),
     m_n_frame       (0)
{
    /* Stub */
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

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::check_drawing_shader(std::string* out_error_ptr) const
{
    void* const                                        device_ptr = get_context().get_device_ptr();
    Interception::Hooks::D3D9::IDirect3DVertexShader9* shader_ptr = nullptr;
    bool                                               result     = true;

    /* Ask the device: a state block can set the shader, too. */
    if (m_unlisted_shader_hash_map.empty() == false   &&
        device_ptr                         != nullptr)
    {
        const auto get_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETVERTEXSHADER>(device_ptr,
                                                                                                                                  Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETVERTEXSHADER);

        const HRESULT hresult = get_func_ptr(static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(device_ptr),
                                            &shader_ptr);

        if (hresult < 0)
        {
            *out_error_ptr = "The device does not say which vertex shader it draws with, and the recipe does not list all of them.";
            result         = false;
        }
    }

    if (shader_ptr != nullptr)
    {
        const auto shader_iterator = m_unlisted_shader_hash_map.find(shader_ptr);

        if (shader_iterator != m_unlisted_shader_hash_map.end() )
        {
            *out_error_ptr = "A draw of frame "                                       +
                             std::to_string(m_n_frame)                                +
                             " uses the vertex shader "                               +
                             get_hash_text(shader_iterator->second)                   +
                             ", which is not in the shader_edits list of the recipe.";
            result         = false;
        }

        APIInterceptor::release_object(shader_ptr);
    }

    return result;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::create_vertex_shader(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                                             const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                                             std::string*                                   out_error_ptr)
{
    /* CreateVertexShader(self, pFunction, ppShader); the dumper adds the code after the arguments of the method. */
    constexpr size_t CODE_ARGUMENT   = 3;
    constexpr size_t SHADER_ARGUMENT = 2;

    const Capture::APIDumpLoader::DataChunk* chunk_ptr          = nullptr;
    uint64_t                                 code_hash          = 0;
    std::vector<uint32_t>                    code_word_vec;
    void*                                    live_shader_ptr    = nullptr;
    OverlayChunkSource                       overlay            (in_chunk_source);
    std::string                              patch_error;
    std::vector<uint32_t>                    patched_word_vec;
    bool                                     result             = false;
    const Analysis::Recipe::EditedShader*    shader_ptr         = nullptr;

    if (in_call.arg_in_vec.size() > CODE_ARGUMENT)
    {
        const auto& code_argument = in_call.arg_in_vec.at(CODE_ARGUMENT);

        if (code_argument.type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
        {
            chunk_ptr = in_chunk_source.get_data_chunk_ptr(code_argument.get_data_chunk_id() );
        }
    }

    if (chunk_ptr == nullptr)
    {
        *out_error_ptr = "The workload does not have the code of a vertex shader.";

        goto end;
    }

    code_word_vec.resize(chunk_ptr->size() / sizeof(uint32_t) );

    std::memcpy(code_word_vec.data(),
                chunk_ptr->data   (),
                code_word_vec.size() * sizeof(uint32_t) );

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

    if (in_call.arg_out_vec.size() > SHADER_ARGUMENT)
    {
        if (get_context().get_live_object(in_call.arg_out_vec.at(SHADER_ARGUMENT),
                                         &live_shader_ptr,
                                          out_error_ptr) == false)
        {
            goto end;
        }
    }

    /* A new shader can be at the address of one that is gone. */
    m_unlisted_shader_hash_map.erase(live_shader_ptr);

    if (live_shader_ptr != nullptr &&
        shader_ptr      == nullptr)
    {
        m_unlisted_shader_hash_map[live_shader_ptr] = code_hash;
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

    if (m_edit_set.is_enabled)
    {
        switch (in_call.func)
        {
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
                result = check_drawing_shader(out_error_ptr);

                if (result)
                {
                    result = write_eye_shift(out_error_ptr);
                }

                break;
            }

            /* These can change the constant of the shift. */
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSTATEBLOCK9_APPLY:
            {
                m_eye_shift_writer.forget();

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF:
            {
                result = check_constant_write(in_call,
                                              out_error_ptr);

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

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::on_frame_presented()
{
    D3D9CallExecutor::on_frame_presented();

    ++m_n_frame;
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::reset()
{
    D3D9CallExecutor::reset();

    m_n_frame = 0;

    m_eye_shift_writer.forget       ();
    m_unlisted_shader_hash_map.clear();
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::restore_state()
{
    D3D9CallExecutor::restore_state();

    m_eye_shift_writer.forget();
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::set_eye_shift(const Core::EyeShift& in_eye_shift)
{
    m_eye_shift = in_eye_shift;
}

void Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::set_shader_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set)
{
    m_edit_set = in_edit_set;
}

bool Stereo::Replay::EngineDLL::StereoD3D9CallExecutor::write_eye_shift(std::string* out_error_ptr)
{
    void* const device_ptr = get_context().get_device_ptr();
    bool        result     = true;

    if (device_ptr != nullptr)
    {
        const auto set_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF>(device_ptr,
                                                                                                                                          Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF);

        result = m_eye_shift_writer.write(set_func_ptr,
                                          static_cast<Interception::Hooks::D3D9::IDirect3DDevice9*>(device_ptr),
                                          m_edit_set.eye_shift_binding.index,
                                          m_eye_shift,
                                          out_error_ptr);
    }

    return result;
}
