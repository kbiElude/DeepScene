/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/recipe/shader_constant_table.h"

#include <cstring>

void Analysis::Recipe::ShaderConstantTable::clear()
{
    m_constant_vec_map.clear();
}

Analysis::Recipe::ShaderConstantTable::Constant Analysis::Recipe::ShaderConstantTable::get(const ShaderBinding& in_binding) const
{
    constexpr uint32_t N_CONSTANTS = 1;

    Constant result;

    read(in_binding,
         N_CONSTANTS,
         result.data() );

    return result;
}

float Analysis::Recipe::ShaderConstantTable::get_component(const ShaderConstantComponent& in_component) const
{
    const Constant constant = get(in_component.binding);

    return constant.at(in_component.component);
}

void Analysis::Recipe::ShaderConstantTable::read(const ShaderBinding& in_first_binding,
                                                 const uint32_t&      in_n_constants,
                                                 float*               out_data_ptr) const
{
    const auto constants_iterator = m_constant_vec_map.find(in_first_binding.kind);

    for (uint32_t n_constant = 0;
                  n_constant < in_n_constants;
                ++n_constant)
    {
        Constant     constant = {};
        const size_t index    = static_cast<size_t>(in_first_binding.index) + n_constant;

        if (constants_iterator != m_constant_vec_map.end() )
        {
            const auto& constant_vec = constants_iterator->second;

            if (index < constant_vec.size() )
            {
                constant = constant_vec.at(index);
            }
        }

        std::memcpy(out_data_ptr + static_cast<size_t>(n_constant) * N_COMPONENTS,
                    constant.data(),
                    sizeof(constant) );
    }
}

void Analysis::Recipe::ShaderConstantTable::set(const ShaderBinding& in_first_binding,
                                                const uint32_t&      in_n_constants,
                                                const float*         in_data_ptr)
{
    auto&        constant_vec    = m_constant_vec_map[in_first_binding.kind];
    const size_t n_end_constants = static_cast<size_t>(in_first_binding.index) + in_n_constants;

    if (in_n_constants > 0)
    {
        if (constant_vec.size() < n_end_constants)
        {
            constant_vec.resize(n_end_constants);
        }

        std::memcpy(&constant_vec.at(in_first_binding.index),
                    in_data_ptr,
                    in_n_constants * sizeof(Constant) );
    }
}
