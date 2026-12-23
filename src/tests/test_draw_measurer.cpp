/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Checks that a draw is measured the same whether its matrices come one by one, or as the one matrix that a shader reads.
 */
#include <gtest/gtest.h>
#include "analysis/api_dump_analysis/draw_measurer.h"
#include <array>
#include <math.h>
#include <memory>
#include <string.h>
#include <vector>

namespace
{
    typedef std::array<float, 16> Matrix;

    class DrawMeasurerTest : public ::testing::Test
    {
    protected:
        /* A constant with a meaning, as a fixed-function API gives it. */
        void add_constant(const Analysis::APIDumpAnalysis::ConstantSemantic& in_semantic,
                          const Matrix&                                      in_f32mat)
        {
            Analysis::APIDumpAnalysis::ConstantState state;
            const uint64_t                           offset = m_constant_state_map.size() * sizeof(in_f32mat);

            state.update.semantic = in_semantic;

            state.update.value_u8_vec.resize(sizeof(in_f32mat) );

            ::memcpy(state.update.value_u8_vec.data(),
                     in_f32mat.data(),
                     sizeof(in_f32mat) );

            m_constant_state_map[std::make_tuple(Analysis::APIDumpAnalysis::ConstantBlockKind::FIXED_FUNCTION_STATE,
                                                 0u,
                                                 offset,
                                                 static_cast<uint64_t>(sizeof(in_f32mat) ) )] = state;
        }

        Analysis::APIDumpAnalysis::DrawFacts measure_facts(const Analysis::APIDumpAnalysis::DrawDescription& in_draw)
        {
            Analysis::APIDumpAnalysis::DrawFacts result;
            bool                                 has_seen_3d_draw = false;

            Analysis::APIDumpAnalysis::DrawMeasurer::record_draw_facts(in_draw,
                                                                       {},
                                                                       true, /* in_keeps_history */
                                                                       m_constant_state_map,
                                                                       Analysis::APIDumpAnalysis::Viewport(),
                                                                      &has_seen_3d_draw,
                                                                      &result);

            return result;
        }

        /* A draw whose vertices the matrix moves, if there is one, and the constants otherwise. */
        static Analysis::APIDumpAnalysis::DrawDescription make_draw(const Matrix* in_position_f32mat_ptr)
        {
            auto                                       geometry_ptr = std::make_shared<Analysis::APIDumpAnalysis::GeometrySample>();
            Analysis::APIDumpAnalysis::DrawDescription result;

            geometry_ptr->position_vec = {{0.0f,  0.0f,  0.0f},
                                          {1.0f,  0.5f,  0.0f},
                                          {-1.0f, 0.5f,  2.0f},
                                          {0.0f,  -1.0f, 5.0f},
                                          {40.0f, 0.0f,  0.0f}, /* outside the picture */
                                          {0.0f,  0.0f,  -9.0f} /* behind the camera   */};

            result.geometry_ptr = geometry_ptr;
            result.vertex_count = static_cast<uint32_t>(geometry_ptr->position_vec.size() );

            if (in_position_f32mat_ptr != nullptr)
            {
                result.position_f32mat         = *in_position_f32mat_ptr;
                result.vertex_transform_source = Analysis::APIDumpAnalysis::VertexTransformSource::POSITION_MATRIX;
            }

            return result;
        }

        static Matrix multiply(const Matrix& in_a_f32mat,
                               const Matrix& in_b_f32mat)
        {
            constexpr size_t N_COLUMNS = 4;

            Matrix result_f32mat = {};

            for (size_t n_element = 0;
                        n_element < result_f32mat.size();
                      ++n_element)
            {
                for (size_t n_term = 0;
                            n_term < N_COLUMNS;
                          ++n_term)
                {
                    result_f32mat.at(n_element) += in_a_f32mat.at(n_element / N_COLUMNS * N_COLUMNS + n_term) *
                                                   in_b_f32mat.at(n_term * N_COLUMNS + n_element % N_COLUMNS);
                }
            }

            return result_f32mat;
        }

        Analysis::APIDumpAnalysis::ConstantStateMap m_constant_state_map;
    };
}

TEST_F(DrawMeasurerTest, OneMatrixMeasuresTheSameAsItsParts)
{
    constexpr float FAR_PLANE  = 100.0f;
    constexpr float NEAR_PLANE = 0.5f;
    constexpr float SCALE_X    = 1.25f;
    constexpr float SCALE_Y    = 1.75f;
    constexpr float SCALE_Z    = FAR_PLANE / (FAR_PLANE - NEAR_PLANE);

    const float cosine = ::cosf(0.3f);
    const float sine   = ::sinf(0.3f);

    /* An object of double size that is turned and moved, and a camera that is turned the other way. */
    const Matrix model_f32mat      = {2.0f * cosine, 0.0f, -2.0f * sine,   0.0f,
                                      0.0f,          2.0f, 0.0f,           0.0f,
                                      2.0f * sine,   0.0f, 2.0f * cosine,  0.0f,
                                      0.5f,          0.2f, 4.0f,           1.0f};
    const Matrix view_f32mat       = {1.0f, 0.0f,    0.0f,   0.0f,
                                      0.0f, cosine,  sine,   0.0f,
                                      0.0f, -sine,   cosine, 0.0f,
                                      0.0f, 0.0f,    3.0f,   1.0f};
    const Matrix projection_f32mat = {SCALE_X, 0.0f,    0.0f,                  0.0f,
                                      0.0f,    SCALE_Y, 0.0f,                  0.0f,
                                      0.0f,    0.0f,    SCALE_Z,               1.0f,
                                      0.0f,    0.0f,    -NEAR_PLANE * SCALE_Z, 0.0f};

    add_constant(Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_MATRIX,
                 model_f32mat);
    add_constant(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                 view_f32mat);
    add_constant(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                 projection_f32mat);

    const Matrix model_view_f32mat = multiply (model_f32mat,
                                               view_f32mat);
    const Matrix position_f32mat   = multiply (model_view_f32mat,
                                               projection_f32mat);
    const auto   draw_by_matrix    = make_draw(&position_f32mat);
    const auto   draw_by_parts     = make_draw(nullptr);

    Analysis::APIDumpAnalysis::PassDepth depth_by_matrix;
    Analysis::APIDumpAnalysis::PassDepth depth_by_parts;

    Analysis::APIDumpAnalysis::DrawMeasurer::record_draw_depth(draw_by_matrix,
                                                               m_constant_state_map,
                                                              &depth_by_matrix);
    Analysis::APIDumpAnalysis::DrawMeasurer::record_draw_depth(draw_by_parts,
                                                               m_constant_state_map,
                                                              &depth_by_parts);

    const auto coverage_by_matrix = Analysis::APIDumpAnalysis::DrawMeasurer::record_draw_surface_depth(draw_by_matrix,
                                                                                                       m_constant_state_map,
                                                                                                      &depth_by_matrix);
    const auto coverage_by_parts  = Analysis::APIDumpAnalysis::DrawMeasurer::record_draw_surface_depth(draw_by_parts,
                                                                                                       m_constant_state_map,
                                                                                                      &depth_by_parts);

    EXPECT_FALSE(depth_by_parts.depth_histogram.is_empty        () );
    EXPECT_FALSE(depth_by_parts.surface_depth_histogram.is_empty() );
    EXPECT_EQ   (coverage_by_matrix,
                 coverage_by_parts);
    EXPECT_NEAR (depth_by_matrix.projection_scale.mean,
                 SCALE_X,
                 1.0e-4f);

    for (uint32_t n_bin = 0;
                  n_bin < Analysis::APIDumpAnalysis::DepthHistogram::get_n_bins();
                ++n_bin)
    {
        EXPECT_EQ(depth_by_matrix.depth_histogram.get_weight(n_bin),
                  depth_by_parts.depth_histogram.get_weight (n_bin) )         << n_bin;
        EXPECT_EQ(depth_by_matrix.surface_depth_histogram.get_weight(n_bin),
                  depth_by_parts.surface_depth_histogram.get_weight (n_bin) ) << n_bin;
    }

    const auto facts_by_matrix = measure_facts(draw_by_matrix);
    const auto facts_by_parts  = measure_facts(draw_by_parts);

    EXPECT_EQ  (facts_by_matrix.n_draws_flat_layer,
                0u);
    EXPECT_EQ  (facts_by_matrix.n_draws_with_footprint,
                1u);
    EXPECT_NEAR(facts_by_matrix.area_fraction_max,
                facts_by_parts.area_fraction_max,
                1.0e-4f);
    EXPECT_NEAR(facts_by_matrix.view_depth_max,
                facts_by_parts.view_depth_max,
                1.0e-3f);
    EXPECT_NEAR(facts_by_matrix.view_depth_min,
                facts_by_parts.view_depth_min,
                1.0e-3f);
    EXPECT_NEAR(facts_by_matrix.x_max,
                facts_by_parts.x_max,
                1.0e-3f);
    EXPECT_NEAR(facts_by_matrix.y_min,
                facts_by_parts.y_min,
                1.0e-3f);
}

TEST_F(DrawMeasurerTest, AMatrixWithTheSameWEverywhereIsAFlatLayer)
{
    /* Pixels of a picture of 800x600 to clip space, times 2 (w is 2, too). */
    const Matrix position_f32mat = {4.0f / 800.0f, 0.0f,           0.0f, 0.0f,
                                    0.0f,          -4.0f / 600.0f, 0.0f, 0.0f,
                                    0.0f,          0.0f,           0.0f, 0.0f,
                                    -2.0f,         2.0f,           0.0f, 2.0f};
    const auto   draw            = make_draw(&position_f32mat);

    Analysis::APIDumpAnalysis::PassDepth    depth;
    const auto                              facts     = measure_facts(draw);
    Analysis::APIDumpAnalysis::DrawMatrices matrices;
    const bool                              has_depth = Analysis::APIDumpAnalysis::DrawMeasurer::find_draw_matrices(draw,
                                                                                                                    m_constant_state_map,
                                                                                                                   &matrices);

    Analysis::APIDumpAnalysis::DrawMeasurer::record_draw_depth(draw,
                                                               m_constant_state_map,
                                                              &depth);

    EXPECT_FALSE(has_depth);
    EXPECT_TRUE (matrices.is_orthographic);
    EXPECT_TRUE (depth.depth_histogram.is_empty() );
    EXPECT_EQ   (facts.n_draws_flat_layer,
                 1u);

    /* The vertex at x = 40 pixels. */
    EXPECT_NEAR (facts.x_max,
                 -0.9f,
                 1.0e-4f);
}

TEST_F(DrawMeasurerTest, WithoutAMatrixThereIsNoDepth)
{
    const Matrix zero_f32mat   = {};
    auto         unknown_draw  = make_draw(nullptr);
    const Matrix unused_f32mat = {1.0f, 0.0f, 0.0f, 0.0f,
                                  0.0f, 1.0f, 0.0f, 0.0f,
                                  0.0f, 0.0f, 1.0f, 0.0f,
                                  0.0f, 0.0f, 5.0f, 1.0f};
    const auto   zero_draw     = make_draw(&zero_f32mat);

    /* The constants have a matrix, which is not that of the shader. */
    add_constant(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                 unused_f32mat);

    unknown_draw.vertex_transform_source = Analysis::APIDumpAnalysis::VertexTransformSource::UNKNOWN;

    const Analysis::APIDumpAnalysis::DrawDescription* const draw_ptr_array[] = {&unknown_draw, &zero_draw};

    for (const auto* draw_ptr : draw_ptr_array)
    {
        Analysis::APIDumpAnalysis::DrawMatrices matrices;
        const bool                              has_depth = Analysis::APIDumpAnalysis::DrawMeasurer::find_draw_matrices(*draw_ptr,
                                                                                                                        m_constant_state_map,
                                                                                                                       &matrices);

        EXPECT_FALSE(has_depth);
        EXPECT_FALSE(matrices.has_projection);
        EXPECT_FALSE(matrices.has_view);
        EXPECT_FALSE(matrices.is_orthographic);
        EXPECT_FALSE(matrices.is_perspective);
    }
}

TEST_F(DrawMeasurerTest, TheProjectionIsFoundInTheConstantsOfAShader)
{
    constexpr float FAR_PLANE  = 100.0f;
    constexpr float NEAR_PLANE = 0.5f;
    constexpr float SCALE_X    = 1.25f;
    constexpr float SCALE_Z    = FAR_PLANE / (FAR_PLANE - NEAR_PLANE);
    constexpr float SHIFT_Z    = -NEAR_PLANE * SCALE_Z;
    constexpr float Z_OF_VIEW  = 3.0f;

    /* The camera is moved along z: each constant makes one coordinate of clip space. */
    const Matrix constant_f32vec = {SCALE_X, 0.0f, 0.0f,    0.0f,
                                    0.0f,    1.0f, 0.0f,    0.0f,
                                    0.0f,    0.0f, SCALE_Z, SCALE_Z * Z_OF_VIEW + SHIFT_Z,
                                    0.0f,    0.0f, 1.0f,    Z_OF_VIEW};
    const auto   position_f32mat = Analysis::APIDumpAnalysis::DrawMeasurer::make_position_matrix(Analysis::APIDumpAnalysis::ShaderMatrixLayout::ROWS,
                                                                                                 constant_f32vec.data() );

    /* The translation is in the last row. */
    EXPECT_EQ(position_f32mat.at(15),
              Z_OF_VIEW);

    Analysis::APIDumpAnalysis::DrawProjection projection;

    projection.call_index = 7;

    ASSERT_TRUE(Analysis::APIDumpAnalysis::DrawMeasurer::find_projection(position_f32mat,
                                                                        &projection) );
    EXPECT_EQ  (projection.call_index,
                7u);
    EXPECT_NEAR(projection.x_scale,
                SCALE_X,
                1.0e-5f);
    EXPECT_NEAR(projection.z_scale,
                SCALE_Z,
                1.0e-5f);
    EXPECT_NEAR(projection.z_shift,
                SHIFT_Z,
                1.0e-5f);

    /* w is the same everywhere: no camera. */
    const Matrix flat_f32mat = {1.0f, 0.0f, 0.0f, 0.0f,
                                0.0f, 1.0f, 0.0f, 0.0f,
                                0.0f, 0.0f, 1.0f, 0.0f,
                                0.0f, 0.0f, 0.0f, 1.0f};

    EXPECT_FALSE(Analysis::APIDumpAnalysis::DrawMeasurer::find_projection(flat_f32mat,
                                                                         &projection) );
}

TEST_F(DrawMeasurerTest, AScaledModelDoesNotChangeTheScaleOfTheCamera)
{
    std::vector<Analysis::APIDumpAnalysis::DrawProjection> projection_vec;

    EXPECT_EQ(Analysis::APIDumpAnalysis::DrawMeasurer::get_median_x_scale(projection_vec),
              0.0f);

    for (const float& x_scale : {1.5f, 9.0f, 1.5f, 0.1f, 1.5f})
    {
        Analysis::APIDumpAnalysis::DrawProjection projection;

        projection.x_scale = x_scale;

        projection_vec.push_back(projection);
    }

    EXPECT_EQ(Analysis::APIDumpAnalysis::DrawMeasurer::get_median_x_scale(projection_vec),
              1.5f);
}
