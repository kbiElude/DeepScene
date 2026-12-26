/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/flat_draw_depth_finder.h"

#include <algorithm>

void Stereo::Core::FlatDrawDepthFinder::clear()
{
    for (auto& source_pair : m_source_map)
    {
        source_pair.second.is_known = false;
    }
}

bool Stereo::Core::FlatDrawDepthFinder::on_draw(const Analysis::Recipe::EditedPixelShader&   in_pixel_shader,
                                                const Analysis::Recipe::ShaderConstantTable& in_constant_table,
                                                bool*                                        out_is_flat_ptr,
                                                float*                                       out_depth_ptr,
                                                std::string*                                 out_error_ptr)
{
    bool result = true;

    for (auto& source_pair : m_source_map)
    {
        DepthSource& source = source_pair.second;

        if (source.flat_depth.source_shader_hash == in_pixel_shader.code_hash)
        {
            source.depth_constant = in_constant_table.get(source.flat_depth.binding);
            source.is_known       = true;
            source.n_draws        = 0;
        }
    }

    *out_is_flat_ptr = in_pixel_shader.flat_depth.is_enabled;

    if (*out_is_flat_ptr)
    {
        const auto&  component_vec = in_pixel_shader.flat_depth.component_vec;
        DepthSource& source        = m_source_map.at(in_pixel_shader.code_hash);

        if (source.is_known == false)
        {
            *out_error_ptr = "A draw needs its depth from a constant of another draw (flat_depth), and that draw was not made yet.";
            result         = false;
        }
        else
        if (source.n_draws >= component_vec.size() )
        {
            *out_error_ptr = "The recipe has the depths of "                                                 +
                             std::to_string(component_vec.size() )                                           +
                             " draws in a row (flat_depth), and the application makes more of them.";
            result         = false;
        }
        else
        {
            const uint32_t component = component_vec.at(source.n_draws);

            *out_depth_ptr = source.depth_constant.at(component);

            source.n_draws++;

            if ((*out_depth_ptr > 0.0f) == false)
            {
                *out_error_ptr = "The constant that the recipe names for the depth of a draw (flat_depth) has no depth in it.";
                result         = false;
            }
            else
            if (source.flat_depth.spread > 1.0f)
            {
                *out_depth_ptr = spread_depth(source.flat_depth,
                                              source.depth_constant,
                                              *out_depth_ptr);
            }
        }
    }

    return result;
}

void Stereo::Core::FlatDrawDepthFinder::set_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set)
{
    m_source_map.clear();

    for (const auto& pixel_shader : in_edit_set.pixel_shader_vec)
    {
        if (pixel_shader.flat_depth.is_enabled)
        {
            m_source_map[pixel_shader.code_hash].flat_depth = pixel_shader.flat_depth;
        }
    }
}

float Stereo::Core::FlatDrawDepthFinder::spread_depth(const Analysis::Recipe::FlatDepth&                     in_flat_depth,
                                                      const Analysis::Recipe::ShaderConstantTable::Constant& in_depth_constant,
                                                      const float&                                           in_depth)
{
    constexpr float HALF = 0.5f;

    float far_depth  = in_depth;
    float near_depth = in_depth;
    float result     = in_depth;

    for (const uint32_t component : in_flat_depth.component_vec)
    {
        const float depth = in_depth_constant.at(component);

        /* The other draws of the row may have no depth. */
        if (depth > 0.0f)
        {
            far_depth  = (std::max)(far_depth,
                                    depth);
            near_depth = (std::min)(near_depth,
                                    depth);
        }
    }

    const float middle_depth = (near_depth + far_depth) * HALF;

    if (middle_depth > near_depth)
    {
        const float max_spread = middle_depth * HALF / (middle_depth - near_depth);
        const float spread     = (std::min)(in_flat_depth.spread,
                                            (std::max)(max_spread,
                                                       1.0f) );

        result = middle_depth + (in_depth - middle_depth) * spread;
    }

    return result;
}
