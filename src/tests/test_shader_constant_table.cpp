/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for ShaderConstantTable.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/shader_constant_table.h"
#include <array>

namespace
{
    Analysis::Recipe::ShaderBinding get_binding(const Analysis::Recipe::ShaderBindingKind& in_kind,
                                                const uint32_t&                            in_index)
    {
        Analysis::Recipe::ShaderBinding result;

        result.index = in_index;
        result.kind  = in_kind;

        return result;
    }
}

TEST(ShaderConstantTable, KeepsTheConstantsOfEachKindApart)
{
    typedef Analysis::Recipe::ShaderConstantTable::Constant Constant;

    constexpr auto PIXEL  = Analysis::Recipe::ShaderBindingKind::PS_FLOAT_CONSTANT;
    constexpr auto VERTEX = Analysis::Recipe::ShaderBindingKind::VS_FLOAT_CONSTANT;

    Analysis::Recipe::ShaderConstantComponent component;
    const std::array<float, 8>                new_f32vec    = {9.0f, 10.0f, 11.0f, 12.0f};
    std::array<float, 8>                      read_f32vec;
    Analysis::Recipe::ShaderConstantTable     table;
    const std::array<float, 8>                vertex_f32vec = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f};

    table.set(get_binding(VERTEX, 4),
              2, /* in_n_constants */
              vertex_f32vec.data() );

    EXPECT_EQ(table.get(get_binding(VERTEX, 5) ), (Constant{5.0f, 6.0f, 7.0f, 8.0f}) );
    EXPECT_EQ(table.get(get_binding(VERTEX, 3) ), Constant() );
    EXPECT_EQ(table.get(get_binding(VERTEX, 6) ), Constant() );
    EXPECT_EQ(table.get(get_binding(PIXEL,  5) ), Constant() );

    /* A call that sets fewer constants leaves the others. */
    table.set(get_binding(VERTEX, 4),
              1, /* in_n_constants */
              new_f32vec.data() );

    table.read(get_binding(VERTEX, 4),
               2, /* in_n_constants */
               read_f32vec.data() );

    EXPECT_EQ(read_f32vec, (std::array<float, 8>{9.0f, 10.0f, 11.0f, 12.0f, 5.0f, 6.0f, 7.0f, 8.0f}) );

    component.binding   = get_binding(VERTEX, 5);
    component.component = 2;

    EXPECT_EQ(table.get_component(component), 7.0f);

    table.clear();

    EXPECT_EQ(table.get(get_binding(VERTEX, 5) ), Constant() );
}
