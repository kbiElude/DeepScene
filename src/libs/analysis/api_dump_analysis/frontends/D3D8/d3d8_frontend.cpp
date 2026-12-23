/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/D3D8/d3d8_frontend.h"

#include "analysis/api_dump_analysis/frontends/D3D8/d3d8_function_policy.h"
#include "analysis/api_dump_analysis/frontends/D3D8/d3d8_resolution_hazards.h"
#include "analysis/api_dump_analysis/frontends/shared/fixed_function_vertex_format.h"
#include "interception/core/D3D8Utils/argument_info.h"
#include "interception/core/D3D8Utils/methods.h"
#include "interception/core/D3D8Utils/value_readers.h"
#include "interception/hooks/D3D8/types.h"
#include "utils/hashing/stable_hasher.h"
#include <string>
#include <string.h>

Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::D3D8Frontend(Analysis::APIDumpAnalysis::ModelBuilder* in_builder_ptr)
    :D3DFrontendBase    (in_builder_ptr),
     m_base_vertex_index(0)
{
    /* Every interface has a Release method. A call to it can mean that the object is gone. */
    #define D3D8_METHOD(INTERFACE_TAG, interface_name, METHOD_TAG, method_name, vtable_index, return_type, parameters) \
        if (::strcmp(#method_name, "Release") == 0) \
        { \
            m_release_function_set.insert(APIInterceptor::APIFUNCTION_D3D8_##INTERFACE_TAG##_##METHOD_TAG); \
        }

    #include "interception/hooks/D3D8/d3d8_methods.inl"

    #undef D3D8_METHOD
}

bool Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::classify_resolution_hazard(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                                    Analysis::APIDumpAnalysis::ResolutionHazard* out_hazard_ptr) const
{
    const uint32_t n_arguments = static_cast<uint32_t>(in_call.arg_in_vec.size() );

    return D3D8ResolutionHazards::classify(in_call.func,
                                           n_arguments,
                                           in_call.arg_in_vec.data(),
                                           out_hazard_ptr);
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::forget_device_objects()
{
    /* Shader handles belong to the device. */
    m_pixel_shader_map.clear ();
    m_vertex_shader_map.clear();
}

const char* Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::get_created_api_name_ptr(const APIInterceptor::APIFunction& in_function) const
{
    return (in_function == APIInterceptor::APIFUNCTION_D3D8_DIRECT3DCREATE8) ? "Direct3D8"
                                                                             : nullptr;
}

Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::DescribeFuncPtr Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::get_describe_func_ptr(const APIInterceptor::APIFunction& in_function) const
{
    DescribeFuncPtr result_ptr = nullptr;

    switch (in_function)
    {
        #define D3D_RESOURCE_CALL(INTERFACE, METHOD, describer) \
            case APIInterceptor::APIFUNCTION_D3D8_##INTERFACE##8_##METHOD: \
            { \
                result_ptr = &D3DResourceDescriber::describer; \
                \
                break; \
            }

        #include "analysis/api_dump_analysis/frontends/shared/d3d_shared_calls.inl"

        case APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_CREATEIMAGESURFACE:
        {
            result_ptr = &D3DResourceDescriber::describe_image_surface;

            break;
        }

        default:
        {
            break;
        }
    }

    return result_ptr;
}

const char* Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::get_method_name_ptr(const APIInterceptor::APIFunction& in_function) const
{
    const auto* method_info_ptr = Interception::Core::D3D8Utils::get_method_info_ptr(in_function);

    return (method_info_ptr != nullptr) ? method_info_ptr->method_name_ptr
                                        : nullptr;
}

uint32_t Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::get_n_arguments(const APIInterceptor::APIFunction& in_function) const
{
    return Interception::Core::D3D8Utils::get_n_arguments(in_function);
}

const char* Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::get_out_object_type_name_ptr(const APIInterceptor::APIFunction& in_function,
                                                                                             const uint32_t&                    in_n_argument) const
{
    Interception::Hooks::D3D8::ArgumentInfo info          = {};
    const bool                              is_info_known = Interception::Core::D3D8Utils::get_argument_info(in_function,
                                                                                                             in_n_argument,
                                                                                                            &info);

    return (is_info_known                                                  &&
            info.kind == Interception::Hooks::D3D8::ValueKind::OBJECT_OUT) ? info.object_type_name_ptr
                                                                           : nullptr;
}

Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase& Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::get_pipeline_state()
{
    return m_pipeline_state;
}

const char* Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::get_unsupported_reason_ptr(const APIInterceptor::APIFunction& in_function) const
{
    return D3D8FunctionPolicy::get_unsupported_reason_ptr(in_function);
}

bool Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_call(const CallView& in_view)
{
    bool result = true;

    switch (in_view.get_call().func)
    {
        #define D3D_CALL(INTERFACE, METHOD, handler) \
            case APIInterceptor::APIFUNCTION_D3D8_##INTERFACE##8_##METHOD: \
            { \
                handler(in_view); \
                \
                break; \
            }
        #define D3D_STATE_CALL(INTERFACE, METHOD, handler) D3D_CALL(INTERFACE, METHOD, handler)

        #include "analysis/api_dump_analysis/frontends/shared/d3d_shared_calls.inl"

        case APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_COPYRECTS:
        {
            handle_copy_rects(in_view);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_CREATEPIXELSHADER:
        {
            handle_create_pixel_shader(in_view);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_CREATEVERTEXSHADER:
        {
            handle_create_vertex_shader(in_view);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_DELETEPIXELSHADER:
        {
            handle_delete_pixel_shader(in_view);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_DELETEVERTEXSHADER:
        {
            handle_delete_vertex_shader(in_view);

            break;
        }

        default:
        {
            result = false;

            break;
        }
    }

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_copy_rects(const CallView& in_view)
{
    constexpr size_t DESTINATION_ARGUMENT = 4;
    constexpr size_t SOURCE_ARGUMENT      = 1;

    report_copy(in_view,
                SOURCE_ARGUMENT,
                DESTINATION_ARGUMENT);
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_create_pixel_shader(const CallView& in_view)
{
    constexpr size_t FUNCTION_EXTRA  = 0;
    constexpr size_t HANDLE_ARGUMENT = 2;

    const Capture::APIDumpLoader::DataChunk* function_ptr = in_view.get_extra_chunk_ptr(FUNCTION_EXTRA);
    const uint32_t                           handle       = in_view.get_out_u32        (HANDLE_ARGUMENT);

    if (in_view.succeeded() == false)
    {
        /* Nothing was made. */
    }
    else
    if (function_ptr == nullptr ||
        handle       == 0)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        Analysis::APIDumpAnalysis::ResourceDescription description;
        const std::string                              shader_name = "PixelShader " + std::to_string(handle);

        description.content_hash     = Utils::Hashing::StableHasher::hash_bytes(function_ptr->data(),
                                                                                function_ptr->size() );
        description.has_content_hash = true;
        description.kind             = Analysis::APIDumpAnalysis::ResourceKind::SHADER;
        description.shader_stage     = Analysis::APIDumpAnalysis::ShaderStage::FRAGMENT;
        description.size_in_bytes    = function_ptr->size();

        m_pixel_shader_map[handle] = m_builder_ptr->on_create_resource(description,
                                                                       shader_name);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_create_vertex_shader(const CallView& in_view)
{
    constexpr size_t DECLARATION_EXTRA = 0;
    constexpr size_t FUNCTION_EXTRA    = 1;
    constexpr size_t HANDLE_ARGUMENT   = 3;

    const Capture::APIDumpLoader::DataChunk* declaration_ptr = in_view.get_extra_chunk_ptr(DECLARATION_EXTRA);
    const Capture::APIDumpLoader::DataChunk* function_ptr    = in_view.get_extra_chunk_ptr(FUNCTION_EXTRA);
    const uint32_t                           handle          = in_view.get_out_u32        (HANDLE_ARGUMENT);

    if (in_view.succeeded() == false)
    {
        /* Nothing was made. */
    }
    else
    if (declaration_ptr == nullptr ||
        handle          == 0)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        Utils::Hashing::StableHasher                   code_hasher;
        Analysis::APIDumpAnalysis::ResourceDescription description;
        VertexShader                                   shader;
        const std::string                              shader_name = "VertexShader " + std::to_string(handle);

        /* A shader without a function is a vertex declaration for the fixed-function pipeline. */
        code_hasher.add_bytes(declaration_ptr->data(),
                              declaration_ptr->size() );

        if (function_ptr != nullptr)
        {
            code_hasher.add_bytes(function_ptr->data(),
                                  function_ptr->size() );

            description.size_in_bytes = function_ptr->size();
        }

        /* A hash over the declaration and the function together. It identifies the shader. */
        description.content_hash     = code_hasher.get_digest();
        description.has_content_hash = true;
        description.kind             = Analysis::APIDumpAnalysis::ResourceKind::SHADER;
        description.shader_stage     = Analysis::APIDumpAnalysis::ShaderStage::VERTEX;

        shader.declaration_hash = Utils::Hashing::StableHasher::hash_bytes(declaration_ptr->data(),
                                                                           declaration_ptr->size() );
        shader.id               = m_builder_ptr->on_create_resource            (description,
                                                                                shader_name);

        m_vertex_shader_map[handle] = shader;
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_delete_pixel_shader(const CallView& in_view)
{
    constexpr size_t HANDLE_ARGUMENT = 1;

    const auto shader_iterator = m_pixel_shader_map.find(in_view.get_u32(HANDLE_ARGUMENT) );

    if (shader_iterator != m_pixel_shader_map.end() )
    {
        m_builder_ptr->on_destroy_resource(shader_iterator->second);

        m_pixel_shader_map.erase(shader_iterator);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_delete_vertex_shader(const CallView& in_view)
{
    constexpr size_t HANDLE_ARGUMENT = 1;

    const auto shader_iterator = m_vertex_shader_map.find(in_view.get_u32(HANDLE_ARGUMENT) );

    if (shader_iterator != m_vertex_shader_map.end() )
    {
        m_builder_ptr->on_destroy_resource(shader_iterator->second.id);

        m_vertex_shader_map.erase(shader_iterator);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_draw_indexed_primitive(const CallView& in_view)
{
    constexpr size_t N_PRIMITIVES_ARGUMENT   = 5;
    constexpr size_t PRIMITIVE_TYPE_ARGUMENT = 1;
    constexpr size_t START_INDEX_ARGUMENT    = 4;

    BufferDraw draw;

    draw.base_vertex_index = m_base_vertex_index;
    draw.first             = in_view.get_u32(START_INDEX_ARGUMENT);
    draw.is_indexed        = true;
    draw.n_primitives      = in_view.get_u32(N_PRIMITIVES_ARGUMENT);
    draw.type              = static_cast<Interception::Hooks::D3D8::D3DPRIMITIVETYPE>(in_view.get_u32(PRIMITIVE_TYPE_ARGUMENT) );

    report_draw(in_view,
                draw);
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_get_back_buffer(const CallView& in_view)
{
    constexpr size_t SURFACE_ARGUMENT = 3;

    /* The analysis treats all back buffers of a swap chain as one image. */
    track_surface(in_view,
                  SURFACE_ARGUMENT,
                 &m_back_buffer_view);
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_get_render_target(const CallView& in_view)
{
    constexpr size_t SURFACE_ARGUMENT = 1;

    const Analysis::APIDumpAnalysis::ResourceView view = m_render_target_tracker.get_color_view();

    track_surface(in_view,
                  SURFACE_ARGUMENT,
                 &view);
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_set_indices(const CallView& in_view)
{
    constexpr size_t BASE_VERTEX_INDEX_ARGUMENT = 2;
    constexpr size_t BUFFER_ARGUMENT            = 1;

    const uint64_t address = in_view.get_pointer(BUFFER_ARGUMENT);

    D3DFrontendBase::handle_set_indices(in_view);

    if (address != 0)
    {
        const ObjectTracker::TrackedObject* object_ptr = m_tracker.get_object_ptr(address);

        if (object_ptr != nullptr)
        {
            m_base_vertex_index = in_view.get_u32(BASE_VERTEX_INDEX_ARGUMENT);
        }
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_set_pixel_shader(const CallView& in_view)
{
    constexpr size_t HANDLE_ARGUMENT = 1;

    const uint32_t handle          = in_view.get_u32        (HANDLE_ARGUMENT);
    const auto     shader_iterator = m_pixel_shader_map.find(handle);

    if (handle == 0)
    {
        m_pipeline_state.set_pixel_shader(Analysis::APIDumpAnalysis::ResourceId::NONE);
    }
    else
    if (shader_iterator == m_pixel_shader_map.end() )
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        m_pipeline_state.set_pixel_shader(shader_iterator->second);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_set_render_target(const CallView& in_view)
{
    constexpr size_t DEPTH_STENCIL_ARGUMENT = 2;
    constexpr size_t RENDER_TARGET_ARGUMENT = 1;

    const uint64_t                      depth_stencil_address = in_view.get_pointer     (DEPTH_STENCIL_ARGUMENT);
    const ObjectTracker::TrackedObject* depth_stencil_ptr     = m_tracker.get_object_ptr(depth_stencil_address);
    const uint64_t                      render_target_address = in_view.get_pointer     (RENDER_TARGET_ARGUMENT);
    const ObjectTracker::TrackedObject* render_target_ptr     = m_tracker.get_object_ptr(render_target_address);

    if (in_view.succeeded() == false)
    {
        /* Nothing was changed. */
    }
    else
    if ((render_target_address != 0        &&
         render_target_ptr     == nullptr) ||
        (depth_stencil_address != 0        &&
         depth_stencil_ptr     == nullptr) )
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        /* A surface that is not passed stays unchanged. */
        const Analysis::APIDumpAnalysis::ResourceView color_view         = (render_target_ptr != nullptr) ? render_target_ptr->view
                                                                                                            : m_render_target_tracker.get_color_view();
        const Analysis::APIDumpAnalysis::ResourceView depth_stencil_view = (depth_stencil_ptr != nullptr) ? depth_stencil_ptr->view
                                                                                                            : m_render_target_tracker.get_depth_stencil_view();

        m_render_target_tracker.set(color_view,
                                    depth_stencil_view,
                                    true); /* in_tells_unchanged */

        /* The viewport covers the whole new render target. */
        if (render_target_ptr != nullptr)
        {
            m_builder_ptr->on_set_viewport(get_full_viewport(m_render_target_tracker.get_color_view() ) );
        }
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_set_stream_source(const CallView& in_view)
{
    constexpr size_t STRIDE_ARGUMENT = 3;

    bind_stream_source(in_view,
                       STRIDE_ARGUMENT);
}

void Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::handle_set_vertex_shader(const CallView& in_view)
{
    constexpr size_t HANDLE_ARGUMENT = 1;

    const uint32_t handle          = in_view.get_u32         (HANDLE_ARGUMENT);
    const auto     shader_iterator = m_vertex_shader_map.find(handle);

    /* The handle is either the handle of a vertex shader that was created, or an FVF code. */
    if (shader_iterator != m_vertex_shader_map.end() )
    {
        m_pipeline_state.set_vertex_shader(shader_iterator->second.id,
                                           shader_iterator->second.declaration_hash);
    }
    else
    {
        m_pipeline_state.set_vertex_shader(handle);
    }
}

bool Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::is_left_out_by_design(const APIInterceptor::APIFunction& in_function) const
{
    return D3D8FunctionPolicy::is_left_out_by_design(in_function);
}

bool Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::is_pre_transformed_vertex_shader(const uint32_t& in_vertex_shader)
{
    constexpr uint32_t HANDLE_BIT = 0x80000000u; /* set in a shader handle, not in a format */

    return ((in_vertex_shader & HANDLE_BIT) == 0 &&
            FixedFunctionVertexFormat::is_pre_transformed(in_vertex_shader) );
}

bool Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::is_state_function(const APIInterceptor::APIFunction& in_function) const
{
    bool result = false;

    switch (in_function)
    {
        #define D3D_STATE_CALL(INTERFACE, METHOD, handler) case APIInterceptor::APIFUNCTION_D3D8_##INTERFACE##8_##METHOD:
        #include "analysis/api_dump_analysis/frontends/shared/d3d_shared_calls.inl"
        {
            result = true;

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::D3D8Frontend::parse_swap_chain_parameters(const Capture::APIDumpLoader::DataChunk&   in_chunk,
                                                                                     D3DResourceDescriber::SwapChainParameters* out_parameters_ptr) const
{
    Interception::Core::D3D8Utils::PresentParameters parameters;
    const bool                                       result     = Interception::Core::D3D8Utils::parse_present_parameters(in_chunk.data(),
                                                                                                                          in_chunk.size(),
                                                                                                                         &parameters);

    if (result)
    {
        out_parameters_ptr->auto_depth_stencil_format = parameters.auto_depth_stencil_format;
        out_parameters_ptr->back_buffer_format        = parameters.back_buffer_format;
        out_parameters_ptr->back_buffer_height        = parameters.back_buffer_height;
        out_parameters_ptr->back_buffer_width         = parameters.back_buffer_width;
        out_parameters_ptr->enable_auto_depth_stencil = parameters.enable_auto_depth_stencil;
        out_parameters_ptr->multi_sample_type         = parameters.multi_sample_type;
    }

    return result;
}
