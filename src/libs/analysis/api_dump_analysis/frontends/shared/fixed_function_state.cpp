/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/shared/fixed_function_state.h"

#include <algorithm>
#include "utils/hashing/stable_hasher.h"

Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::FixedFunctionState(const Rules& in_rules)
    :m_is_state_key_valid(false),
     m_read_stage_mask   (ALL_STAGES),
     m_rules             (in_rules),
     m_state_key         (0)
{
    /* Stub */
}

uint64_t Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::compute_state_key() const
{
    const auto is_render_state_in_use_func = [this](const std::pair<const uint32_t, uint32_t>& in_state_pair)
    {
        return is_render_state_in_use(in_state_pair.first);
    };

    const auto is_texture_stage_state_in_use_func = [this](const std::pair<const StageStateKey, uint32_t>& in_state_pair)
    {
        return is_texture_stage_state_in_use(in_state_pair.first);
    };

    const auto n_render_states        = std::count_if(m_render_state_map.begin(),
                                                      m_render_state_map.end  (),
                                                      is_render_state_in_use_func);
    const auto n_texture_stage_states = std::count_if(m_texture_stage_state_map.begin(),
                                                      m_texture_stage_state_map.end  (),
                                                      is_texture_stage_state_in_use_func);

    Utils::Hashing::StableHasher hasher;

    hasher.add_u64(static_cast<uint64_t>(n_render_states) );

    for (const auto& state_pair : m_render_state_map)
    {
        const bool is_in_use = is_render_state_in_use(state_pair.first);

        if (is_in_use)
        {
            hasher.add_u32(state_pair.first);
            hasher.add_u32((m_rules.is_render_state_value_irrelevant_func_ptr(state_pair.first) ) ? 0
                                                                                                  : state_pair.second);
        }
    }

    hasher.add_u64(static_cast<uint64_t>(n_texture_stage_states) );

    for (const auto& state_pair : m_texture_stage_state_map)
    {
        const bool is_in_use = is_texture_stage_state_in_use(state_pair.first);

        if (is_in_use)
        {
            hasher.add_u32(state_pair.first.first);
            hasher.add_u32(state_pair.first.second);
            hasher.add_u32((m_rules.is_texture_stage_state_value_irrelevant_func_ptr(state_pair.first.second) ) ? 0
                                                                                                                : state_pair.second);
        }
    }

    /* Which lights are enabled, and the type of each. */
    hasher.add_u64(static_cast<uint64_t>(m_enabled_light_set.size() ));

    for (const auto& light_index : m_enabled_light_set)
    {
        const auto type_iterator = m_light_type_map.find(light_index);

        hasher.add_u32(light_index);
        hasher.add_u32((type_iterator != m_light_type_map.end() ) ? type_iterator->second
                                                                  : 0);
    }

    return hasher.get_digest();
}

Analysis::APIDumpAnalysis::DrawDescription Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::describe_draw(const Analysis::APIDumpAnalysis::PrimitiveTopology& in_topology,
                                                                                                                   const uint32_t&                                     in_vertex_count,
                                                                                                                   const bool&                                         in_is_indexed)
{
    const bool                                 is_blending     = (get_render_state_value(m_rules.blend_enable_state,
                                                                                         m_rules.blend_enable_default)   != 0);
    const bool                                 is_depth_test   = (get_render_state_value(m_rules.depth_enable_state,
                                                                                         m_rules.depth_enable_default)   != 0);
    const bool                                 is_stencil_test = (get_render_state_value(m_rules.stencil_enable_state,
                                                                                         m_rules.stencil_enable_default) != 0);
    Analysis::APIDumpAnalysis::DrawDescription result;

    if (m_is_state_key_valid == false)
    {
        m_state_key          = compute_state_key();
        m_is_state_key_valid = true;
    }

    result.texture_binding_vec.reserve(m_texture_view_map.size() );

    result.is_indexed              = in_is_indexed;
    result.primitive_topology      = in_topology;
    result.reads_color_attachments = is_blending;
    result.reads_depth_stencil     = (is_depth_test || is_stencil_test);
    result.state_key               = m_state_key;
    result.vertex_count            = in_vertex_count;

    for (const auto& texture_pair : m_texture_view_map)
    {
        const bool is_read = is_stage_read(texture_pair.first);

        if (is_read)
        {
            Analysis::APIDumpAnalysis::TextureBinding binding;

            binding.binding_point.index = texture_pair.first;
            binding.view                = texture_pair.second;

            result.texture_binding_vec.push_back(binding);
        }
    }

    return result;
}

uint32_t Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::get_render_state_value(const uint32_t& in_state,
                                                                                          const uint32_t& in_default) const
{
    const auto state_iterator = m_render_state_map.find(in_state);

    return (state_iterator != m_render_state_map.end() ) ? state_iterator->second
                                                         : in_default;
}

bool Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::is_render_state_in_use(const uint32_t& in_state) const
{
    FeatureSwitch feature_switch;
    bool          has_switch = (m_rules.get_feature_switch_func_ptr != nullptr);
    bool          result     = true;
    uint32_t      state      = in_state;

    /* A switch can have a switch of its own: the blending of alpha by itself needs blending. */
    while (has_switch &&
           result)
    {
        has_switch = m_rules.get_feature_switch_func_ptr(state,
                                                        &feature_switch);

        if (has_switch)
        {
            const uint32_t switch_value = get_render_state_value(feature_switch.state,
                                                                 feature_switch.default_value);

            result = (switch_value != 0);
            state  = feature_switch.state;
        }
    }

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::is_stage_read(const uint32_t& in_stage) const
{
    constexpr uint32_t N_STAGES_WITH_BIT = sizeof(uint32_t) * 8;

    bool result = true;

    if (in_stage < N_STAGES_WITH_BIT)
    {
        result = ( (m_read_stage_mask & (1u << in_stage) ) != 0);
    }

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::is_texture_stage_state_in_use(const StageStateKey& in_key) const
{
    const bool is_sampler_state = (in_key.second >= m_rules.first_sampler_state);
    bool       result           = true;

    if (is_sampler_state)
    {
        const bool has_texture = (m_texture_view_map.find(in_key.first) != m_texture_view_map.end() );

        const bool is_read     = is_stage_read(in_key.first);

        result = (has_texture &&
                  is_read);
    }

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::reset()
{
    *this = FixedFunctionState(m_rules);
}

bool Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::set_light(const uint32_t& in_index,
                                                                         const uint32_t& in_type)
{
    const bool result = (in_index < m_rules.n_max_lights);

    if (result)
    {
        const auto type_iterator = m_light_type_map.find(in_index);

        if (type_iterator         == m_light_type_map.end() ||
            type_iterator->second != in_type)
        {
            m_light_type_map[in_index] = in_type;
            m_is_state_key_valid       = false;
        }
    }

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::set_light_enable(const uint32_t& in_index,
                                                                                const bool&     in_is_enabled)
{
    const bool result = (in_index < m_rules.n_max_lights);

    if (result)
    {
        const bool was_enabled = (m_enabled_light_set.find(in_index) != m_enabled_light_set.end() );

        if (in_is_enabled != was_enabled)
        {
            if (in_is_enabled)
            {
                m_enabled_light_set.insert(in_index);
            }
            else
            {
                m_enabled_light_set.erase(in_index);
            }

            m_is_state_key_valid = false;
        }
    }

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::set_read_stages(const uint32_t& in_stage_mask)
{
    if (in_stage_mask != m_read_stage_mask)
    {
        m_read_stage_mask = in_stage_mask;

        /* The states of a sampler are part of the key only while its texture is read. */
        if (m_rules.first_sampler_state != NO_SAMPLER_STATE)
        {
            m_is_state_key_valid = false;
        }
    }
}

bool Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::set_render_state(const uint32_t& in_state,
                                                                                const uint32_t& in_value)
{
    const bool result = (in_state < m_rules.n_max_render_states);

    if (result)
    {
        /* Applications often set a state to the value it already has. That must not change the key. */
        const auto state_iterator = m_render_state_map.lower_bound(in_state);

        if (state_iterator        == m_render_state_map.end() ||
            state_iterator->first != in_state)
        {
            m_render_state_map.emplace_hint(state_iterator,
                                            in_state,
                                            in_value);

            m_is_state_key_valid = false;
        }
        else
        if (state_iterator->second != in_value)
        {
            state_iterator->second = in_value;
            m_is_state_key_valid   = false;
        }
    }

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::set_texture(const uint32_t&                                in_stage,
                                                                           const Analysis::APIDumpAnalysis::ResourceView& in_view)
{
    const size_t n_textures_before = m_texture_view_map.size();
    const bool   result            = (in_stage < m_rules.n_max_stages);

    if (result == false)
    {
        /* Nothing to do: the stage does not exist. */
    }
    else
    if (in_view.resource_id == Analysis::APIDumpAnalysis::ResourceId::NONE)
    {
        m_texture_view_map.erase(in_stage);
    }
    else
    {
        m_texture_view_map[in_stage] = in_view;
    }

    const size_t n_textures_after = m_texture_view_map.size();

    /* The states of a sampler are part of the key only while it has a texture. */
    if (m_rules.first_sampler_state != NO_SAMPLER_STATE  &&
        n_textures_after            != n_textures_before)
    {
        m_is_state_key_valid = false;
    }

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::set_texture_stage_state(const uint32_t& in_stage,
                                                                                       const uint32_t& in_state,
                                                                                       const uint32_t& in_value)
{
    const bool result = (in_stage < m_rules.n_max_stages      &&
                         in_state < m_rules.n_max_stage_states);

    if (result)
    {
        const StageStateKey key(in_stage,
                                in_state);
        const auto          state_iterator = m_texture_stage_state_map.lower_bound(key);

        if (state_iterator        == m_texture_stage_state_map.end() ||
            state_iterator->first != key)
        {
            m_texture_stage_state_map.emplace_hint(state_iterator,
                                                   key,
                                                   in_value);

            m_is_state_key_valid = false;
        }
        else
        if (state_iterator->second != in_value)
        {
            state_iterator->second = in_value;
            m_is_state_key_valid   = false;
        }
    }

    return result;
}
