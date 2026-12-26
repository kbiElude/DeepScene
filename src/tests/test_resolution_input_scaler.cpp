/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for ResolutionInputScaler: a device that gets what the class asks for always has the numbers that the next draw needs.
 */
#include <gtest/gtest.h>
#include "stereo/core/resolution_input_scaler.h"
#include <array>
#include <map>
#include <random>
#include <utility>
#include <vector>

namespace
{
    constexpr auto  PIXEL  = Analysis::Recipe::ShaderBindingKind::PS_FLOAT_CONSTANT;
    constexpr float SCALE  = 2.0f;
    constexpr auto  VERTEX = Analysis::Recipe::ShaderBindingKind::VS_FLOAT_CONSTANT;

    typedef Analysis::Recipe::ShaderConstantTable::Constant                             Constant;
    typedef std::map<std::pair<Analysis::Recipe::ShaderBindingKind, uint32_t>, Constant> ConstantMap;
    typedef Stereo::Core::ResolutionInputScaler::InputVector                            InputVector;

    Analysis::Recipe::ResolutionInput get_input(const Analysis::Recipe::ShaderBindingKind& in_kind,
                                                const uint32_t&                            in_register,
                                                const std::vector<uint32_t>&               in_component_vec,
                                                const Analysis::Recipe::ResolutionScaling& in_scaling)
    {
        Analysis::Recipe::ResolutionInput result;

        result.binding.index = in_register;
        result.binding.kind  = in_kind;
        result.component_vec = in_component_vec;
        result.scaling       = in_scaling;

        return result;
    }

    class ResolutionInputScalerTest : public ::testing::Test
    {
    protected:
        /* Returns how many constants the device was given. */
        size_t plan_draw(const float&       in_scale,
                         const InputVector* in_pixel_input_vec_ptr,
                         const InputVector* in_vertex_input_vec_ptr)
        {
            std::vector<Stereo::Core::ShaderConstantWrite> write_vec;

            m_scaler.plan_draw(m_table,
                               in_scale,
                               in_pixel_input_vec_ptr,
                               in_vertex_input_vec_ptr,
                              &write_vec);

            for (const auto& write : write_vec)
            {
                m_device_map[{write.binding.kind, write.binding.index}] = write.constant;
            }

            return write_vec.size();
        }

        void set(const Analysis::Recipe::ShaderBindingKind& in_kind,
                 const uint32_t&                            in_register,
                 const std::vector<Constant>&               in_constant_vec)
        {
            Analysis::Recipe::ShaderBinding binding;
            const uint32_t                  n_constants = static_cast<uint32_t>(in_constant_vec.size() );

            binding.index = in_register;
            binding.kind  = in_kind;

            m_table.set              (binding, n_constants, in_constant_vec.front().data() );
            m_scaler.on_constants_set(binding, n_constants);

            for (uint32_t n_constant = 0;
                          n_constant < n_constants;
                        ++n_constant)
            {
                m_app_map   [{in_kind, in_register + n_constant}] = in_constant_vec.at(n_constant);
                m_device_map[{in_kind, in_register + n_constant}] = in_constant_vec.at(n_constant);
            }
        }

        ConstantMap                           m_app_map;
        ConstantMap                           m_device_map;
        Stereo::Core::ResolutionInputScaler   m_scaler;
        Analysis::Recipe::ShaderConstantTable m_table;
    };
}

TEST_F(ResolutionInputScalerTest, GivesALargerDrawItsNumbersAndTheNextOneThoseOfTheApplication)
{
    const InputVector pixel_input_vec  = {get_input(PIXEL,  7, {0, 1}, Analysis::Recipe::ResolutionScaling::DIVIDED)};
    const InputVector vertex_input_vec = {get_input(VERTEX, 7, {2},    Analysis::Recipe::ResolutionScaling::MULTIPLIED)};

    set(PIXEL,  7, {{1.0f, 2.0f, 3.0f, 4.0f} });
    set(VERTEX, 7, {{5.0f, 6.0f, 7.0f, 8.0f} });

    EXPECT_EQ(plan_draw(SCALE, &pixel_input_vec, &vertex_input_vec), 2u);
    EXPECT_EQ((m_device_map[{PIXEL,  7}]), (Constant{0.5f, 1.0f, 3.0f,  4.0f}) );
    EXPECT_EQ((m_device_map[{VERTEX, 7}]), (Constant{5.0f, 6.0f, 14.0f, 8.0f}) );

    /* The same again needs nothing. */
    EXPECT_EQ(plan_draw(SCALE, &pixel_input_vec, &vertex_input_vec), 0u);

    /* The next draw uses the register of the pixel shader for something else. */
    EXPECT_EQ(plan_draw(SCALE, nullptr, &vertex_input_vec), 1u);
    EXPECT_EQ((m_device_map[{PIXEL, 7}]), (m_app_map[{PIXEL, 7}]) );

    /* A target that keeps its size. */
    EXPECT_EQ(plan_draw(1.0f, &pixel_input_vec, &vertex_input_vec), 1u);
    EXPECT_EQ(m_device_map, m_app_map);
}

TEST_F(ResolutionInputScalerTest, WhatTheApplicationSetsAgainIsNotGivenBack)
{
    const InputVector input_vec = {get_input(PIXEL, 7, {0}, Analysis::Recipe::ResolutionScaling::DIVIDED)};

    set(PIXEL, 7, {{1.0f, 0.0f, 0.0f, 0.0f} });

    EXPECT_EQ(plan_draw(SCALE, &input_vec, nullptr), 1u);

    /* In the middle of others, and to a number that the device had before. */
    set(PIXEL, 6, {{9.0f, 9.0f, 9.0f, 9.0f}, {0.5f, 0.0f, 0.0f, 0.0f}, {9.0f, 9.0f, 9.0f, 9.0f} });

    EXPECT_EQ(plan_draw(1.0f, nullptr, nullptr), 0u);
    EXPECT_EQ(m_device_map, m_app_map);

    EXPECT_EQ(plan_draw(SCALE, &input_vec, nullptr), 1u);
    EXPECT_EQ((m_device_map[{PIXEL, 7}]), (Constant{0.25f, 0.0f, 0.0f, 0.0f}) );
}

TEST_F(ResolutionInputScalerTest, TwoInputsCanBeInOneConstant)
{
    const InputVector input_vec = {get_input(PIXEL, 3, {0}, Analysis::Recipe::ResolutionScaling::DIVIDED),
                                   get_input(PIXEL, 3, {3}, Analysis::Recipe::ResolutionScaling::MULTIPLIED)};

    set(PIXEL, 3, {{8.0f, 8.0f, 8.0f, 8.0f} });

    EXPECT_EQ(plan_draw(SCALE, &input_vec, nullptr), 1u);
    EXPECT_EQ((m_device_map[{PIXEL, 3}]), (Constant{4.0f, 8.0f, 8.0f, 16.0f}) );
}

TEST_F(ResolutionInputScalerTest, RandomCallsAlwaysLeaveTheDeviceWithWhatTheDrawNeeds)
{
    constexpr uint32_t N_CALLS     = 20000;
    constexpr uint32_t N_REGISTERS = 6;
    constexpr uint32_t N_SHADERS   = 8;

    std::vector<InputVector> pixel_input_vec_vec;
    std::mt19937             random_engine(99);
    std::vector<InputVector> vertex_input_vec_vec;

    const auto random_func = [&](const uint32_t& in_n_values)
    {
        return static_cast<uint32_t>(random_engine() % in_n_values);
    };
    const auto make_inputs_func = [&](const Analysis::Recipe::ShaderBindingKind& in_kind)
    {
        InputVector result;

        for (uint32_t n_register = 0;
                      n_register < N_REGISTERS;
                    ++n_register)
        {
            if (random_func(3) == 0)
            {
                result.push_back(get_input(in_kind,
                                           n_register,
                                           {random_func(4)},
                                           (random_func(2) == 0) ? Analysis::Recipe::ResolutionScaling::DIVIDED
                                                                 : Analysis::Recipe::ResolutionScaling::MULTIPLIED) );
            }
        }

        return result;
    };

    for (uint32_t n_shader = 0;
                  n_shader < N_SHADERS;
                ++n_shader)
    {
        pixel_input_vec_vec.push_back (make_inputs_func(PIXEL) );
        vertex_input_vec_vec.push_back(make_inputs_func(VERTEX) );
    }

    for (const auto& kind : {PIXEL, VERTEX})
    {
        set(kind, 0, std::vector<Constant>(N_REGISTERS, Constant{1.0f, 2.0f, 3.0f, 4.0f}) );
    }

    for (uint32_t n_call = 0;
                  n_call < N_CALLS;
                ++n_call)
    {
        if (random_func(2) == 0)
        {
            const uint32_t first_register = random_func(N_REGISTERS);
            const uint32_t n_constants    = 1 + random_func(N_REGISTERS - first_register);
            const float    value          = static_cast<float>(random_func(4) );

            set((random_func(2) == 0) ? PIXEL
                                      : VERTEX,
                first_register,
                std::vector<Constant>(n_constants, Constant{value, value + 1.0f, value, value + 2.0f}) );
        }
        else
        {
            ConstantMap  expected_map     = m_app_map;
            const auto&  pixel_input_vec  = pixel_input_vec_vec.at (random_func(N_SHADERS) );
            const float  scale            = (random_func(3) == 0) ? 1.0f
                                                                  : SCALE;
            const auto&  vertex_input_vec = vertex_input_vec_vec.at(random_func(N_SHADERS) );

            for (const auto* input_vec_ptr : {&pixel_input_vec, &vertex_input_vec})
            {
                for (const auto& input : *input_vec_ptr)
                {
                    float& number = expected_map[{input.binding.kind, input.binding.index}].at(input.component_vec.front() );

                    number = (input.scaling == Analysis::Recipe::ResolutionScaling::DIVIDED) ? number / scale
                                                                                             : number * scale;
                }
            }

            plan_draw(scale, &pixel_input_vec, &vertex_input_vec);

            ASSERT_EQ(m_device_map, expected_map) << n_call;
        }
    }
}
