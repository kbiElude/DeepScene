/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_frontend.h"

#include <algorithm>
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_function_policy.h"
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_pixel_shader_sampler_finder.h"
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_resolution_hazards.h"
#include "analysis/api_dump_analysis/frontends/shared/unsupported_use.h"
#include "interception/core/D3D9Utils/argument_info.h"
#include "interception/core/D3D9Utils/methods.h"
#include "interception/core/D3D9Utils/value_readers.h"
#include "interception/core/D3D9Utils/vertex_elements.h"
#include "interception/hooks/D3D9/types.h"
#include "utils/hashing/stable_hasher.h"
#include <string.h>

Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::D3D9Frontend(Analysis::APIDumpAnalysis::ModelBuilder* in_builder_ptr)
    :D3DFrontendBase(in_builder_ptr)
{
    /* Every interface has a Release method. A call to it can mean that the object is gone. */
    #define D3D9_METHOD(INTERFACE_TAG, interface_name, METHOD_TAG, method_name, vtable_index, return_type, parameters) \
        if (::strcmp(#method_name, "Release") == 0) \
        { \
            m_release_function_set.insert(APIInterceptor::APIFUNCTION_D3D9_##INTERFACE_TAG##_##METHOD_TAG); \
        }

    #include "interception/hooks/D3D9/d3d9_methods.inl"

    #undef D3D9_METHOD
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::classify_resolution_hazard(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                                    Analysis::APIDumpAnalysis::ResolutionHazard* out_hazard_ptr) const
{
    const uint32_t n_arguments = static_cast<uint32_t>(in_call.arg_in_vec.size() );

    return D3D9ResolutionHazards::classify(in_call.func,
                                           n_arguments,
                                           in_call.arg_in_vec.data(),
                                           out_hazard_ptr);
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::find_bound_resource_id(const CallView&                        in_view,
                                                                                const size_t&                          in_n_argument,
                                                                                Analysis::APIDumpAnalysis::ResourceId* out_id_ptr) const
{
    const uint64_t                      address    = in_view.get_pointer     (in_n_argument);
    const ObjectTracker::TrackedObject* object_ptr = m_tracker.get_object_ptr(address);

    *out_id_ptr = (object_ptr != nullptr) ? object_ptr->view.resource_id
                                          : Analysis::APIDumpAnalysis::ResourceId::NONE;

    return (address    == 0       ||
            object_ptr != nullptr);
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::forget_device_objects()
{
    m_scissor_rectangle = Analysis::APIDumpAnalysis::AccessRectangle();

    m_vertex_declaration_map.clear();
}

const char* Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::get_created_api_name_ptr(const APIInterceptor::APIFunction& in_function) const
{
    return (in_function == APIInterceptor::APIFUNCTION_D3D9_DIRECT3DCREATE9) ? "Direct3D9"
                                                                             : nullptr;
}

Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::DescribeFuncPtr Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::get_describe_func_ptr(const APIInterceptor::APIFunction& in_function) const
{
    DescribeFuncPtr result_ptr = nullptr;

    switch (in_function)
    {
        #define D3D_RESOURCE_CALL(INTERFACE, METHOD, describer) \
            case APIInterceptor::APIFUNCTION_D3D9_##INTERFACE##9_##METHOD: \
            { \
                result_ptr = &D3DResourceDescriber::describer; \
                \
                break; \
            }

        #include "analysis/api_dump_analysis/frontends/shared/d3d_shared_calls.inl"

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE:
        {
            result_ptr = &D3DResourceDescriber::describe_offscreen_plain_surface;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEPIXELSHADER:
        {
            result_ptr = &D3DResourceDescriber::describe_pixel_shader;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER:
        {
            result_ptr = &D3DResourceDescriber::describe_vertex_shader;

            break;
        }

        default:
        {
            break;
        }
    }

    return result_ptr;
}

const char* Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::get_method_name_ptr(const APIInterceptor::APIFunction& in_function) const
{
    const auto* method_info_ptr = Interception::Core::D3D9Utils::get_method_info_ptr(in_function);

    return (method_info_ptr != nullptr) ? method_info_ptr->method_name_ptr
                                        : nullptr;
}

uint32_t Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::get_n_arguments(const APIInterceptor::APIFunction& in_function) const
{
    return Interception::Core::D3D9Utils::get_n_arguments(in_function);
}

const char* Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::get_out_object_type_name_ptr(const APIInterceptor::APIFunction& in_function,
                                                                                             const uint32_t&                    in_n_argument) const
{
    Interception::Hooks::D3D9::ArgumentInfo info          = {};
    const bool                              is_info_known = Interception::Core::D3D9Utils::get_argument_info(in_function,
                                                                                                             in_n_argument,
                                                                                                            &info);

    return (is_info_known                                                  &&
            info.kind == Interception::Hooks::D3D9::ValueKind::OBJECT_OUT) ? info.object_type_name_ptr
                                                                           : nullptr;
}

Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase& Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::get_pipeline_state()
{
    return m_pipeline_state;
}

const char* Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::get_unsupported_reason_ptr(const APIInterceptor::APIFunction& in_function) const
{
    return D3D9FunctionPolicy::get_unsupported_reason_ptr(in_function);
}

Analysis::APIDumpAnalysis::AccessRectangle Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::get_written_rectangle(const CallView& in_view,
                                                                                                                     const size_t&   in_surface_argument,
                                                                                                                     const size_t&   in_rectangle_argument) const
{
    const ObjectTracker::TrackedObject*        object_ptr = m_tracker.get_object_ptr(in_view.get_pointer(in_surface_argument) );
    Analysis::APIDumpAnalysis::AccessRectangle result     = read_rectangle          (in_view,
                                                                                     in_rectangle_argument);

    if (result.is_known == false   &&
        object_ptr      != nullptr)
    {
        const Analysis::APIDumpAnalysis::Viewport surface_viewport = get_full_viewport(object_ptr->view);

        result.height   = static_cast<uint32_t>(surface_viewport.height);
        result.is_known = true;
        result.width    = static_cast<uint32_t>(surface_viewport.width);
    }

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_call(const CallView& in_view)
{
    bool result = true;

    switch (in_view.get_call().func)
    {
        #define D3D9_CALL(INTERFACE_METHOD, handler) \
            case APIInterceptor::APIFUNCTION_D3D9_##INTERFACE_METHOD: \
            { \
                handler(in_view); \
                \
                break; \
            }
        #define D3D_CALL(INTERFACE, METHOD, handler)       D3D9_CALL(INTERFACE##9_##METHOD, handler)
        #define D3D_STATE_CALL(INTERFACE, METHOD, handler) D3D9_CALL(INTERFACE##9_##METHOD, handler)

        #include "analysis/api_dump_analysis/frontends/shared/d3d_shared_calls.inl"

        D3D9_CALL(IDIRECT3DDEVICE9_COLORFILL,                handle_color_fill)
        D3D9_CALL(IDIRECT3DDEVICE9_CREATEVERTEXDECLARATION,  handle_create_vertex_declaration)
        D3D9_CALL(IDIRECT3DDEVICE9_GETRENDERTARGETDATA,      handle_get_render_target_data)
        D3D9_CALL(IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE,   handle_set_depth_stencil_surface)
        D3D9_CALL(IDIRECT3DDEVICE9_SETFVF,                   handle_set_fvf)
        D3D9_CALL(IDIRECT3DDEVICE9_SETSAMPLERSTATE,          handle_set_sampler_state)
        D3D9_CALL(IDIRECT3DDEVICE9_SETSCISSORRECT,           handle_set_scissor_rect)
        D3D9_CALL(IDIRECT3DDEVICE9_SETSTREAMSOURCEFREQ,      handle_set_stream_source_frequency)
        D3D9_CALL(IDIRECT3DDEVICE9_SETVERTEXDECLARATION,     handle_set_vertex_declaration)
        D3D9_CALL(IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF, handle_set_vertex_shader_constants)
        D3D9_CALL(IDIRECT3DDEVICE9_STRETCHRECT,              handle_stretch_rect)
        D3D9_CALL(IDIRECT3DDEVICE9_UPDATESURFACE,            handle_update_surface)
        D3D9_CALL(IDIRECT3DSWAPCHAIN9_GETBACKBUFFER,         handle_get_swap_chain_back_buffer)
        D3D9_CALL(IDIRECT3DVOLUMETEXTURE9_UNLOCKBOX,         handle_unlock_texture)

        #undef D3D9_CALL

        default:
        {
            result = false;

            break;
        }
    }

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_clear(const CallView& in_view)
{
    const bool is_cut = is_viewport_cut_by_scissor();

    report_clear(in_view,
                 is_cut);
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_color_fill(const CallView& in_view)
{
    constexpr size_t COLOR_ARGUMENT     = 3;
    constexpr size_t RECTANGLE_ARGUMENT = 2;
    constexpr size_t SURFACE_ARGUMENT   = 1;

    const uint32_t                      color      = in_view.get_u32         (COLOR_ARGUMENT);
    const ObjectTracker::TrackedObject* object_ptr = m_tracker.get_object_ptr(in_view.get_pointer(SURFACE_ARGUMENT) );

    if (in_view.succeeded() == false)
    {
        /* Nothing was filled. */
    }
    else
    if (object_ptr == nullptr)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        /* To the model a fill is an upload of one color. It ignores the render target, the viewport and the scissor, so it is not a clear. */
        const Analysis::APIDumpAnalysis::AccessRectangle given_rectangle   = read_rectangle       (in_view,
                                                                                                   RECTANGLE_ARGUMENT);
        const Analysis::APIDumpAnalysis::AccessRectangle written_rectangle = get_written_rectangle(in_view,
                                                                                                   SURFACE_ARGUMENT,
                                                                                                   RECTANGLE_ARGUMENT);
        const Analysis::APIDumpAnalysis::AccessCoverage  coverage          = (given_rectangle.is_known) ? Analysis::APIDumpAnalysis::AccessCoverage::PARTIAL
                                                                                                        : Analysis::APIDumpAnalysis::AccessCoverage::FULL;
        Analysis::APIDumpAnalysis::DataReference         data;

        data.content_hash = Utils::Hashing::StableHasher::hash_bytes(&color,
                                                                     sizeof(color) );
        data.n_bytes      = sizeof(color);

        m_builder_ptr->on_upload(object_ptr->view,
                                 data,
                                 coverage,
                                 written_rectangle);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_create_vertex_declaration(const CallView& in_view)
{
    constexpr size_t DECLARATION_ARGUMENT = 2;
    constexpr size_t ELEMENTS_EXTRA       = 0;

    const uint64_t                           address      = in_view.get_out_pointer    (DECLARATION_ARGUMENT);
    const Capture::APIDumpLoader::DataChunk* elements_ptr = in_view.get_extra_chunk_ptr(ELEMENTS_EXTRA);

    if (in_view.succeeded() == false)
    {
        /* Nothing was made. */
    }
    else
    if (address      == 0       ||
        elements_ptr == nullptr)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        m_vertex_declaration_map[address] = parse_vertex_declaration(*elements_ptr);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_draw_indexed_primitive(const CallView& in_view)
{
    constexpr size_t BASE_VERTEX_INDEX_ARGUMENT = 2;
    constexpr size_t N_PRIMITIVES_ARGUMENT      = 6;
    constexpr size_t PRIMITIVE_TYPE_ARGUMENT    = 1;
    constexpr size_t START_INDEX_ARGUMENT       = 5;

    BufferDraw draw;

    /* A negative base wraps around, and so does the sum with an index. */
    draw.base_vertex_index = static_cast<uint32_t>(in_view.get_i32(BASE_VERTEX_INDEX_ARGUMENT) );
    draw.first             = in_view.get_u32(START_INDEX_ARGUMENT);
    draw.is_indexed        = true;
    draw.n_primitives      = in_view.get_u32(N_PRIMITIVES_ARGUMENT);
    draw.type              = static_cast<Interception::Hooks::D3D9::D3DPRIMITIVETYPE>(in_view.get_u32(PRIMITIVE_TYPE_ARGUMENT) );

    report_draw(in_view,
                draw);
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_get_back_buffer(const CallView& in_view)
{
    constexpr size_t SURFACE_ARGUMENT = 4;

    /* The analysis treats all back buffers of a swap chain as one image, and the device has one swap chain. */
    track_surface(in_view,
                  SURFACE_ARGUMENT,
                 &m_back_buffer_view);
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_get_render_target(const CallView& in_view)
{
    constexpr size_t SURFACE_ARGUMENT = 2;

    const Analysis::APIDumpAnalysis::ResourceView view = m_render_target_tracker.get_color_view();

    /* There is only the first render target (see handle_set_render_target() ); the call fails for the others. */
    track_surface(in_view,
                  SURFACE_ARGUMENT,
                 &view);
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_get_render_target_data(const CallView& in_view)
{
    constexpr size_t DESTINATION_ARGUMENT = 2;
    constexpr size_t SOURCE_ARGUMENT      = 1;

    report_copy(in_view,
                SOURCE_ARGUMENT,
                DESTINATION_ARGUMENT);
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_get_swap_chain_back_buffer(const CallView& in_view)
{
    constexpr size_t SURFACE_ARGUMENT = 3;

    /* CreateAdditionalSwapChain is not supported, so this is the swap chain of the device. */
    track_surface(in_view,
                  SURFACE_ARGUMENT,
                 &m_back_buffer_view);
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_depth_stencil_surface(const CallView& in_view)
{
    constexpr size_t SURFACE_ARGUMENT = 1;

    const uint64_t                          address    = in_view.get_pointer     (SURFACE_ARGUMENT);
    const ObjectTracker::TrackedObject*     object_ptr = m_tracker.get_object_ptr(address);
    Analysis::APIDumpAnalysis::ResourceView view;

    if (address    != 0       &&
        object_ptr == nullptr)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        if (object_ptr != nullptr)
        {
            view = object_ptr->view;
        }

        m_render_target_tracker.set(m_render_target_tracker.get_color_view(),
                                    view,
                                    true); /* in_tells_unchanged */
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_fvf(const CallView& in_view)
{
    constexpr size_t FVF_ARGUMENT = 1;

    m_pipeline_state.set_fvf(in_view.get_u32(FVF_ARGUMENT) );
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_pixel_shader(const CallView& in_view)
{
    constexpr size_t SHADER_ARGUMENT = 1;

    Analysis::APIDumpAnalysis::ResourceId shader_id = Analysis::APIDumpAnalysis::ResourceId::NONE;
    const bool                            is_found  = find_bound_resource_id(in_view,
                                                                             SHADER_ARGUMENT,
                                                                            &shader_id);

    if (is_found)
    {
        const auto     mask_iterator   = m_sampler_mask_map.find(shader_id);
        const uint32_t read_stage_mask = (mask_iterator != m_sampler_mask_map.end() ) ? mask_iterator->second
                                                                                      : FixedFunctionState::ALL_STAGES;

        m_pipeline_state.set_pixel_shader                          (shader_id);
        m_pipeline_state.get_fixed_function_state().set_read_stages(read_stage_mask);
    }
    else
    {
        m_n_unfollowed_calls++;
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_render_target(const CallView& in_view)
{
    constexpr size_t INDEX_ARGUMENT   = 1;
    constexpr size_t SURFACE_ARGUMENT = 2;

    const uint64_t                      address    = in_view.get_pointer     (SURFACE_ARGUMENT);
    const uint32_t                      index      = in_view.get_u32         (INDEX_ARGUMENT);
    const ObjectTracker::TrackedObject* object_ptr = m_tracker.get_object_ptr(address);

    if (index != 0)
    {
        if (address != 0)
        {
            UnsupportedUse::report_with_value(in_view.get_call().func,
                                              "renders to more than one target at a time, and the front end follows only the first one",
                                              index);
        }
    }
    else
    if (object_ptr == nullptr)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        m_render_target_tracker.set(object_ptr->view,
                                    m_render_target_tracker.get_depth_stencil_view(),
                                    true); /* in_tells_unchanged */

        /* The viewport and the scissor rectangle cover the whole new render target. */
        m_builder_ptr->on_set_viewport(get_full_viewport(object_ptr->view) );

        m_scissor_rectangle = Analysis::APIDumpAnalysis::AccessRectangle();
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_sampler_state(const CallView& in_view)
{
    constexpr size_t SAMPLER_ARGUMENT = 1;
    constexpr size_t STATE_ARGUMENT   = 2;
    constexpr size_t VALUE_ARGUMENT   = 3;

    const uint32_t sampler = in_view.get_u32(SAMPLER_ARGUMENT);
    const uint32_t state   = in_view.get_u32(STATE_ARGUMENT);
    const uint32_t value   = in_view.get_u32(VALUE_ARGUMENT);

    if (m_pipeline_state.set_sampler_state(sampler,
                                           state,
                                           value) == false)
    {
        m_n_unfollowed_calls++;
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_scissor_rect(const CallView& in_view)
{
    constexpr size_t RECTANGLE_ARGUMENT = 1;

    m_scissor_rectangle = read_rectangle(in_view,
                                         RECTANGLE_ARGUMENT);

    if (m_scissor_rectangle.is_known == false)
    {
        m_n_unfollowed_calls++;
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_stream_source(const CallView& in_view)
{
    constexpr size_t OFFSET_ARGUMENT = 3;
    constexpr size_t STRIDE_ARGUMENT = 4;

    const uint32_t offset = in_view.get_u32(OFFSET_ARGUMENT);

    bind_stream_source(in_view,
                       STRIDE_ARGUMENT,
                       offset);
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_stream_source_frequency(const CallView& in_view)
{
    constexpr uint32_t DEFAULT_SETTING  = 1; /* each vertex is read once */
    constexpr size_t   SETTING_ARGUMENT = 2;

    const uint32_t setting = in_view.get_u32(SETTING_ARGUMENT);

    if (setting != DEFAULT_SETTING)
    {
        UnsupportedUse::report_with_value(in_view.get_call().func,
                                          "makes a draw repeat its geometry, and the front end counts it once",
                                          setting);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_vertex_declaration(const CallView& in_view)
{
    constexpr size_t DECLARATION_ARGUMENT = 1;

    const uint64_t address              = in_view.get_pointer               (DECLARATION_ARGUMENT);
    const auto     declaration_iterator = m_vertex_declaration_map.find(address);

    if (address == 0)
    {
        m_pipeline_state.set_vertex_declaration(D3D9PipelineState::VertexDeclaration() );
    }
    else
    if (declaration_iterator == m_vertex_declaration_map.end() )
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        m_pipeline_state.set_vertex_declaration(declaration_iterator->second);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_vertex_shader(const CallView& in_view)
{
    constexpr size_t SHADER_ARGUMENT = 1;

    Analysis::APIDumpAnalysis::ResourceId shader_id = Analysis::APIDumpAnalysis::ResourceId::NONE;
    const bool                            is_found  = find_bound_resource_id(in_view,
                                                                             SHADER_ARGUMENT,
                                                                            &shader_id);

    if (is_found)
    {
        uint64_t code_hash = 0;

        if (shader_id != Analysis::APIDumpAnalysis::ResourceId::NONE)
        {
            const uint32_t id_value = Analysis::APIDumpAnalysis::get_resource_id_value(shader_id);

            code_hash = m_builder_ptr->get_model().resource_vec.at(id_value - 1).description.content_hash;
        }

        m_pipeline_state.set_vertex_shader(shader_id,
                                           code_hash);
    }
    else
    {
        m_n_unfollowed_calls++;
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_set_vertex_shader_constants(const CallView& in_view)
{
    constexpr size_t DATA_EXTRA              = 0;
    constexpr size_t FIRST_CONSTANT_ARGUMENT = 1;
    constexpr size_t N_CONSTANT_BYTES        = 4 * sizeof(float);
    constexpr size_t N_CONSTANTS_ARGUMENT    = 3;

    const bool needs_constants = m_pipeline_state.needs_vertex_shader_constants();

    if (needs_constants)
    {
        const Capture::APIDumpLoader::DataChunk* data_ptr       = in_view.get_extra_chunk_ptr(DATA_EXTRA);
        const uint32_t                           first_constant = in_view.get_u32            (FIRST_CONSTANT_ARGUMENT);
        bool                                     is_ok          = false;
        const uint32_t                           n_constants    = in_view.get_u32            (N_CONSTANTS_ARGUMENT);

        if (data_ptr != nullptr)
        {
            if (data_ptr->size() >= n_constants * N_CONSTANT_BYTES)
            {
                is_ok = m_pipeline_state.set_vertex_shader_constants(first_constant,
                                                                     n_constants,
                                                                     data_ptr->data() );
            }
        }

        if (is_ok == false)
        {
            m_n_unfollowed_calls++;
        }
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_stretch_rect(const CallView& in_view)
{
    constexpr size_t DESTINATION_ARGUMENT           = 3;
    constexpr size_t DESTINATION_RECTANGLE_ARGUMENT = 4;
    constexpr size_t SOURCE_ARGUMENT                = 1;

    const Analysis::APIDumpAnalysis::AccessRectangle destination_rectangle = get_written_rectangle(in_view,
                                                                                                   DESTINATION_ARGUMENT,
                                                                                                   DESTINATION_RECTANGLE_ARGUMENT);

    report_copy(in_view,
                SOURCE_ARGUMENT,
                DESTINATION_ARGUMENT,
                destination_rectangle);
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::handle_update_surface(const CallView& in_view)
{
    constexpr size_t DESTINATION_ARGUMENT = 3;
    constexpr size_t SOURCE_ARGUMENT      = 1;

    report_copy(in_view,
                SOURCE_ARGUMENT,
                DESTINATION_ARGUMENT);
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::is_left_out_by_design(const APIInterceptor::APIFunction& in_function) const
{
    return D3D9FunctionPolicy::is_left_out_by_design(in_function);
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::is_state_function(const APIInterceptor::APIFunction& in_function) const
{
    bool result = false;

    switch (in_function)
    {
        #define D3D_STATE_CALL(INTERFACE, METHOD, handler) case APIInterceptor::APIFUNCTION_D3D9_##INTERFACE##9_##METHOD:
        #include "analysis/api_dump_analysis/frontends/shared/d3d_shared_calls.inl"
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETFVF:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSAMPLERSTATE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSTREAMSOURCEFREQ:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXDECLARATION:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF:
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

bool Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::is_viewport_cut_by_scissor()
{
    constexpr uint32_t SCISSOR_TEST_DEFAULT = 0; /* off */

    const Analysis::APIDumpAnalysis::AccessRectangle& rectangle            = m_scissor_rectangle;
    const uint32_t                                    scissor_test_enabled = m_pipeline_state.get_fixed_function_state().get_render_state_value(Interception::Hooks::D3D9::D3DRS_SCISSORTESTENABLE,
                                                                                                                                                SCISSOR_TEST_DEFAULT);
    const Analysis::APIDumpAnalysis::Viewport&        viewport             = m_builder_ptr->get_viewport();

    const float rectangle_bottom = static_cast<float>(rectangle.y) + static_cast<float>(rectangle.height);
    const float rectangle_right  = static_cast<float>(rectangle.x) + static_cast<float>(rectangle.width);
    const bool  is_covered       = (static_cast<float>(rectangle.x) <= viewport.x                   &&
                                    static_cast<float>(rectangle.y) <= viewport.y                   &&
                                    rectangle_right                 >= viewport.x + viewport.width  &&
                                    rectangle_bottom                >= viewport.y + viewport.height);

    return (scissor_test_enabled != 0     &&
            rectangle.is_known            &&
            is_covered           == false);
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::on_resource_created(const CallView&                              in_view,
                                                                             const Analysis::APIDumpAnalysis::ResourceId& in_id)
{
    constexpr size_t FUNCTION_EXTRA = 0;

    const APIInterceptor::APIFunction function = in_view.get_call().func;

    if (function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEPIXELSHADER)
    {
        const Capture::APIDumpLoader::DataChunk* code_ptr      = in_view.get_extra_chunk_ptr(FUNCTION_EXTRA);
        bool                                     is_understood = false;
        uint32_t                                 sampler_mask  = 0;

        if (code_ptr != nullptr)
        {
            const uint8_t* code_data_ptr = code_ptr->data();
            const size_t   n_code_bytes  = code_ptr->size();

            is_understood = D3D9PixelShaderSamplerFinder::find(code_data_ptr,
                                                               n_code_bytes,
                                                              &sampler_mask);
        }

        if (is_understood == false)
        {
            UnsupportedUse::report(function,
                                   "creates a pixel shader whose code the front end cannot read, so it does not know which textures a draw reads");
        }

        m_sampler_mask_map[in_id] = sampler_mask;
    }
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::parse_swap_chain_parameters(const Capture::APIDumpLoader::DataChunk&   in_chunk,
                                                                                     D3DResourceDescriber::SwapChainParameters* out_parameters_ptr) const
{
    Interception::Hooks::D3D9::D3DPRESENT_PARAMETERS parameters = {};
    const bool                                       result     = Interception::Core::D3D9Utils::parse_present_parameters(in_chunk.data(),
                                                                                                                          in_chunk.size(),
                                                                                                                         &parameters);

    if (result)
    {
        out_parameters_ptr->auto_depth_stencil_format = parameters.AutoDepthStencilFormat;
        out_parameters_ptr->back_buffer_format        = parameters.BackBufferFormat;
        out_parameters_ptr->back_buffer_height        = parameters.BackBufferHeight;
        out_parameters_ptr->back_buffer_width         = parameters.BackBufferWidth;
        out_parameters_ptr->enable_auto_depth_stencil = (parameters.EnableAutoDepthStencil != 0);
        out_parameters_ptr->multi_sample_type         = parameters.MultiSampleType;
    }

    return result;
}

Analysis::APIDumpAnalysis::Frontends::D3D9PipelineState::VertexDeclaration Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::parse_vertex_declaration(const Capture::APIDumpLoader::DataChunk& in_elements)
{
    constexpr uint32_t POSITION_USAGE = 0; /* D3DDECLUSAGE_POSITION; a position in pixels has a usage of its own */
    constexpr uint32_t TYPE_FLOAT3    = 2; /* D3DDECLTYPE_FLOAT3 */
    constexpr uint32_t TYPE_FLOAT4    = 3; /* D3DDECLTYPE_FLOAT4 */

    Interception::Hooks::D3D9::D3DVERTEXELEMENT9 element    = {};
    const size_t                                 n_elements = in_elements.size() / sizeof(element);
    D3D9PipelineState::VertexDeclaration         result;

    result.elements_hash = Utils::Hashing::StableHasher::hash_bytes(in_elements.data(),
                                                                    in_elements.size() );

    for (size_t n_element = 0;
                n_element < n_elements;
              ++n_element)
    {
        ::memcpy(&element,
                 in_elements.data() + n_element * sizeof(element),
                 sizeof(element) );

        if (element.Stream == Interception::Core::D3D9Utils::END_ELEMENT_STREAM)
        {
            break;
        }

        const bool is_float_vector = (element.Type == TYPE_FLOAT3 ||
                                      element.Type == TYPE_FLOAT4);

        if (is_float_vector                      &&
            element.Usage      == POSITION_USAGE &&
            element.UsageIndex == 0)
        {
            result.has_position    = true;
            result.position.offset = element.Offset;
            result.position.stream = element.Stream;
        }
    }

    return result;
}

Analysis::APIDumpAnalysis::AccessRectangle Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::read_rectangle(const CallView& in_view,
                                                                                                              const size_t&   in_n_argument)
{
    const Capture::APIDumpLoader::DataChunk*   chunk_ptr = in_view.get_chunk_ptr(in_n_argument);
    Analysis::APIDumpAnalysis::AccessRectangle result;

    if (chunk_ptr         != nullptr      &&
        chunk_ptr->size() == sizeof(RECT) )
    {
        RECT rectangle = {};

        ::memcpy(&rectangle,
                 chunk_ptr->data(),
                 sizeof(rectangle) );

        const LONG left = std::max<LONG>(rectangle.left,
                                         0);
        const LONG top  = std::max<LONG>(rectangle.top,
                                         0);

        result.height   = static_cast<uint32_t>(std::max<LONG>(rectangle.bottom - top,
                                                               0) );
        result.is_known = true;
        result.width    = static_cast<uint32_t>(std::max<LONG>(rectangle.right - left,
                                                               0) );
        result.x        = static_cast<uint32_t>(left);
        result.y        = static_cast<uint32_t>(top);
    }

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::D3D9Frontend::set_shader_position_matrices(const Analysis::APIDumpAnalysis::ShaderPositionMatrixMap& in_matrix_map)
{
    m_pipeline_state.set_shader_position_matrices(in_matrix_map);
}
