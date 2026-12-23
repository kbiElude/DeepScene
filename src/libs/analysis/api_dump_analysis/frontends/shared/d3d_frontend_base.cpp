/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/shared/d3d_frontend_base.h"

#include "analysis/api_dump_analysis/frontends/shared/clear_operation_factory.h"
#include "analysis/api_dump_analysis/frontends/shared/unsupported_use.h"
#include <string.h>
#include <string>

Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::D3DFrontendBase(Analysis::APIDumpAnalysis::ModelBuilder* in_builder_ptr)
    :FixedFunctionFrontendBase(in_builder_ptr),
     m_auto_depth_stencil_id  (Analysis::APIDumpAnalysis::ResourceId::NONE)
{
    /* Stub */
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::bind_stream_source(const CallView& in_view,
                                                                               const size_t&   in_stride_argument,
                                                                               const uint32_t& in_offset)
{
    constexpr size_t BUFFER_ARGUMENT = 2;
    constexpr size_t STREAM_ARGUMENT = 1;

    const uint64_t                      address    = in_view.get_pointer     (BUFFER_ARGUMENT);
    const ObjectTracker::TrackedObject* object_ptr = m_tracker.get_object_ptr(address);
    const uint32_t                      stream     = in_view.get_u32         (STREAM_ARGUMENT);

    if (address == 0)
    {
        if (get_pipeline_state().set_stream_source(stream,
                                                   Analysis::APIDumpAnalysis::ResourceId::NONE,
                                                   0) == false)
        {
            m_n_unfollowed_calls++;
        }
    }
    else
    if (object_ptr == nullptr)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        const uint32_t stride = in_view.get_u32(in_stride_argument);

        if (get_pipeline_state().set_stream_source(stream,
                                                   object_ptr->view.resource_id,
                                                   stride,
                                                   in_offset) == false)
        {
            m_n_unfollowed_calls++;
        }
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::create_swap_chain_resources(const D3DResourceDescriber::SwapChainParameters& in_parameters)
{
    Analysis::APIDumpAnalysis::ResourceView              color_view;
    Analysis::APIDumpAnalysis::ResourceView              depth_stencil_view;
    const Analysis::APIDumpAnalysis::ResourceDescription back_buffer_description = D3DResourceDescriber::describe_back_buffer(in_parameters);

    /* The device creates the back buffer, and the depth buffer if one is requested, and initially renders to them. */
    m_back_buffer_view             = Analysis::APIDumpAnalysis::ResourceView();
    m_back_buffer_view.resource_id = m_builder_ptr->on_create_resource      (back_buffer_description,
                                                                             "BackBuffer");
    color_view                     = m_back_buffer_view;
    m_auto_depth_stencil_id        = Analysis::APIDumpAnalysis::ResourceId::NONE;

    if (in_parameters.enable_auto_depth_stencil)
    {
        const Analysis::APIDumpAnalysis::ResourceDescription auto_depth_stencil_description = D3DResourceDescriber::describe_auto_depth_stencil(in_parameters);

        m_auto_depth_stencil_id = m_builder_ptr->on_create_resource(auto_depth_stencil_description,
                                                                    "AutoDepthStencil");

        depth_stencil_view.resource_id = m_auto_depth_stencil_id;
    }

    m_render_target_tracker.set(color_view,
                                depth_stencil_view,
                                true); /* in_tells_unchanged */

    /* The viewport covers the whole back buffer until the application sets another one. */
    m_builder_ptr->on_set_viewport(get_full_viewport(m_render_target_tracker.get_color_view() ) );
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::forget_resource(const Analysis::APIDumpAnalysis::ResourceId& in_id)
{
    m_geometry_tracker.forget(in_id);
}

Analysis::APIDumpAnalysis::Frontends::FixedFunctionState& Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::get_fixed_function_state()
{
    return get_pipeline_state().get_fixed_function_state();
}

Analysis::APIDumpAnalysis::PrimitiveTopology Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::get_primitive_topology(const Interception::Hooks::Common::D3DPRIMITIVETYPE& in_type)
{
    Analysis::APIDumpAnalysis::PrimitiveTopology result = Analysis::APIDumpAnalysis::PrimitiveTopology::UNKNOWN;

    switch (in_type)
    {
        case Interception::Hooks::Common::D3DPT_LINELIST:
        {
            result = Analysis::APIDumpAnalysis::PrimitiveTopology::LINE_LIST;

            break;
        }

        case Interception::Hooks::Common::D3DPT_LINESTRIP:
        {
            result = Analysis::APIDumpAnalysis::PrimitiveTopology::LINE_STRIP;

            break;
        }

        case Interception::Hooks::Common::D3DPT_POINTLIST:
        {
            result = Analysis::APIDumpAnalysis::PrimitiveTopology::POINT_LIST;

            break;
        }

        case Interception::Hooks::Common::D3DPT_TRIANGLEFAN:
        {
            result = Analysis::APIDumpAnalysis::PrimitiveTopology::TRIANGLE_FAN;

            break;
        }

        case Interception::Hooks::Common::D3DPT_TRIANGLELIST:
        {
            result = Analysis::APIDumpAnalysis::PrimitiveTopology::TRIANGLE_LIST;

            break;
        }

        case Interception::Hooks::Common::D3DPT_TRIANGLESTRIP:
        {
            result = Analysis::APIDumpAnalysis::PrimitiveTopology::TRIANGLE_STRIP;

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

Analysis::APIDumpAnalysis::ConstantSemantic Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::get_transform_semantic(const uint32_t& in_state) const
{
    constexpr uint32_t N_WORLD_MATRICES = 256; /* D3DTS_WORLDMATRIX(n) is D3DTS_WORLD + n, for n up to 255 */

    Analysis::APIDumpAnalysis::ConstantSemantic result = Analysis::APIDumpAnalysis::ConstantSemantic::UNKNOWN;

    if (in_state == Interception::Hooks::Common::D3DTS_VIEW)
    {
        result = Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX;
    }
    else
    if (in_state == Interception::Hooks::Common::D3DTS_PROJECTION)
    {
        result = Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX;
    }
    else
    if (in_state >= Interception::Hooks::Common::D3DTS_WORLD                    &&
        in_state <  Interception::Hooks::Common::D3DTS_WORLD + N_WORLD_MATRICES)
    {
        result = Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_MATRIX;
    }

    return result;
}

uint32_t Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::get_vertex_count(const Interception::Hooks::Common::D3DPRIMITIVETYPE& in_type,
                                                                                 const uint32_t&                                      in_n_primitives)
{
    /* A list takes new vertices for every primitive; a strip or a fan takes one for every primitive after the first. */
    constexpr uint32_t N_VERTICES_PER_LINE     = 2;
    constexpr uint32_t N_VERTICES_PER_TRIANGLE = 3;

    uint32_t result = 0;

    switch (in_type)
    {
        case Interception::Hooks::Common::D3DPT_LINELIST:
        {
            result = in_n_primitives * N_VERTICES_PER_LINE;

            break;
        }

        case Interception::Hooks::Common::D3DPT_LINESTRIP:
        {
            result = (in_n_primitives != 0) ? in_n_primitives + N_VERTICES_PER_LINE - 1
                                            : 0;

            break;
        }

        case Interception::Hooks::Common::D3DPT_POINTLIST:
        {
            result = in_n_primitives;

            break;
        }

        case Interception::Hooks::Common::D3DPT_TRIANGLEFAN:
        case Interception::Hooks::Common::D3DPT_TRIANGLESTRIP:
        {
            result = (in_n_primitives != 0) ? in_n_primitives + N_VERTICES_PER_TRIANGLE - 1
                                            : 0;

            break;
        }

        case Interception::Hooks::Common::D3DPT_TRIANGLELIST:
        {
            result = in_n_primitives * N_VERTICES_PER_TRIANGLE;

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_clear(const CallView& in_view)
{
    report_clear(in_view,
                 false); /* in_is_cut */
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_create_device(const CallView& in_view)
{
    constexpr size_t DEVICE_ARGUMENT                  = 6;
    constexpr size_t PRESENTATION_PARAMETERS_ARGUMENT = 5;

    const bool                                has_succeeded = in_view.succeeded();
    bool                                      is_ok         = false;
    D3DResourceDescriber::SwapChainParameters parameters;

    if (has_succeeded)
    {
        const uint64_t device_pointer = in_view.get_out_pointer(DEVICE_ARGUMENT);

        if (device_pointer != 0)
        {
            is_ok = read_swap_chain_parameters(in_view,
                                               PRESENTATION_PARAMETERS_ARGUMENT,
                                              &parameters);
        }
    }

    if (is_ok == false)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        /* A new device starts with the default state. */
        get_pipeline_state().reset();

        forget_device_objects      ();
        create_swap_chain_resources(parameters);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_create_resource(const CallView&        in_view,
                                                                                   const DescribeFuncPtr& in_describe_func_ptr)
{
    const size_t n_arguments          = in_view.get_n_head_arguments();
    uint32_t     n_object_argument    = 0;
    const char*  object_type_name_ptr = nullptr;

    while (object_type_name_ptr == nullptr     &&
           n_object_argument    <  n_arguments)
    {
        object_type_name_ptr = get_out_object_type_name_ptr(in_view.get_call().func,
                                                            n_object_argument);

        if (object_type_name_ptr == nullptr)
        {
            n_object_argument++;
        }
    }

    const uint64_t address = in_view.get_out_pointer(n_object_argument);

    if (in_view.succeeded() == false)
    {
        /* The call did not create an object, so there is nothing to follow. */
    }
    else
    if (address              == 0       ||
        object_type_name_ptr == nullptr)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        const Analysis::APIDumpAnalysis::ResourceDescription resource_description = in_describe_func_ptr(in_view);
        const std::string                                    resource_name        = m_namer.get_name    (address,
                                                                                                         object_type_name_ptr);
        ObjectTracker::TrackedObject                         tracked_object;

        tracked_object.owns_resource    = true;
        tracked_object.view.resource_id = m_builder_ptr->on_create_resource(resource_description,
                                                                            resource_name);

        m_tracker.track(address,
                        tracked_object);

        if (resource_description.kind == Analysis::APIDumpAnalysis::ResourceKind::BUFFER_INDEX)
        {
            m_geometry_tracker.on_create_index_buffer(tracked_object.view.resource_id,
                                                      static_cast<uint32_t>(resource_description.size_in_bytes),
                                                      static_cast<uint32_t>(resource_description.format.raw_value) );
        }
        else
        if (resource_description.kind == Analysis::APIDumpAnalysis::ResourceKind::BUFFER_VERTEX)
        {
            m_geometry_tracker.on_create_vertex_buffer(tracked_object.view.resource_id,
                                                       static_cast<uint32_t>(resource_description.size_in_bytes) );
        }

        on_resource_created(in_view,
                            tracked_object.view.resource_id);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_draw_indexed_primitive_up(const CallView& in_view)
{
    handle_draw_user_pointer(in_view,
                             true); /* in_is_indexed */
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_draw_primitive(const CallView& in_view)
{
    constexpr size_t FIRST_VERTEX_ARGUMENT   = 2;
    constexpr size_t N_PRIMITIVES_ARGUMENT   = 3;
    constexpr size_t PRIMITIVE_TYPE_ARGUMENT = 1;

    BufferDraw draw;

    draw.first        = in_view.get_u32(FIRST_VERTEX_ARGUMENT);
    draw.n_primitives = in_view.get_u32(N_PRIMITIVES_ARGUMENT);
    draw.type         = static_cast<Interception::Hooks::Common::D3DPRIMITIVETYPE>(in_view.get_u32(PRIMITIVE_TYPE_ARGUMENT) );

    report_draw(in_view,
                draw);
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_draw_primitive_up(const CallView& in_view)
{
    handle_draw_user_pointer(in_view,
                             false); /* in_is_indexed */
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_draw_user_pointer(const CallView& in_view,
                                                                                     const bool&     in_is_indexed)
{
    /* DrawPrimitiveUP has the type, the number of primitives, the vertices and their stride; DrawIndexedPrimitiveUP has
     * the type, the first index, the number of vertices, the number of primitives, the indices, their format, the
     * vertices and their stride.
     */
    constexpr size_t INDEXED_N_PRIMITIVES_ARGUMENT   = 4;
    constexpr size_t INDEXED_STRIDE_ARGUMENT         = 8;
    constexpr size_t PRIMITIVE_TYPE_ARGUMENT         = 1;
    constexpr size_t UNINDEXED_N_PRIMITIVES_ARGUMENT = 2;
    constexpr size_t UNINDEXED_STRIDE_ARGUMENT       = 4;

    const uint32_t                                      n_primitives = in_view.get_u32((in_is_indexed) ? INDEXED_N_PRIMITIVES_ARGUMENT
                                                                                                       : UNINDEXED_N_PRIMITIVES_ARGUMENT);
    const uint32_t                                      stride       = in_view.get_u32((in_is_indexed) ? INDEXED_STRIDE_ARGUMENT
                                                                                                       : UNINDEXED_STRIDE_ARGUMENT);
    const Interception::Hooks::Common::D3DPRIMITIVETYPE type         = static_cast<Interception::Hooks::Common::D3DPRIMITIVETYPE>(in_view.get_u32(PRIMITIVE_TYPE_ARGUMENT) );

    if (in_view.succeeded() )
    {
        const Analysis::APIDumpAnalysis::PrimitiveTopology topology     = get_primitive_topology(type);
        const uint32_t                                     vertex_count = get_vertex_count      (type,
                                                                                                 n_primitives);

        auto description = get_pipeline_state().describe_user_pointer_draw(topology,
                                                                           vertex_count,
                                                                           in_is_indexed,
                                                                           stride);

        if (m_builder_ptr->wants_geometry() )
        {
            description.geometry_ptr = sample_user_pointer_geometry(in_view,
                                                                    in_is_indexed,
                                                                    description.vertex_count,
                                                                    stride);
        }

        m_builder_ptr->on_draw(description);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_get_cube_map_surface(const CallView& in_view)
{
    constexpr size_t FACE_ARGUMENT    = 1;
    constexpr size_t LEVEL_ARGUMENT   = 2;
    constexpr size_t SURFACE_ARGUMENT = 3;
    constexpr size_t TEXTURE_ARGUMENT = 0;

    const ObjectTracker::TrackedObject*     texture_ptr = m_tracker.get_object_ptr(in_view.get_pointer(TEXTURE_ARGUMENT) );
    Analysis::APIDumpAnalysis::ResourceView view;

    if (texture_ptr != nullptr)
    {
        view.layer       = in_view.get_u32(FACE_ARGUMENT);
        view.mip_level   = in_view.get_u32(LEVEL_ARGUMENT);
        view.resource_id = texture_ptr->view.resource_id;
    }

    track_surface(in_view,
                  SURFACE_ARGUMENT,
                  (texture_ptr != nullptr) ? &view
                                           : nullptr);
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_get_depth_stencil_surface(const CallView& in_view)
{
    constexpr size_t SURFACE_ARGUMENT = 1;

    const Analysis::APIDumpAnalysis::ResourceView view     = m_render_target_tracker.get_depth_stencil_view();
    const bool                                    has_view = (view.resource_id != Analysis::APIDumpAnalysis::ResourceId::NONE);

    track_surface(in_view,
                  SURFACE_ARGUMENT,
                  (has_view) ? &view
                             : nullptr);
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_get_surface_level(const CallView& in_view)
{
    constexpr size_t LEVEL_ARGUMENT   = 1;
    constexpr size_t SURFACE_ARGUMENT = 2;
    constexpr size_t TEXTURE_ARGUMENT = 0;

    const ObjectTracker::TrackedObject*     texture_ptr = m_tracker.get_object_ptr(in_view.get_pointer(TEXTURE_ARGUMENT) );
    Analysis::APIDumpAnalysis::ResourceView view;

    if (texture_ptr != nullptr)
    {
        view.mip_level   = in_view.get_u32(LEVEL_ARGUMENT);
        view.resource_id = texture_ptr->view.resource_id;
    }

    track_surface(in_view,
                  SURFACE_ARGUMENT,
                  (texture_ptr != nullptr) ? &view
                                           : nullptr);
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_lock(const CallView& in_view)
{
    constexpr size_t BUFFER_N_BYTES_ARGUMENT = 2;
    constexpr size_t BUFFER_OFFSET_ARGUMENT  = 1;
    constexpr size_t OBJECT_ARGUMENT         = 0;

    const ObjectTracker::TrackedObject* object_ptr = m_tracker.get_object_ptr(in_view.get_pointer(OBJECT_ARGUMENT) );

    if (object_ptr != nullptr)
    {
        const uint32_t n_bytes = in_view.get_u32(BUFFER_N_BYTES_ARGUMENT);
        const uint32_t offset  = in_view.get_u32(BUFFER_OFFSET_ARGUMENT);

        m_geometry_tracker.on_lock(object_ptr->view.resource_id,
                                   offset,
                                   n_bytes);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_present(const CallView& in_view)
{
    /* Every present counts as a frame, as in the other tools, whether or not the device could show it. */
    (void) in_view;

    m_builder_ptr->on_frame_presented();
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_reset(const CallView& in_view)
{
    constexpr size_t PRESENTATION_PARAMETERS_ARGUMENT = 1;

    D3DResourceDescriber::SwapChainParameters parameters;

    if (in_view.succeeded() == false)
    {
        /* The device is as it was. */
    }
    else
    {
        const bool is_ok = read_swap_chain_parameters(in_view,
                                                      PRESENTATION_PARAMETERS_ARGUMENT,
                                                     &parameters);

        if (is_ok == false)
        {
            m_n_unfollowed_calls++;
        }
        else
        {
            /* The resources the device created itself are gone, and the device state is the default again. Render targets
             * created by the application are not destroyed here, because they do not belong to the device.
             */
            m_builder_ptr->on_destroy_resource(m_back_buffer_view.resource_id);
            m_builder_ptr->on_destroy_resource(m_auto_depth_stencil_id);

            get_pipeline_state().reset();

            create_swap_chain_resources(parameters);
        }
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_set_indices(const CallView& in_view)
{
    constexpr size_t BUFFER_ARGUMENT = 1;

    const uint64_t                      address    = in_view.get_pointer     (BUFFER_ARGUMENT);
    const ObjectTracker::TrackedObject* object_ptr = m_tracker.get_object_ptr(address);

    if (address == 0)
    {
        get_pipeline_state().set_index_buffer(Analysis::APIDumpAnalysis::ResourceId::NONE);
    }
    else
    if (object_ptr == nullptr)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        get_pipeline_state().set_index_buffer(object_ptr->view.resource_id);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_set_viewport(const CallView& in_view)
{
    constexpr size_t VIEWPORT_ARGUMENT = 1;

    const Capture::APIDumpLoader::DataChunk* chunk_ptr = in_view.get_chunk_ptr(VIEWPORT_ARGUMENT);

    if (chunk_ptr         == nullptr                                         ||
        chunk_ptr->size() != sizeof(Interception::Hooks::Common::D3DVIEWPORT) )
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        Analysis::APIDumpAnalysis::Viewport      model_viewport;
        Interception::Hooks::Common::D3DVIEWPORT viewport       = {};

        ::memcpy(&viewport,
                 chunk_ptr->data(),
                 sizeof(viewport) );

        model_viewport.height    = static_cast<float>(viewport.Height);
        model_viewport.max_depth = viewport.MaxZ;
        model_viewport.min_depth = viewport.MinZ;
        model_viewport.width     = static_cast<float>(viewport.Width);
        model_viewport.x         = static_cast<float>(viewport.X);
        model_viewport.y         = static_cast<float>(viewport.Y);

        m_builder_ptr->on_set_viewport(model_viewport);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_unlock(const CallView& in_view,
                                                                          const uint32_t& in_layer,
                                                                          const uint32_t& in_mip_level)
{
    constexpr size_t OBJECT_ARGUMENT = 0;

    /* The dumper stores what the application wrote with the unlock call. The data follows the arguments of the method. */
    const size_t                             n_data_argument = in_view.get_n_head_arguments();
    Analysis::APIDumpAnalysis::DataReference data;
    bool                                     is_data_found   = false;
    const ObjectTracker::TrackedObject*      object_ptr      = m_tracker.get_object_ptr(in_view.get_pointer(OBJECT_ARGUMENT) );

    if (object_ptr != nullptr)
    {
        is_data_found = in_view.get_data_reference(n_data_argument,
                                                  &data);
    }

    if (is_data_found == false)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        const Capture::APIDumpLoader::DataChunk* chunk_ptr   = in_view.get_chunk_ptr(n_data_argument);
        Analysis::APIDumpAnalysis::ResourceView  destination = object_ptr->view;

        /* A buffer or a texture is addressed as one resource. For a texture, the level and the face select the part that is written. */
        if (object_ptr->owns_resource)
        {
            destination.layer     = in_layer;
            destination.mip_level = in_mip_level;
        }

        if (chunk_ptr != nullptr)
        {
            m_geometry_tracker.on_unlock(object_ptr->view.resource_id,
                                         chunk_ptr->data(),
                                         chunk_ptr->size() );
        }

        m_builder_ptr->on_upload(destination,
                                 data);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_unlock_buffer(const CallView& in_view)
{
    handle_unlock(in_view,
                  0,  /* in_layer     */
                  0); /* in_mip_level */
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_unlock_cube_texture(const CallView& in_view)
{
    constexpr size_t FACE_ARGUMENT  = 1;
    constexpr size_t LEVEL_ARGUMENT = 2;

    const uint32_t face      = in_view.get_u32(FACE_ARGUMENT);
    const uint32_t mip_level = in_view.get_u32(LEVEL_ARGUMENT);

    handle_unlock(in_view,
                  face,
                  mip_level);
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_unlock_surface(const CallView& in_view)
{
    handle_unlock(in_view,
                  0,  /* in_layer     */
                  0); /* in_mip_level */
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_unlock_texture(const CallView& in_view)
{
    constexpr size_t LEVEL_ARGUMENT = 1;

    const uint32_t mip_level = in_view.get_u32(LEVEL_ARGUMENT);

    handle_unlock(in_view,
                  0, /* in_layer */
                  mip_level);
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::handle_update_texture(const CallView& in_view)
{
    constexpr size_t DESTINATION_ARGUMENT = 2;
    constexpr size_t SOURCE_ARGUMENT      = 1;

    report_copy(in_view,
                SOURCE_ARGUMENT,
                DESTINATION_ARGUMENT);
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::on_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                    const Capture::APIDumpLoader::Workload&      in_workload)
{
    const DescribeFuncPtr describe_func_ptr = get_describe_func_ptr(in_call.func);
    bool                  is_ignored        = false;
    const bool            is_state_call     = is_state_function    (in_call.func);
    const uint32_t        n_arguments       = get_n_arguments      (in_call.func);
    const CallView        view             (in_call,
                                            in_workload,
                                            n_arguments);

    register_names(view);

    {
        Analysis::APIDumpAnalysis::ResolutionHazard hazard = Analysis::APIDumpAnalysis::ResolutionHazard::CLEARS_WITH_RECTANGLES;

        if (classify_resolution_hazard(in_call,
                                      &hazard) )
        {
            m_resolution_hazard_counter.count(hazard);
        }
    }

    if (is_state_call)
    {
        const bool has_succeeded = view.succeeded();

        is_ignored = (has_succeeded == false);
    }

    /* A call that failed changed nothing. */
    if (is_ignored)
    {
        /* Nothing to do. */
    }
    else
    if (describe_func_ptr != nullptr)
    {
        handle_create_resource(view,
                               describe_func_ptr);
    }
    else
    {
        const bool is_handled = handle_call(view);

        if (is_handled)
        {
            /* Nothing more to do. */
        }
        else
        if (m_release_function_set.find(in_call.func) != m_release_function_set.end() )
        {
            handle_release(view);
        }
        else
        {
            report_unhandled_call(view);
        }
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::on_resource_created(const CallView&                              in_view,
                                                                                const Analysis::APIDumpAnalysis::ResourceId& in_id)
{
    (void) in_id;
    (void) in_view;
}

bool Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::read_swap_chain_parameters(const CallView&                            in_view,
                                                                                       const size_t&                              in_argument,
                                                                                       D3DResourceDescriber::SwapChainParameters* out_parameters_ptr) const
{
    const Capture::APIDumpLoader::DataChunk* chunk_ptr = in_view.get_out_chunk_ptr(in_argument);
    bool                                     result    = false;

    if (chunk_ptr == nullptr)
    {
        chunk_ptr = in_view.get_chunk_ptr(in_argument);
    }

    if (chunk_ptr != nullptr)
    {
        result = parse_swap_chain_parameters(*chunk_ptr,
                                             out_parameters_ptr);
    }

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::register_names(const CallView& in_view)
{
    const auto& call                 = in_view.get_call();
    const char* created_api_name_ptr = get_created_api_name_ptr(call.func);

    if (created_api_name_ptr != nullptr)
    {
        m_namer.register_object(in_view.get_returned_pointer(),
                                created_api_name_ptr,
                                true); /* in_is_new */
    }
    else
    {
        const bool has_succeeded = in_view.succeeded();

        if (has_succeeded)
        {
            const char* method_name_ptr = get_method_name_ptr(call.func);

            if (method_name_ptr != nullptr)
            {
                /* Create* methods always return new objects. Get* methods return existing objects, which may be unknown to the front end. */
                constexpr char CREATE_PREFIX[] = "Create";

                const bool is_create = (::strncmp(method_name_ptr,
                                                  CREATE_PREFIX,
                                                  sizeof(CREATE_PREFIX) - 1) == 0);

                for (uint32_t n_argument = 0;
                              n_argument < call.arg_out_vec.size();
                            ++n_argument)
                {
                    const char* object_type_name_ptr = get_out_object_type_name_ptr(call.func,
                                                                                    n_argument);

                    if (object_type_name_ptr != nullptr)
                    {
                        const uint64_t address = in_view.get_out_pointer(n_argument);

                        m_namer.register_object(address,
                                                object_type_name_ptr,
                                                is_create);
                    }
                }
            }
        }
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::report_clear(const CallView& in_view,
                                                                         const bool&     in_is_cut)
{
    constexpr size_t COLOR_ARGUMENT   = 4;
    constexpr size_t COUNT_ARGUMENT   = 1;
    constexpr size_t DEPTH_ARGUMENT   = 5;
    constexpr size_t FLAGS_ARGUMENT   = 3;
    constexpr size_t STENCIL_ARGUMENT = 6;

    const uint32_t flags = in_view.get_u32(FLAGS_ARGUMENT);

    if (in_view.succeeded() )
    {
        const uint32_t color        = in_view.get_u32(COLOR_ARGUMENT);
        const float    depth        = in_view.get_f32(DEPTH_ARGUMENT);
        const uint32_t n_rectangles = in_view.get_u32(COUNT_ARGUMENT);
        const uint32_t stencil      = in_view.get_u32(STENCIL_ARGUMENT);

        Analysis::APIDumpAnalysis::ClearOperation clear = ClearOperationFactory::create(((flags & Interception::Hooks::Common::D3DCLEAR_TARGET)  != 0),
                                                                                        ((flags & Interception::Hooks::Common::D3DCLEAR_ZBUFFER) != 0),
                                                                                        ((flags & Interception::Hooks::Common::D3DCLEAR_STENCIL) != 0),
                                                                                        color,
                                                                                        depth,
                                                                                        stencil);

        /* Without rectangles, the clear covers the viewport. */
        clear.has_rectangles         = (n_rectangles != 0 ||
                                        in_is_cut);
        clear.is_limited_to_viewport = true;

        m_builder_ptr->on_clear(clear);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::report_copy(const CallView&                                   in_view,
                                                                        const size_t&                                     in_source_argument,
                                                                        const size_t&                                     in_destination_argument,
                                                                        const Analysis::APIDumpAnalysis::AccessRectangle& in_destination_rectangle)
{
    const ObjectTracker::TrackedObject* destination_ptr = m_tracker.get_object_ptr(in_view.get_pointer(in_destination_argument) );
    const ObjectTracker::TrackedObject* source_ptr      = m_tracker.get_object_ptr(in_view.get_pointer(in_source_argument) );

    if (in_view.succeeded() == false)
    {
        /* Nothing was copied. */
    }
    else
    if (destination_ptr == nullptr ||
        source_ptr      == nullptr)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        m_builder_ptr->on_copy(source_ptr->view,
                               destination_ptr->view,
                               in_destination_rectangle);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::report_draw(const CallView&   in_view,
                                                                        const BufferDraw& in_draw)
{
    if (in_view.succeeded() )
    {
        const Analysis::APIDumpAnalysis::PrimitiveTopology topology     = get_primitive_topology            (in_draw.type);
        const uint32_t                                     vertex_count = get_vertex_count                  (in_draw.type,
                                                                                                             in_draw.n_primitives);
        auto                                               description  = get_pipeline_state().describe_draw(topology,
                                                                                                             vertex_count,
                                                                                                             in_draw.is_indexed);

        const bool wants_geometry = m_builder_ptr->wants_geometry();

        /* Vertices that nobody knows how to move have no place in the picture. */
        if (wants_geometry                                                                                   &&
            description.vertex_transform_source != Analysis::APIDumpAnalysis::VertexTransformSource::UNKNOWN)
        {
            description.geometry_ptr = sample_geometry(in_draw,
                                                       description.vertex_count);
        }

        m_builder_ptr->on_draw(description);
    }
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::report_unhandled_call(const CallView& in_view) const
{
    const APIInterceptor::APIFunction function = in_view.get_call().func;

    if (in_view.has_failed() )
    {
        /* A call that failed changed nothing. */
    }
    else
    {
        /* A call that is not followed may be left out only if the policy allows it. Any other unfollowed call ends the process. */
        const char* unsupported_reason_ptr = get_unsupported_reason_ptr(function);

        if (unsupported_reason_ptr != nullptr)
        {
            UnsupportedUse::report(function,
                                   unsupported_reason_ptr);
        }
        else
        if (is_left_out_by_design(function) == false)
        {
            UnsupportedUse::report(function,
                                   "the front end does not know what the call does, and the policy does not say that it may be left out");
        }
    }
}

std::shared_ptr<const Analysis::APIDumpAnalysis::GeometrySample> Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::sample_geometry(const BufferDraw& in_draw,
                                                                                                                                        const uint32_t&   in_vertex_count)
{
    /* The position is at the start of the vertices of the first stream, unless a declaration says where it is. */
    VertexPositionLocation position_location;

    const D3DPipelineStateBase&                                      pipeline_state = get_pipeline_state();
    D3DGeometryTracker::DrawRange                                    range;
    std::shared_ptr<const Analysis::APIDumpAnalysis::GeometrySample> result_ptr;

    range.base_vertex_index = in_draw.base_vertex_index;
    range.first             = in_draw.first;
    range.fvf               = pipeline_state.get_fvf();
    range.index_buffer_id   = (in_draw.is_indexed) ? pipeline_state.get_index_buffer_id()
                                                   : Analysis::APIDumpAnalysis::ResourceId::NONE;
    range.is_indexed        = in_draw.is_indexed;
    range.vertex_count      = in_vertex_count;

    range.has_position = pipeline_state.get_declared_position(&position_location);

    const bool has_stream = pipeline_state.get_stream_source(position_location.stream,
                                                            &range.vertex_buffer_id,
                                                            &range.vertex_offset,
                                                            &range.stride);

    if (has_stream)
    {
        range.vertex_offset += position_location.offset;

        result_ptr = m_geometry_tracker.sample(range);
    }

    return result_ptr;
}

std::shared_ptr<const Analysis::APIDumpAnalysis::GeometrySample> Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::sample_user_pointer_geometry(const CallView& in_view,
                                                                                                                                                     const bool&     in_is_indexed,
                                                                                                                                                     const uint32_t& in_vertex_count,
                                                                                                                                                     const uint32_t& in_stride)
{
    /* The dumper stores data with the call, after the arguments: the indices (if the draw has them), then the vertices.
     * The format of the indices is the seventh argument of DrawIndexedPrimitiveUP.
     */
    constexpr size_t INDEX_FORMAT_ARGUMENT = 6;

    const size_t                             n_indices_extra = (in_is_indexed) ? 1
                                                                               : 0;
    const Capture::APIDumpLoader::DataChunk* indices_ptr     = (in_is_indexed) ? in_view.get_extra_chunk_ptr(0)
                                                                               : nullptr;
    const Capture::APIDumpLoader::DataChunk* vertices_ptr    = in_view.get_extra_chunk_ptr(n_indices_extra);

    D3DGeometryTracker::MemoryRange                                  range;
    std::shared_ptr<const Analysis::APIDumpAnalysis::GeometrySample> result_ptr;

    range.fvf          = get_pipeline_state().get_fvf();
    range.is_indexed   = in_is_indexed;
    range.stride       = in_stride;
    range.vertex_count = in_vertex_count;

    if (in_is_indexed)
    {
        range.index_stride = D3DGeometryTracker::get_index_stride(in_view.get_u32(INDEX_FORMAT_ARGUMENT) );
    }

    if (indices_ptr != nullptr)
    {
        range.index_data_ptr = indices_ptr->data();
        range.index_n_bytes  = indices_ptr->size();
    }

    if (vertices_ptr != nullptr)
    {
        range.vertex_data_ptr = vertices_ptr->data();
        range.vertex_n_bytes  = vertices_ptr->size();
    }

    /* An indexed draw with no data of indices has no vertices to read. */
    if (vertices_ptr != nullptr &&
        (in_is_indexed == false || indices_ptr != nullptr) )
    {
        result_ptr = D3DGeometryTracker::sample_memory(range);
    }

    return result_ptr;
}

void Analysis::APIDumpAnalysis::Frontends::D3DFrontendBase::track_surface(const CallView&                                in_view,
                                                                          const size_t&                                  in_surface_argument,
                                                                          const Analysis::APIDumpAnalysis::ResourceView* in_view_ptr)
{
    const uint64_t address = in_view.get_out_pointer(in_surface_argument);

    if (in_view.succeeded() == false)
    {
        /* Nothing to follow. */
    }
    else
    if (address     == 0       ||
        in_view_ptr == nullptr)
    {
        m_n_unfollowed_calls++;
    }
    else
    {
        ObjectTracker::TrackedObject tracked_object;

        tracked_object.view = *in_view_ptr;

        m_tracker.track(address,
                        tracked_object);
    }
}
