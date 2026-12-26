/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for EyeDrawPlanner and FlatDrawDepthFinder: what a draw is given for each eye.
 */
#include <gtest/gtest.h>
#include "stereo/core/eye_draw_planner.h"
#include "stereo/core/eye_shift_planner.h"
#include <array>
#include <string>

namespace
{
    constexpr uint32_t CAMERA_REGISTER      = 16;
    constexpr float    CONVERGENCE_DISTANCE = 8.0f;
    constexpr uint32_t DEPTH_REGISTER       = 8;
    constexpr float    EYE_SEPARATION       = 0.5f;
    constexpr uint64_t SMOKE_HASH           = 2;
    constexpr uint64_t SOURCE_HASH          = 1;

    class EyeDrawPlannerTest : public ::testing::Test
    {
    protected:
        EyeDrawPlannerTest()
        {
            Analysis::Recipe::ShaderEditSet edit_set;

            m_matrix.first_constant = CAMERA_REGISTER;

            m_source_shader.code_hash = SOURCE_HASH;
            m_source_shader.draw_mode = Analysis::Recipe::EyeDrawMode::ONCE;

            m_smoke_shader.code_hash                     = SMOKE_HASH;
            m_smoke_shader.flat_depth.binding.index      = DEPTH_REGISTER;
            m_smoke_shader.flat_depth.binding.kind       = Analysis::Recipe::ShaderBindingKind::PS_FLOAT_CONSTANT;
            m_smoke_shader.flat_depth.component_vec      = {3, 0};
            m_smoke_shader.flat_depth.is_enabled         = true;
            m_smoke_shader.flat_depth.source_shader_hash = SOURCE_HASH;

            edit_set.pixel_shader_vec = {m_source_shader, m_smoke_shader};

            m_planner.set_edit_set(edit_set);
            m_planner.begin_frame (EYE_SEPARATION,
                                   CONVERGENCE_DISTANCE);
        }

        static void expect_shifts(const Stereo::Core::EyeShiftArray& in_array,
                                  const Stereo::Core::EyeShiftArray& in_expected_array)
        {
            for (size_t n_eye = 0;
                        n_eye < in_array.size();
                      ++n_eye)
            {
                EXPECT_FLOAT_EQ(in_array.at(n_eye).x_offset,       in_expected_array.at(n_eye).x_offset)       << n_eye;
                EXPECT_FLOAT_EQ(in_array.at(n_eye).x_offset_per_w, in_expected_array.at(n_eye).x_offset_per_w) << n_eye;
            }
        }

        Stereo::Core::EyeDrawPlanner::Draw make_draw(const Analysis::Recipe::EditedPixelShader& in_pixel_shader,
                                                     const bool&                                in_is_shifted) const
        {
            Stereo::Core::EyeDrawPlanner::Draw result;

            result.is_shifted            = in_is_shifted;
            result.pixel_shader_ptr      = &in_pixel_shader;
            result.projection_matrix_ptr = (in_is_shifted) ? &m_matrix
                                                           : nullptr;

            return result;
        }

        Stereo::Core::EyeDrawPlan plan(const Stereo::Core::EyeDrawPlanner::Draw& in_draw)
        {
            std::string               error;
            Stereo::Core::EyeDrawPlan result;

            EXPECT_TRUE(m_planner.plan(in_draw,
                                      &result,
                                      &error) ) << error;

            return result;
        }

        void set_camera(const float& in_x_scale)
        {
            const std::array<float, 16>     matrix_f32vec = {in_x_scale, 0.0f, 0.0f, 0.0f,
                                                             0.0f,       1.0f, 0.0f, 0.0f,
                                                             0.0f,       0.0f, 1.0f, -1.0f,
                                                             0.0f,       0.0f, 1.0f, 0.0f};
            Analysis::Recipe::ShaderBinding first_binding;

            first_binding.index = CAMERA_REGISTER;
            first_binding.kind  = Analysis::Recipe::ShaderBindingKind::VS_FLOAT_CONSTANT;

            m_planner.on_constants_set(first_binding,
                                       4, /* in_n_constants */
                                       matrix_f32vec.data() );
        }

        void set_depths(const std::array<float, 4>& in_depth_f32vec)
        {
            m_planner.on_constants_set(m_smoke_shader.flat_depth.binding,
                                       1, /* in_n_constants */
                                       in_depth_f32vec.data() );
        }

        static Stereo::Core::EyeShiftArray get_shifts(const float& in_x_scale)
        {
            return Stereo::Core::EyeShiftPlanner::plan_eyes(EYE_SEPARATION,
                                                            CONVERGENCE_DISTANCE,
                                                            in_x_scale);
        }

        Analysis::APIDumpAnalysis::ShaderPositionMatrix m_matrix;
        Stereo::Core::EyeDrawPlanner                    m_planner;
        Analysis::Recipe::EditedPixelShader             m_scene_shader;
        Analysis::Recipe::EditedPixelShader             m_smoke_shader;
        Analysis::Recipe::EditedPixelShader             m_source_shader;
    };
}

TEST_F(EyeDrawPlannerTest, TheFirstDrawOfTheSceneGivesTheCameraOfTheFrame)
{
    const auto scene_draw = make_draw(m_scene_shader,
                                      true); /* in_is_shifted */

    set_camera(2.0f);

    const auto first_plan = plan(scene_draw);

    EXPECT_TRUE  (first_plan.has_projection);
    EXPECT_NEAR  (first_plan.projection.x_scale, 2.0f, 1.0e-5f);
    expect_shifts(first_plan.vertex_shift_array, get_shifts(2.0f) );
    expect_shifts(first_plan.pixel_shift_array,  get_shifts(2.0f) );

    /* Another camera in the frame does not move the eyes. */
    set_camera(3.0f);

    expect_shifts(plan(scene_draw).vertex_shift_array, get_shifts(2.0f) );

    m_planner.begin_frame(EYE_SEPARATION,
                          CONVERGENCE_DISTANCE);

    expect_shifts(plan(scene_draw).vertex_shift_array, get_shifts(3.0f) );
}

TEST_F(EyeDrawPlannerTest, ThePlanHasTheSizeThatTheRecipeSays)
{
    set_camera(1.0f);

    for (const auto& mode : {Analysis::Recipe::ResolutionMode::FIXED, Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE})
    {
        auto pixel_shader = m_scene_shader;

        pixel_shader.resolution_mode = mode;

        EXPECT_EQ(plan(make_draw(pixel_shader,
                                 true) ).resolution_mode, /* in_is_shifted */
                  mode);
    }
}

TEST_F(EyeDrawPlannerTest, WhatIsMadeOnceHasTheShiftOfTheLeftEye)
{
    set_camera(1.0f);

    plan(make_draw(m_scene_shader,
                   true) ); /* in_is_shifted */

    const auto once_plan = plan(make_draw(m_source_shader,
                                          true) ); /* in_is_shifted */
    auto       expected  = get_shifts(1.0f);

    expected.at(1) = expected.at(0);

    EXPECT_FALSE (once_plan.has_projection);
    expect_shifts(once_plan.vertex_shift_array, expected);

    /* A vertex shader that is not shifted leaves the pixel shader its shift. */
    const auto flat_plan = plan(make_draw(m_scene_shader,
                                          false) ); /* in_is_shifted */

    EXPECT_FALSE (flat_plan.has_projection);
    expect_shifts(flat_plan.vertex_shift_array, Stereo::Core::EyeShiftArray() );
    expect_shifts(flat_plan.pixel_shift_array,  get_shifts(1.0f) );
}

TEST_F(EyeDrawPlannerTest, FlatDrawsHaveTheDepthsOfTheirSource)
{
    const auto smoke_draw  = make_draw(m_smoke_shader,
                                       false); /* in_is_shifted */
    const auto source_draw = make_draw(m_source_shader,
                                       false); /* in_is_shifted */

    set_camera(1.0f);

    plan(make_draw(m_scene_shader,
                   true) ); /* in_is_shifted */

    for (const float distance : {4.0f, 8.0f})
    {
        set_depths({distance, 0.0f, 0.0f, distance * 2.0f});

        plan(source_draw);

        /* The constant has something else in it by the time of the flat draws. */
        set_depths({-1.0f, -1.0f, -1.0f, -1.0f});

        for (const float depth : {distance * 2.0f, distance})
        {
            const auto                  smoke_plan = plan(smoke_draw);
            Stereo::Core::EyeShiftArray expected;
            const auto                  scene      = get_shifts(1.0f);

            for (size_t n_eye = 0;
                        n_eye < expected.size();
                      ++n_eye)
            {
                expected.at(n_eye).x_offset = scene.at(n_eye).x_offset / depth + scene.at(n_eye).x_offset_per_w;
            }

            expect_shifts(smoke_plan.pixel_shift_array, expected);
        }
    }
}

TEST_F(EyeDrawPlannerTest, AFlatDrawWithoutADepthIsRefused)
{
    std::string               error;
    Stereo::Core::EyeDrawPlan refused_plan;
    const auto                smoke_draw  = make_draw(m_smoke_shader,
                                                      false); /* in_is_shifted */
    const auto                source_draw = make_draw(m_source_shader,
                                                      false); /* in_is_shifted */

    EXPECT_FALSE(m_planner.plan(smoke_draw, &refused_plan, &error) );
    EXPECT_NE   (error.find("was not made yet"), std::string::npos) << error;

    set_depths({1.0f, 1.0f, 1.0f, 1.0f});

    plan(source_draw);
    plan(smoke_draw);
    plan(smoke_draw);

    EXPECT_FALSE(m_planner.plan(smoke_draw, &refused_plan, &error) );
    EXPECT_NE   (error.find("makes more of them"), std::string::npos) << error;

    set_depths({1.0f, 1.0f, 1.0f, 0.0f});

    plan(source_draw);

    EXPECT_FALSE(m_planner.plan(smoke_draw, &refused_plan, &error) );
    EXPECT_NE   (error.find("has no depth in it"), std::string::npos) << error;
}
