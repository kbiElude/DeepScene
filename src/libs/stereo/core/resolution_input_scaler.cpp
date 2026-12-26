/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/resolution_input_scaler.h"

void Stereo::Core::ResolutionInputScaler::add_scaled_constants(const Analysis::Recipe::ShaderConstantTable& in_constant_table,
                                                               const float&                                 in_scale,
                                                               const InputVector&                           in_input_vec,
                                                               ConstantMap*                                 inout_constant_map_ptr)
{
    for (const auto& input : in_input_vec)
    {
        const float factor = (input.scaling == Analysis::Recipe::ResolutionScaling::DIVIDED) ? 1.0f / in_scale
                                                                                             : in_scale;
        const auto  key    = get_key(input.binding);

        /* Two inputs can be about different numbers of one constant. */
        const auto constant_iterator = inout_constant_map_ptr->find(key);
        auto       constant          = (constant_iterator != inout_constant_map_ptr->end() ) ? constant_iterator->second
                                                                                             : in_constant_table.get(input.binding);

        for (const auto& component : input.component_vec)
        {
            constant.at(component) *= factor;
        }

        (*inout_constant_map_ptr)[key] = constant;
    }
}

void Stereo::Core::ResolutionInputScaler::clear()
{
    m_changed_constant_map.clear();
}

Analysis::Recipe::ShaderBinding Stereo::Core::ResolutionInputScaler::get_binding(const BindingKey& in_key)
{
    Analysis::Recipe::ShaderBinding result;

    result.index = in_key.second;
    result.kind  = in_key.first;

    return result;
}

Stereo::Core::ResolutionInputScaler::BindingKey Stereo::Core::ResolutionInputScaler::get_key(const Analysis::Recipe::ShaderBinding& in_binding)
{
    return {in_binding.kind,
            in_binding.index};
}

void Stereo::Core::ResolutionInputScaler::on_constants_set(const Analysis::Recipe::ShaderBinding& in_first_binding,
                                                           const uint32_t&                        in_n_constants)
{
    if (m_changed_constant_map.empty() == false)
    {
        const BindingKey first_key      = get_key(in_first_binding);
        const BindingKey end_key        = {first_key.first,
                                           first_key.second + in_n_constants};
        const auto       end_iterator   = m_changed_constant_map.lower_bound(end_key);
        const auto       first_iterator = m_changed_constant_map.lower_bound(first_key);

        m_changed_constant_map.erase(first_iterator,
                                     end_iterator);
    }
}

void Stereo::Core::ResolutionInputScaler::plan_draw(const Analysis::Recipe::ShaderConstantTable& in_constant_table,
                                                    const float&                                 in_scale,
                                                    const InputVector*                           in_pixel_input_vec_ptr,
                                                    const InputVector*                           in_vertex_input_vec_ptr,
                                                    std::vector<ShaderConstantWrite>*            out_write_vec_ptr)
{
    ConstantMap wanted_constant_map;

    out_write_vec_ptr->clear();

    if (in_scale != 1.0f)
    {
        for (const auto* const input_vec_ptr : {in_pixel_input_vec_ptr, in_vertex_input_vec_ptr})
        {
            if (input_vec_ptr != nullptr)
            {
                add_scaled_constants(in_constant_table,
                                     in_scale,
                                     *input_vec_ptr,
                                    &wanted_constant_map);
            }
        }
    }

    for (const auto& changed_constant : m_changed_constant_map)
    {
        const auto wanted_iterator = wanted_constant_map.find(changed_constant.first);

        if (wanted_iterator == wanted_constant_map.end() )
        {
            ShaderConstantWrite write;

            write.binding  = get_binding          (changed_constant.first);
            write.constant = in_constant_table.get(write.binding);

            out_write_vec_ptr->push_back(write);
        }
    }

    for (const auto& wanted_constant : wanted_constant_map)
    {
        const auto changed_iterator = m_changed_constant_map.find(wanted_constant.first);
        const bool is_on_device     = (changed_iterator         != m_changed_constant_map.end() &&
                                       changed_iterator->second == wanted_constant.second);

        if (is_on_device == false)
        {
            ShaderConstantWrite write;

            write.binding  = get_binding(wanted_constant.first);
            write.constant = wanted_constant.second;

            out_write_vec_ptr->push_back(write);
        }
    }

    m_changed_constant_map.swap(wanted_constant_map);
}

void Stereo::Core::ResolutionInputScaler::plan_restoration(const Analysis::Recipe::ShaderConstantTable& in_constant_table,
                                                           std::vector<ShaderConstantWrite>*            out_write_vec_ptr)
{
    constexpr float SCALE = 1.0f;

    plan_draw(in_constant_table,
              SCALE,
              nullptr, /* in_pixel_input_vec_ptr  */
              nullptr, /* in_vertex_input_vec_ptr */
              out_write_vec_ptr);
}
