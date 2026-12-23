/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/shared/d3d_pipeline_state_base.h"

#include "utils/hashing/stable_hasher.h"

Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::D3DPipelineStateBase(const FixedFunctionState::Rules& in_rules)
    :m_fvf                 (0),
     m_vertex_layout_value (0),
     m_vertex_shader_id    (Analysis::APIDumpAnalysis::ResourceId::NONE),
     m_fixed_function_state(in_rules),
     m_index_buffer_id     (Analysis::APIDumpAnalysis::ResourceId::NONE),
     m_pixel_shader_id     (Analysis::APIDumpAnalysis::ResourceId::NONE)
{
    /* Stub */
}

Analysis::APIDumpAnalysis::DrawDescription Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::describe_draw(const Analysis::APIDumpAnalysis::PrimitiveTopology& in_topology,
                                                                                                                     const uint32_t&                                     in_vertex_count,
                                                                                                                     const bool&                                         in_is_indexed)
{
    Utils::Hashing::StableHasher               layout_hasher;
    Analysis::APIDumpAnalysis::DrawDescription result        = m_fixed_function_state.describe_draw(in_topology,
                                                                                                    in_vertex_count,
                                                                                                    in_is_indexed);

    result.index_buffer_id   = (in_is_indexed) ? m_index_buffer_id
                                               : Analysis::APIDumpAnalysis::ResourceId::NONE;
    result.shader_id_vec     = get_shader_id_vec();

    /* The vertex format: the layout given by the format code or the declaration, and the stride between vertices. */
    layout_hasher.add_u64(m_vertex_layout_value);
    layout_hasher.add_u64(static_cast<uint64_t>(m_stream_binding_map.size() ));

    result.vertex_buffer_id_vec.reserve(m_stream_binding_map.size() );

    for (const auto& stream_pair : m_stream_binding_map)
    {
        layout_hasher.add_u32(stream_pair.first);
        layout_hasher.add_u32(stream_pair.second.stride);

        result.vertex_buffer_id_vec.push_back(stream_pair.second.id);
    }

    result.vertex_layout_key = layout_hasher.get_digest();

    describe_vertex_transform(&result);

    return result;
}

Analysis::APIDumpAnalysis::DrawDescription Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::describe_user_pointer_draw(const Analysis::APIDumpAnalysis::PrimitiveTopology& in_topology,
                                                                                                                                  const uint32_t&                                     in_vertex_count,
                                                                                                                                  const bool&                                         in_is_indexed,
                                                                                                                                  const uint32_t&                                     in_stride)
{
    Utils::Hashing::StableHasher               layout_hasher;
    Analysis::APIDumpAnalysis::DrawDescription result        = m_fixed_function_state.describe_draw(in_topology,
                                                                                                    in_vertex_count,
                                                                                                    in_is_indexed);

    result.shader_id_vec     = get_shader_id_vec();

    /* The only vertex source is the application's memory. */
    layout_hasher.add_u64(m_vertex_layout_value);
    layout_hasher.add_u32(in_stride);

    result.vertex_layout_key = layout_hasher.get_digest();

    describe_vertex_transform(&result);

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::describe_vertex_transform(Analysis::APIDumpAnalysis::DrawDescription* inout_draw_ptr) const
{
    (void) inout_draw_ptr;
}

bool Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::get_declared_position(VertexPositionLocation* out_location_ptr) const
{
    (void) out_location_ptr;

    return false;
}

Analysis::APIDumpAnalysis::Frontends::FixedFunctionState& Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::get_fixed_function_state()
{
    return m_fixed_function_state;
}

uint32_t Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::get_fvf() const
{
    return (m_vertex_shader_id == Analysis::APIDumpAnalysis::ResourceId::NONE) ? m_fvf
                                                                               : 0;
}

Analysis::APIDumpAnalysis::ResourceId Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::get_index_buffer_id() const
{
    return m_index_buffer_id;
}

std::vector<Analysis::APIDumpAnalysis::ResourceId> Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::get_shader_id_vec() const
{
    constexpr size_t N_STAGES_WITH_SHADERS = 2; /* vertex, pixel */

    std::vector<Analysis::APIDumpAnalysis::ResourceId> result_vec;

    result_vec.reserve(N_STAGES_WITH_SHADERS);

    if (m_vertex_shader_id != Analysis::APIDumpAnalysis::ResourceId::NONE)
    {
        result_vec.push_back(m_vertex_shader_id);
    }

    if (m_pixel_shader_id != Analysis::APIDumpAnalysis::ResourceId::NONE)
    {
        result_vec.push_back(m_pixel_shader_id);
    }

    return result_vec;
}

bool Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::get_stream_source(const uint32_t&                        in_stream,
                                                                                   Analysis::APIDumpAnalysis::ResourceId* out_id_ptr,
                                                                                   uint32_t*                              out_offset_ptr,
                                                                                   uint32_t*                              out_stride_ptr) const
{
    const auto binding_iterator = m_stream_binding_map.find(in_stream);
    bool       result           = false;

    if (binding_iterator != m_stream_binding_map.end() )
    {
        *out_id_ptr     = binding_iterator->second.id;
        *out_offset_ptr = binding_iterator->second.offset;
        *out_stride_ptr = binding_iterator->second.stride;

        result = (binding_iterator->second.id != Analysis::APIDumpAnalysis::ResourceId::NONE);
    }

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::reset()
{
    m_fixed_function_state.reset();
    m_stream_binding_map.clear  ();

    m_fvf                 = 0;
    m_index_buffer_id     = Analysis::APIDumpAnalysis::ResourceId::NONE;
    m_pixel_shader_id     = Analysis::APIDumpAnalysis::ResourceId::NONE;
    m_vertex_layout_value = 0;
    m_vertex_shader_id    = Analysis::APIDumpAnalysis::ResourceId::NONE;
}

void Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::set_index_buffer(const Analysis::APIDumpAnalysis::ResourceId& in_id)
{
    m_index_buffer_id = in_id;
}

void Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::set_pixel_shader(const Analysis::APIDumpAnalysis::ResourceId& in_id)
{
    m_pixel_shader_id = in_id;
}

bool Analysis::APIDumpAnalysis::Frontends::D3DPipelineStateBase::set_stream_source(const uint32_t&                              in_stream,
                                                                                   const Analysis::APIDumpAnalysis::ResourceId& in_id,
                                                                                   const uint32_t&                              in_stride,
                                                                                   const uint32_t&                              in_offset)
{
    constexpr uint32_t N_MAX_STREAMS = 16; /* of a device */

    const bool result = (in_stream < N_MAX_STREAMS);

    if (result == false)
    {
        /* Nothing to do. */
    }
    else
    if (in_id == Analysis::APIDumpAnalysis::ResourceId::NONE)
    {
        m_stream_binding_map.erase(in_stream);
    }
    else
    {
        StreamBinding binding;

        binding.id     = in_id;
        binding.offset = in_offset;
        binding.stride = in_stride;

        m_stream_binding_map[in_stream] = binding;
    }

    return result;
}
