/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Checks of the model builder with events made up by hand: where passes begin and end, and what their keys do and do not
 * depend on.
 */
#include <gtest/gtest.h>
#include "analysis/api_dump_analysis/draw_measurer.h"
#include "analysis/api_dump_analysis/resource_access_tracker.h"
#include "model_test_helper.h"
#include <algorithm>
#include <set>

TEST(ModelBuilder, AFrameWithoutWorkHasNoPasses)
{
    Tests::ModelTestHelper helper;

    helper.end_frame();

    const auto& model = helper.get_model();

    ASSERT_EQ(model.frame_record_vec.size(),
              1u);
    EXPECT_EQ(model.frame_record_vec.at(0).n_passes,
              0u);
    EXPECT_EQ(model.frame_record_vec.at(0).n_draws,
              0u);
    EXPECT_TRUE(model.frame_shape_interner.get_structure(model.frame_record_vec.at(0).shape_id).pass_structure_id_vec.empty() );
}

TEST(ModelBuilder, DrawsToOneTargetAreOnePass)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind(swapchain_image);
    helper.draw(0, 3);
    helper.draw(0, 6);
    helper.draw(0, 9);
    helper.end_frame();

    const auto& model = helper.get_model();

    ASSERT_EQ(model.frame_record_vec.size(),
              1u);
    EXPECT_EQ(model.frame_record_vec.at(0).n_passes,
              1u);
    EXPECT_EQ(model.frame_record_vec.at(0).n_draws,
              3u);

    const auto entry_ptr_vec = model.representative_store.get_entry_ptr_vec(model.frame_record_vec.at(0).shape_id);

    ASSERT_EQ(entry_ptr_vec.size(),
              1u);
    ASSERT_EQ(entry_ptr_vec.at(0)->detail.pass_instance_vec.size(),
              1u);
    EXPECT_EQ(entry_ptr_vec.at(0)->detail.pass_instance_vec.at(0).n_draws,
              3u);
    EXPECT_EQ(entry_ptr_vec.at(0)->detail.pass_instance_vec.at(0).n_vertices,
              18u);
}

TEST(ModelBuilder, TheScaleOfTheCameraOfAFrameIsWhatMostOfItsPositionMatricesSay)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    /* A draw whose position matrix has the given x scale. The w of a flat one is the same everywhere. */
    const auto draw_func = [&](const float& in_scale_x,
                               const bool&  in_is_flat)
    {
        Analysis::APIDumpAnalysis::DrawDescription draw;

        draw.position_f32mat         = {in_scale_x, 0.0f, 0.0f, 0.0f,
                                        0.0f,       2.0f, 0.0f, 0.0f,
                                        0.0f,       0.0f, 1.0f, (in_is_flat) ? 0.0f
                                                                             : 1.0f,
                                        0.0f,       0.0f, 0.0f, 1.0f};
        draw.primitive_topology      = Analysis::APIDumpAnalysis::PrimitiveTopology::TRIANGLE_LIST;
        draw.vertex_count            = 3;
        draw.vertex_transform_source = Analysis::APIDumpAnalysis::VertexTransformSource::POSITION_MATRIX;

        helper.get_builder().begin_call(helper.get_next_call_index(),
                                        0);
        helper.get_builder().on_draw   (draw);
    };

    helper.bind(swapchain_image);

    /* One model is scaled unevenly, and flat draws have no camera. */
    draw_func(40.0f,
              false);
    draw_func(1.25f,
              false);
    draw_func(1.25f,
              false);
    draw_func(9.0f,
              true);
    draw_func(9.0f,
              true);
    draw_func(9.0f,
              true);

    helper.end_frame();

    EXPECT_FLOAT_EQ(helper.get_builder().get_completed_frame().projection_scale_x,
                    1.25f);

    /* The projections are those of the perspective draws. In them the depth is 1 - 1 / distance. */
    const auto& frame = helper.get_builder().get_completed_frame();

    ASSERT_EQ(frame.draw_projection_vec.size(),
              3u);

    for (size_t n_projection = 0;
                n_projection < frame.draw_projection_vec.size();
              ++n_projection)
    {
        const auto& projection = frame.draw_projection_vec.at(n_projection);

        EXPECT_EQ      (projection.call_index,
                        frame.draw_instance_vec.at(n_projection).call_index);
        EXPECT_FLOAT_EQ(projection.z_scale,
                        1.0f);
        EXPECT_FLOAT_EQ(projection.z_shift,
                        -1.0f);
    }

    /* The next frame does not remember them. */
    helper.bind     (swapchain_image);
    draw_func       (9.0f,
                     true);
    helper.end_frame();

    EXPECT_EQ(helper.get_builder().get_completed_frame().projection_scale_x,
              0.0f);
}

TEST(ModelBuilder, ABindWithoutDrawsDoesNotStartAPass)
{
    Tests::ModelTestHelper rebound;
    Tests::ModelTestHelper direct;

    {
        const auto texture         = rebound.create_color_texture();
        const auto swapchain_image = rebound.create_swapchain_image();

        rebound.bind(texture);
        rebound.bind(swapchain_image);
        rebound.draw();
        rebound.end_frame();
    }

    {
        direct.create_color_texture();

        const auto swapchain_image = direct.create_swapchain_image();

        direct.bind(swapchain_image);
        direct.draw();
        direct.end_frame();
    }

    EXPECT_EQ(rebound.get_model().frame_record_vec.at(0).n_passes,
              1u);
    EXPECT_EQ(rebound.get_ordered_pass_keys(0),
              direct.get_ordered_pass_keys(0) );
}

TEST(ModelBuilder, ABindAfterADrawStartsANewPassEvenToTheSameTarget)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind(swapchain_image);
    helper.draw();
    helper.bind(swapchain_image);
    helper.draw();
    helper.end_frame();

    EXPECT_EQ(helper.get_model().frame_record_vec.at(0).n_passes,
              2u);
}

TEST(ModelBuilder, AClearAfterADrawStartsANewPassButClearsBeforeItDoNot)
{
    Tests::ModelTestHelper helper;
    const auto             depth_buffer    = helper.create_depth_buffer();
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind (swapchain_image,
                 depth_buffer);
    helper.draw ();
    helper.clear(false,  /* in_clears_color */
                 true);  /* in_clears_depth */
    helper.draw ();
    helper.end_frame();

    helper.bind (swapchain_image,
                 depth_buffer);
    helper.clear(true,   /* in_clears_color */
                 false); /* in_clears_depth */
    helper.clear(false,  /* in_clears_color */
                 true);  /* in_clears_depth */
    helper.draw ();
    helper.end_frame();

    EXPECT_EQ(helper.get_model().frame_record_vec.at(0).n_passes,
              2u);
    EXPECT_EQ(helper.get_model().frame_record_vec.at(1).n_passes,
              1u);
}

TEST(ModelBuilder, AViewportChangeAfterADrawStartsANewPassButTheSameViewportDoesNot)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind        (swapchain_image);
    helper.set_viewport(0, 0, 800, 600);
    helper.draw        ();
    helper.set_viewport(0, 0, 800, 600);
    helper.draw        ();
    helper.end_frame   ();

    helper.bind        (swapchain_image);
    helper.set_viewport(0, 0, 800, 600);
    helper.draw        ();
    helper.set_viewport(0, 45, 800, 510);
    helper.draw        ();
    helper.end_frame   ();

    EXPECT_EQ(helper.get_model().frame_record_vec.at(0).n_passes,
              1u);
    EXPECT_EQ(helper.get_model().frame_record_vec.at(1).n_passes,
              2u);
}

TEST(ModelBuilder, ADifferentViewportIsADifferentPass)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind        (swapchain_image);
    helper.set_viewport(0, 0, 800, 600);
    helper.draw        ();
    helper.end_frame   ();

    helper.bind        (swapchain_image);
    helper.set_viewport(0, 45, 800, 510);
    helper.draw        ();
    helper.end_frame   ();

    EXPECT_NE(helper.get_ordered_pass_keys(0),
              helper.get_ordered_pass_keys(1) );
}

TEST(ModelBuilder, AClearWithoutDrawsIsAPass)
{
    Tests::ModelTestHelper helper;
    const auto             texture = helper.create_color_texture();

    helper.bind     (texture);
    helper.clear    (true,   /* in_clears_color */
                     false); /* in_clears_depth */
    helper.end_frame();

    const auto& model = helper.get_model();

    ASSERT_EQ(model.frame_record_vec.at(0).n_passes,
              1u);
    EXPECT_EQ(model.frame_record_vec.at(0).n_draws,
              0u);

    const auto& structure = model.pass_structure_interner.get_structure(0);

    EXPECT_TRUE(structure.clears_color);
    EXPECT_FALSE(structure.clears_depth);
    EXPECT_TRUE(structure.draw_structure_key_vec.empty() );
}

TEST(ModelBuilder, APassDependsOnThePassThatRenderedWhatItSamples)
{
    const auto run_func = [](const uint32_t& in_first_pass_state)
    {
        Tests::ModelTestHelper helper;
        const auto             swapchain_image = helper.create_swapchain_image();
        const auto             texture         = helper.create_color_texture();

        helper.bind         (texture);
        helper.clear        (true,   /* in_clears_color */
                             false); /* in_clears_depth */
        helper.draw         (in_first_pass_state);
        helper.bind         (swapchain_image);
        helper.draw_textured(texture);
        helper.end_frame    ();

        return helper.get_ordered_pass_keys(0);
    };

    const auto first  = run_func(1);
    const auto second = run_func(2);
    const auto again  = run_func(1);

    ASSERT_EQ(first.size(),
              2u);

    EXPECT_EQ(first,
              again);
    EXPECT_NE(first.at(0),
              second.at(0) );
    EXPECT_NE(first.at(1),
              second.at(1) );
}

TEST(ModelBuilder, APassDoesNotDependOnAPassThatRenderedSomethingElse)
{
    const auto run_func = [](const uint32_t& in_first_pass_state)
    {
        Tests::ModelTestHelper helper;
        const auto             swapchain_image = helper.create_swapchain_image();
        const auto             static_texture  = helper.create_static_texture();
        const auto             texture         = helper.create_color_texture();

        helper.bind         (texture);
        helper.draw         (in_first_pass_state);
        helper.bind         (swapchain_image);
        helper.draw_textured(static_texture);
        helper.end_frame    ();

        return helper.get_ordered_pass_keys(0);
    };

    const auto first  = run_func(1);
    const auto second = run_func(2);

    ASSERT_EQ(first.size(),
              2u);

    EXPECT_NE(first.at(0),
              second.at(0) );
    EXPECT_EQ(first.at(1),
              second.at(1) );
}

TEST(ModelBuilder, AClearEndsTheDependencyOnWhatWasThere)
{
    Tests::ModelTestHelper after_a_pass;
    Tests::ModelTestHelper alone;

    {
        const auto swapchain_image = after_a_pass.create_swapchain_image();

        after_a_pass.bind     (swapchain_image);
        after_a_pass.draw     (1);
        after_a_pass.bind     (swapchain_image);
        after_a_pass.clear    (true,   /* in_clears_color */
                               false); /* in_clears_depth */
        after_a_pass.draw     (2);
        after_a_pass.end_frame();
    }

    {
        const auto swapchain_image = alone.create_swapchain_image();

        alone.bind     (swapchain_image);
        alone.clear    (true,   /* in_clears_color */
                        false); /* in_clears_depth */
        alone.draw     (2);
        alone.end_frame();
    }

    ASSERT_EQ(after_a_pass.get_ordered_pass_keys(0).size(),
              2u);
    EXPECT_EQ(after_a_pass.get_ordered_pass_keys(0).at(1),
              alone.get_ordered_pass_keys(0).at(0) );
}

TEST(ModelBuilder, PingPongPassesHaveTheSameKeysWhicheverTextureStartsIt)
{
    const auto run_func = [](const bool& in_swap)
    {
        Tests::ModelTestHelper helper;
        const auto             swapchain_image = helper.create_swapchain_image();
        const auto             texture_a       = helper.create_color_texture();
        const auto             texture_b       = helper.create_color_texture();
        const auto             first           = (in_swap) ? texture_b : texture_a;
        const auto             second          = (in_swap) ? texture_a : texture_b;

        helper.bind         (first);
        helper.clear        (true,   /* in_clears_color */
                             false); /* in_clears_depth */
        helper.draw         (1);
        helper.bind         (second);
        helper.draw_textured(first);
        helper.bind         (first);
        helper.draw_textured(second);
        helper.bind         (swapchain_image);
        helper.draw_textured(first);
        helper.end_frame    ();

        return helper.get_ordered_pass_keys(0);
    };

    const auto plain   = run_func(false);
    const auto swapped = run_func(true);

    ASSERT_EQ(plain.size(),
              4u);

    EXPECT_EQ(plain,
              swapped);

    /* The passes of the chain are not the same pass, though. */
    EXPECT_NE(plain.at(1),
              plain.at(2) );
}

TEST(ModelBuilder, TheOrderOfCreationCallsDoesNotChangeTheKeys)
{
    Tests::ModelTestHelper in_order;
    Tests::ModelTestHelper shuffled;

    {
        const auto swapchain_image = in_order.create_swapchain_image();
        const auto texture         = in_order.create_color_texture();
        const auto static_texture  = in_order.create_static_texture();

        in_order.bind         (texture);
        in_order.draw         (1);
        in_order.bind         (swapchain_image);
        in_order.draw_textured(texture);
        in_order.draw_textured(static_texture);
        in_order.end_frame    ();
    }

    {
        /* Another thread made a buffer in between, and the textures were made in another order. */
        const auto static_texture  = shuffled.create_static_texture();
        shuffled.create_vertex_buffer();
        const auto texture         = shuffled.create_color_texture();
        const auto swapchain_image = shuffled.create_swapchain_image();

        shuffled.bind         (texture);
        shuffled.draw         (1);
        shuffled.bind         (swapchain_image);
        shuffled.draw_textured(texture);
        shuffled.draw_textured(static_texture);
        shuffled.end_frame    ();
    }

    EXPECT_EQ(in_order.get_ordered_pass_keys(0),
              shuffled.get_ordered_pass_keys(0) );
    EXPECT_EQ(in_order.get_shape_key(0),
              shuffled.get_shape_key(0) );
}

TEST(ModelBuilder, PassesThatDoNotDependOnEachOtherMayComeInAnyOrder)
{
    const auto run_func = [](const bool& in_reverse)
    {
        Tests::ModelTestHelper helper;
        const auto             texture_a = helper.create_color_texture();
        const auto             texture_b = helper.create_static_texture();
        const auto             swapchain_image = helper.create_swapchain_image();

        for (uint32_t n_pass = 0;
                      n_pass < 2;
                    ++n_pass)
        {
            if ((n_pass == 0) != in_reverse)
            {
                helper.bind(texture_a);
                helper.draw(1);
            }
            else
            {
                helper.bind(swapchain_image);
                helper.draw_textured(texture_b);
            }
        }

        helper.end_frame();

        return helper;
    };

    const auto forward = run_func(false);
    const auto reverse = run_func(true);

    EXPECT_EQ(forward.get_shape_key(0),
              reverse.get_shape_key(0) );
    EXPECT_NE(forward.get_ordered_pass_keys(0),
              reverse.get_ordered_pass_keys(0) );
}

TEST(ModelBuilder, DrawCountsDoNotChangeTheShapeButWhatIsDrawnDoes)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind(swapchain_image);

    for (uint32_t n_draw = 0;
                  n_draw < 3;
                ++n_draw)
    {
        helper.draw(1);
    }

    helper.end_frame();

    helper.bind(swapchain_image);

    for (uint32_t n_draw = 0;
                  n_draw < 10;
                ++n_draw)
    {
        helper.draw(1);
    }

    helper.end_frame();

    helper.bind(swapchain_image);
    helper.draw(1);
    helper.draw(2);
    helper.end_frame();

    const auto& frame_record_vec = helper.get_model().frame_record_vec;

    EXPECT_EQ(frame_record_vec.at(0).shape_id,
              frame_record_vec.at(1).shape_id);
    EXPECT_NE(frame_record_vec.at(0).shape_id,
              frame_record_vec.at(2).shape_id);
}

TEST(ModelBuilder, TheFirstTheLightestAndTheHeaviestFramesOfAShapeKeepTheirDetail)
{
    const uint32_t         n_draws_per_frame[] = {5, 3, 9, 5, 6};
    Tests::ModelTestHelper helper;
    const auto             swapchain_image     = helper.create_swapchain_image();

    for (const auto& n_draws : n_draws_per_frame)
    {
        helper.bind(swapchain_image);

        for (uint32_t n_draw = 0;
                      n_draw < n_draws;
                    ++n_draw)
        {
            helper.draw(1);
        }

        helper.end_frame();
    }

    const auto& model         = helper.get_model();
    const auto  entry_ptr_vec = model.representative_store.get_entry_ptr_vec(model.frame_record_vec.at(0).shape_id);

    ASSERT_EQ(entry_ptr_vec.size(),
              3u);

    EXPECT_EQ(entry_ptr_vec.at(0)->frame_index,
              0u);
    EXPECT_EQ(entry_ptr_vec.at(1)->frame_index,
              1u);
    EXPECT_EQ(entry_ptr_vec.at(2)->frame_index,
              2u);
}

TEST(ModelBuilder, TheCameraIsKeptAsATimeSeriesPerKindOfPass)
{
    const uint8_t          view_marker_array[] = {1, 2, 2, 3};
    Tests::ModelTestHelper helper;
    const auto             swapchain_image     = helper.create_swapchain_image();

    for (const auto& marker : view_marker_array)
    {
        helper.bind          (swapchain_image);
        helper.set_view_matrix(marker);
        helper.draw          ();
        helper.end_frame     ();
    }

    const auto& model = helper.get_model();

    ASSERT_EQ(model.pass_structure_interner.get_n_structures(),
              1u);
    ASSERT_EQ(model.constant_series_map.size(),
              1u);

    const auto& series = model.constant_series_map.begin()->second;

    EXPECT_EQ(series.get_n_updates(),
              4u);
    ASSERT_EQ(series.get_sample_vec().size(),
              3u);
    EXPECT_EQ(series.get_sample_vec().at(0).value_u8_vec.front(),
              1);
    EXPECT_EQ(series.get_sample_vec().at(2).value_u8_vec.front(),
              3);
}

TEST(ModelBuilder, UploadsAreRecordedButDoNotChangeTheShape)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();
    const auto             vertex_buffer   = helper.create_vertex_buffer();

    helper.bind  (swapchain_image);
    helper.upload(vertex_buffer);
    helper.draw  ();
    helper.end_frame();

    helper.bind  (swapchain_image);
    helper.upload(vertex_buffer);
    helper.upload(vertex_buffer);
    helper.upload(vertex_buffer);
    helper.draw  ();
    helper.end_frame();

    const auto& model = helper.get_model();

    EXPECT_EQ(model.frame_record_vec.at(0).shape_id,
              model.frame_record_vec.at(1).shape_id);

    const auto entry_ptr_vec = model.representative_store.get_entry_ptr_vec(model.frame_record_vec.at(0).shape_id);

    ASSERT_GE(entry_ptr_vec.size(),
              1u);
    ASSERT_EQ(entry_ptr_vec.at(0)->detail.transfer_record_vec.size(),
              1u);
    EXPECT_EQ(entry_ptr_vec.at(0)->detail.transfer_record_vec.at(0).kind,
              Analysis::APIDumpAnalysis::TransferKind::UPLOAD);
}

TEST(ModelBuilder, AnUploadToABufferDoesNotEndThePassThatIsOpen)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();
    const auto             vertex_buffer   = helper.create_vertex_buffer();

    helper.bind  (swapchain_image);
    helper.draw  ();
    helper.upload(vertex_buffer);
    helper.draw  ();
    helper.end_frame();

    EXPECT_EQ(helper.get_model().frame_record_vec.at(0).n_passes,
              1u);
}

TEST(ModelBuilder, AnUploadToWhatThePassRendersToEndsThePass)
{
    Tests::ModelTestHelper helper;
    const auto             texture = helper.create_color_texture();

    helper.bind  (texture);
    helper.draw  ();
    helper.upload(texture);
    helper.draw  ();
    helper.end_frame();

    EXPECT_EQ(helper.get_model().frame_record_vec.at(0).n_passes,
              2u);
}

TEST(ModelBuilder, ADestroyedResourceIsMarkedAndTheFrameGoesOn)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();
    const auto             texture         = helper.create_color_texture();

    helper.bind(swapchain_image);
    helper.draw_textured(texture);
    helper.get_builder().on_destroy_resource(texture);
    helper.end_frame();

    const auto& model = helper.get_model();

    EXPECT_TRUE (model.resource_vec.at(1).is_destroyed);
    EXPECT_FALSE(model.resource_vec.at(0).is_destroyed);
    EXPECT_EQ   (model.frame_record_vec.at(0).n_passes,
                 1u);
}

TEST(ModelBuilder, FramesRecordTheirCallsAndTimes)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image(); /* call 0 */

    helper.bind     (swapchain_image);                                         /* call 1 */
    helper.draw     ();                                                        /* call 2 */
    helper.end_frame();                                                        /* call 3 */
    helper.bind     (swapchain_image);                                         /* call 4 */
    helper.end_frame();                                                        /* call 5 */

    const auto& frame_record_vec = helper.get_model().frame_record_vec;

    ASSERT_EQ(frame_record_vec.size(),
              2u);

    EXPECT_EQ(frame_record_vec.at(0).first_call_index,
              0u);
    EXPECT_EQ(frame_record_vec.at(0).last_call_index,
              3u);
    EXPECT_EQ(frame_record_vec.at(1).first_call_index,
              4u);
    EXPECT_EQ(frame_record_vec.at(1).last_call_index,
              5u);
    EXPECT_EQ(frame_record_vec.at(0).frame_index,
              0u);
    EXPECT_EQ(frame_record_vec.at(1).frame_index,
              1u);
    EXPECT_LT(frame_record_vec.at(0).end_timestamp_qpc,
              frame_record_vec.at(1).begin_timestamp_qpc);
}

TEST(ModelBuilder, EveryResourceHasAnAccessRecord)
{
    Tests::ModelTestHelper helper;

    helper.create_color_texture();
    helper.create_depth_buffer();
    helper.create_vertex_buffer();

    EXPECT_EQ(helper.get_model().resource_access_vec.size(),
              helper.get_model().resource_vec.size() );
    EXPECT_EQ(helper.get_model().resource_vec.size(),
              3u);
}

TEST(ModelBuilder, PingPongTargetsAreWrittenBeforeTheyAreReadInEachFrame)
{
    Tests::ModelTestHelper helper;
    const auto             color_a   = helper.create_color_texture();
    const auto             color_b   = helper.create_color_texture();
    const auto             swapchain = helper.create_swapchain_image();

    for (int n_frame = 0;
             n_frame < 3;
           ++n_frame)
    {
        helper.bind(color_a);
        helper.clear(true,
                     false);
        helper.draw();

        helper.bind(color_b);
        helper.draw_textured(color_a);

        helper.bind(swapchain);
        helper.draw_textured(color_b);

        helper.end_frame();
    }

    const auto& access_vec = helper.get_model().resource_access_vec;

    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(color_a) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::FRAME_LOCAL);
    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(color_b) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::FRAME_LOCAL);
    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(swapchain) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::UNREAD);
    EXPECT_EQ(access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(color_a) - 1).n_frames_read,
              3u);
}

TEST(ModelBuilder, ATargetThatIsSampledBeforeItIsCopiedToIsLoopCarried)
{
    Tests::ModelTestHelper helper;
    const auto             history = helper.create_color_texture();
    const auto             target  = helper.create_color_texture();

    /* Each frame reads the history of the previous one, then replaces it. */
    for (int n_frame = 0;
             n_frame < 3;
           ++n_frame)
    {
        helper.bind(target);
        helper.clear(true,
                     false);
        helper.draw_textured(history);
        helper.copy(target,
                    history);
        helper.end_frame();
    }

    const auto& access_vec = helper.get_model().resource_access_vec;

    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(history) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::LOOP_CARRIED);
    EXPECT_EQ(access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(history) - 1).n_frames_loop_carried,
              3u);
    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(target) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::FRAME_LOCAL);
}

TEST(ModelBuilder, BlendingIntoATargetThatIsNotClearedIsLoopCarried)
{
    Tests::ModelTestHelper helper;
    const auto             target = helper.create_color_texture();

    for (int n_frame = 0;
             n_frame < 2;
           ++n_frame)
    {
        helper.bind(target);
        helper.draw_reading_attachments();
        helper.end_frame();
    }

    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(helper.get_model().resource_access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(target) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::LOOP_CARRIED);
}

TEST(ModelBuilder, BlendingIntoATargetThatIsClearedFirstIsNot)
{
    Tests::ModelTestHelper helper;
    const auto             depth  = helper.create_depth_buffer();
    const auto             target = helper.create_color_texture();

    for (int n_frame = 0;
             n_frame < 2;
           ++n_frame)
    {
        helper.bind(target,
                    depth);
        helper.clear(true,
                     true);
        helper.draw_reading_attachments();
        helper.end_frame();
    }

    const auto& access_vec = helper.get_model().resource_access_vec;

    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(target) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::FRAME_LOCAL);
    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(depth) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::FRAME_LOCAL);
    EXPECT_EQ(access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(depth) - 1).n_frames_loop_carried,
              0u);
}

TEST(ModelBuilder, ADepthBufferThatIsTestedWithoutBeingClearedIsLoopCarried)
{
    Tests::ModelTestHelper helper;
    const auto             depth  = helper.create_depth_buffer();
    const auto             target = helper.create_color_texture();

    for (int n_frame = 0;
             n_frame < 2;
           ++n_frame)
    {
        helper.bind(target,
                    depth);
        helper.draw_reading_attachments();
        helper.end_frame();
    }

    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(helper.get_model().resource_access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(depth) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::LOOP_CARRIED);
}

TEST(ModelBuilder, ATextureUploadedOnceAndSampledIsStatic)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain = helper.create_swapchain_image();
    const auto             texture   = helper.create_static_texture();

    helper.upload(texture);

    for (int n_frame = 0;
             n_frame < 3;
           ++n_frame)
    {
        helper.bind(swapchain);
        helper.draw_textured(texture);
        helper.end_frame();
    }

    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(helper.get_model().resource_access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(texture) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::STATIC);
}

TEST(ModelBuilder, ATextureUploadedInEachFrameBeforeItIsSampledIsFrameLocal)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain = helper.create_swapchain_image();
    const auto             texture   = helper.create_static_texture();

    for (int n_frame = 0;
             n_frame < 3;
           ++n_frame)
    {
        helper.upload(texture);
        helper.bind(swapchain);
        helper.draw_textured(texture);
        helper.end_frame();
    }

    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(helper.get_model().resource_access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(texture) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::FRAME_LOCAL);
}

TEST(ModelBuilder, ATextureSampledBeforeItIsUploadedInTheSameFrameIsLoopCarried)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain = helper.create_swapchain_image();
    const auto             texture   = helper.create_static_texture();

    for (int n_frame = 0;
             n_frame < 3;
           ++n_frame)
    {
        helper.bind(swapchain);
        helper.draw_textured(texture);
        helper.upload(texture);
        helper.end_frame();
    }

    EXPECT_EQ(Analysis::APIDumpAnalysis::ResourceAccessTracker::classify(helper.get_model().resource_access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(texture) - 1) ),
              Analysis::APIDumpAnalysis::ResourceAccessClass::LOOP_CARRIED);
}

TEST(ModelBuilder, ACompletedFrameSaysWhatKindOfFrameItIsAndWhatPassesItWasMadeOf)
{
    Tests::ModelTestHelper helper;
    const auto             target_a  = helper.create_color_texture();
    const auto             swapchain = helper.create_swapchain_image();

    for (int n_frame = 0;
             n_frame < 2;
           ++n_frame)
    {
        helper.bind(target_a);
        helper.clear(true,
                     false);
        helper.draw();
        helper.bind(swapchain);
        helper.draw_textured(target_a);
        helper.end_frame();

        const auto& frame = helper.get_builder().get_completed_frame();

        EXPECT_EQ(frame.frame_index,
                  static_cast<uint64_t>(n_frame) );
        EXPECT_EQ(frame.pass_instance_vec.size(),
                  2u);
        ASSERT_EQ(frame.pass_key_vec.size(),
                  2u);
        EXPECT_EQ(frame.pass_key_vec,
                  helper.get_ordered_pass_keys(0) );
        EXPECT_EQ(frame.shape_key,
                  helper.get_shape_key(0) );
        EXPECT_LE(frame.first_call_index,
                  frame.pass_instance_vec.front().begin_call_index);
        EXPECT_EQ(frame.last_call_index,
                  helper.get_next_call_index() - 1);
    }

    EXPECT_EQ(helper.get_builder().get_n_frames(),
              2u);
}

TEST(ModelBuilder, ABuilderWithoutHistoryKeepsNoFramesButSaysWhatEachWasLike)
{
    Tests::ModelTestHelper helper(false); /* in_keeps_history */
    const auto             swapchain = helper.create_swapchain_image();
    const auto             texture   = helper.create_static_texture();

    for (int n_frame = 0;
             n_frame < 5;
           ++n_frame)
    {
        helper.upload(texture);
        helper.set_view_matrix(static_cast<uint8_t>(n_frame) );
        helper.bind(swapchain);
        helper.draw_textured(texture);
        helper.end_frame();
    }

    const auto& model = helper.get_model();

    EXPECT_TRUE(model.frame_record_vec.empty() );
    EXPECT_TRUE(model.constant_series_map.empty() );
    EXPECT_EQ  (model.pass_structure_interner.get_n_structures(),
                1u);
    EXPECT_EQ  (model.frame_shape_interner.get_n_structures(),
                1u);
    EXPECT_EQ  (model.representative_store.get_entry_ptr_vec(0).size(),
                0u);

    EXPECT_EQ(helper.get_builder().get_n_frames(),
              5u);
    EXPECT_EQ(helper.get_builder().get_completed_frame().frame_index,
              4u);
    EXPECT_EQ(helper.get_builder().get_completed_frame().pass_key_vec.size(),
              1u);
    EXPECT_EQ(model.resource_access_vec.at(Analysis::APIDumpAnalysis::get_resource_id_value(texture) - 1).n_frames_written,
              5u);
}

TEST(ModelBuilder, AFrameIsTheSameKindWithOrWithoutHistory)
{
    Tests::ModelTestHelper with_history(true);    /* in_keeps_history */
    Tests::ModelTestHelper without_history(false); /* in_keeps_history */

    Tests::ModelTestHelper* helper_ptr_array[] = {&with_history,
                                                  &without_history};
    uint64_t                shape_key_u64vec2[2] = {};

    for (size_t n_helper = 0;
                n_helper < 2;
              ++n_helper)
    {
        auto&      helper    = *helper_ptr_array[n_helper];
        const auto swapchain = helper.create_swapchain_image();
        const auto target    = helper.create_color_texture();

        helper.bind(target);
        helper.clear(true,
                     false);
        helper.draw();
        helper.bind(swapchain);
        helper.draw_textured(target);
        helper.end_frame();

        shape_key_u64vec2[n_helper] = helper.get_builder().get_completed_frame().shape_key;
    }

    EXPECT_EQ(shape_key_u64vec2[0],
              shape_key_u64vec2[1]);
    EXPECT_NE(shape_key_u64vec2[0],
              0u);
}

TEST(ModelBuilder, ACallBelongsToThePassWhoseDrawsItIsSetUpFor)
{
    Tests::ModelTestHelper helper;
    const auto             target_a = helper.create_color_texture();
    const auto             target_b = helper.create_color_texture();
    const uint64_t         first    = helper.get_next_call_index();

    helper.bind(target_a);       /* first + 0 */
    helper.set_view_matrix(1);   /* first + 1: for the draws of the pass */
    helper.draw();               /* first + 2 */
    helper.draw();               /* first + 3: the last of the pass */
    helper.bind(target_b);       /* first + 4: ends the pass, and is the setup of the next */
    helper.set_view_matrix(2);   /* first + 5: after the last draw of the first pass, so for the second */
    helper.draw();               /* first + 6 */
    helper.end_frame();          /* first + 7: the present */

    const auto& frame = helper.get_builder().get_completed_frame();

    ASSERT_EQ(frame.pass_instance_vec.size(),
              2u);
    EXPECT_EQ(frame.pass_instance_vec.at(0).last_draw_call_index,
              first + 3);
    EXPECT_EQ(frame.pass_instance_vec.at(1).last_draw_call_index,
              first + 6);

    const uint32_t expected_pass_array[] = {0, 0, 0, 0, 1, 1, 1};

    for (uint64_t n_call = 0;
                  n_call < 7;
                ++n_call)
    {
        uint32_t pass_index = 99;

        ASSERT_TRUE(Analysis::APIDumpAnalysis::ModelBuilder::find_pass_index(frame,
                                                                             first + n_call,
                                                                            &pass_index) ) << n_call;
        EXPECT_EQ  (pass_index,
                    expected_pass_array[n_call]) << n_call;
    }

    /* The present is after the last draw: it is in no pass. */
    uint32_t pass_index = 99;

    EXPECT_FALSE(Analysis::APIDumpAnalysis::ModelBuilder::find_pass_index(frame,
                                                                          first + 7,
                                                                         &pass_index) );
    EXPECT_EQ   (pass_index,
                 99u);
}

TEST(ModelBuilder, EveryDrawOfAFrameIsRecordedWithItsCallItsPassAndTheKeyOfItsStructure)
{
    Tests::ModelTestHelper helper;
    const auto             target_a = helper.create_color_texture();
    const auto             target_b = helper.create_color_texture();
    const uint64_t         first    = helper.get_next_call_index();

    helper.bind(target_a);   /* first + 0 */
    helper.draw(1);          /* first + 1 */
    helper.draw(2);          /* first + 2 */
    helper.bind(target_b);   /* first + 3 */
    helper.draw(1);          /* first + 4 */
    helper.end_frame();

    const auto& frame = helper.get_builder().get_completed_frame();

    ASSERT_EQ(frame.draw_instance_vec.size(),
              3u);

    EXPECT_EQ(frame.draw_instance_vec.at(0).call_index,
              first + 1);
    EXPECT_EQ(frame.draw_instance_vec.at(1).call_index,
              first + 2);
    EXPECT_EQ(frame.draw_instance_vec.at(2).call_index,
              first + 4);
    EXPECT_EQ(frame.draw_instance_vec.at(0).pass_index,
              0u);
    EXPECT_EQ(frame.draw_instance_vec.at(1).pass_index,
              0u);
    EXPECT_EQ(frame.draw_instance_vec.at(2).pass_index,
              1u);

    /* The same kind of draw has the same key wherever it is, and another kind has another. */
    EXPECT_EQ(frame.draw_instance_vec.at(0).structure_key,
              frame.draw_instance_vec.at(2).structure_key);
    EXPECT_NE(frame.draw_instance_vec.at(0).structure_key,
              frame.draw_instance_vec.at(1).structure_key);

    /* The keys are those which the passes of the model list. */
    const auto& structure = helper.get_model().pass_structure_interner.get_structure(frame.pass_instance_vec.at(0).structure_id);

    EXPECT_EQ(std::set<uint64_t>(structure.draw_structure_key_vec.begin(),
                                 structure.draw_structure_key_vec.end() ),
              (std::set<uint64_t>{frame.draw_instance_vec.at(0).structure_key,
                                  frame.draw_instance_vec.at(1).structure_key}) );

    for (const auto& draw : frame.draw_instance_vec)
    {
        EXPECT_NE(helper.get_model().draw_structure_map.find(draw.structure_key),
                  helper.get_model().draw_structure_map.end() );
    }
}

TEST(ModelBuilder, TheDrawsOfAFrameAreOnlyThoseOfThatFrame)
{
    Tests::ModelTestHelper helper;
    const auto             target = helper.create_color_texture();

    helper.bind(target);
    helper.draw();
    helper.draw();
    helper.end_frame();

    EXPECT_EQ(helper.get_builder().get_completed_frame().draw_instance_vec.size(),
              2u);

    helper.bind(target);
    helper.draw();
    helper.end_frame();

    const auto& frame = helper.get_builder().get_completed_frame();

    ASSERT_EQ(frame.draw_instance_vec.size(),
              1u);
    EXPECT_EQ(frame.draw_instance_vec.at(0).pass_index,
              0u);
}

TEST(ModelBuilder, ACompletedFrameTellsWhichPassesRenderToWhatIsPresented)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();
    const auto             target          = helper.create_color_texture();

    helper.bind(target);
    helper.draw();
    helper.bind(swapchain_image);
    helper.draw();
    helper.end_frame();

    const auto& frame = helper.get_builder().get_completed_frame();

    ASSERT_EQ(frame.pass_is_presented_vec.size(),
              frame.pass_instance_vec.size() );
    ASSERT_EQ(frame.pass_instance_vec.size(),
              2u);
    EXPECT_FALSE(frame.pass_is_presented_vec.at(0) );
    EXPECT_TRUE (frame.pass_is_presented_vec.at(1) );
}

TEST(ModelBuilder, AClearIsTheWorkOfAPassWithNoDraws)
{
    Tests::ModelTestHelper helper;
    const auto             target = helper.create_color_texture();

    helper.bind(target);

    const uint64_t clear_call = helper.get_next_call_index();

    helper.clear(true,
                 false);
    helper.end_frame();

    const auto& frame = helper.get_builder().get_completed_frame();

    ASSERT_EQ(frame.pass_instance_vec.size(),
              1u);
    EXPECT_EQ(frame.pass_instance_vec.at(0).last_draw_call_index,
              clear_call);
    EXPECT_EQ(frame.pass_instance_vec.at(0).n_draws,
              0u);
}

TEST(ModelBuilder, ADrawSignatureDoesNotDependOnThePassThatRenderedWhatItSamples)
{
    const auto run_func = [](const uint32_t& in_first_pass_state)
    {
        Tests::ModelTestHelper helper;
        const auto             swapchain_image = helper.create_swapchain_image();
        const auto             texture         = helper.create_color_texture();

        helper.bind         (texture);
        helper.clear        (true,   /* in_clears_color */
                             false); /* in_clears_depth */
        helper.draw         (in_first_pass_state);
        helper.bind         (swapchain_image);
        helper.draw_textured(texture);
        helper.end_frame    ();

        return helper.get_model().pass_structure_interner.get_structure(1);
    };

    const auto first  = run_func(1);
    const auto second = run_func(2);

    ASSERT_EQ(first.draw_signature_vec.size(),
              1u);
    ASSERT_EQ(second.draw_signature_vec.size(),
              1u);

    /* The structure of the draw follows the pass that wrote the texture, which a live converter cannot know yet. */
    EXPECT_NE(first.draw_signature_vec.at(0).structure_key,
              second.draw_signature_vec.at(0).structure_key);
    EXPECT_EQ(first.draw_signature_vec.at(0).signature_key,
              second.draw_signature_vec.at(0).signature_key);
}

TEST(ModelBuilder, ADrawSignatureDependsOnWhatTheDrawRendersTo)
{
    const auto run_func = [](const bool& in_renders_to_texture)
    {
        Tests::ModelTestHelper helper;
        const auto             static_texture  = helper.create_static_texture();
        const auto             swapchain_image = helper.create_swapchain_image();
        const auto             target          = helper.create_color_texture();

        helper.bind         ((in_renders_to_texture) ? target
                                                     : swapchain_image);
        helper.draw_textured(static_texture);
        helper.end_frame    ();

        return helper.get_model().pass_structure_interner.get_structure(0);
    };

    const auto to_texture   = run_func(true);
    const auto to_swapchain = run_func(false);

    ASSERT_EQ(to_texture.draw_signature_vec.size(),
              1u);
    ASSERT_EQ(to_swapchain.draw_signature_vec.size(),
              1u);

    EXPECT_EQ(to_texture.draw_signature_vec.at(0).structure_key,
              to_swapchain.draw_signature_vec.at(0).structure_key);
    EXPECT_NE(to_texture.draw_signature_vec.at(0).signature_key,
              to_swapchain.draw_signature_vec.at(0).signature_key);
}

TEST(ModelBuilder, ADrawSignatureIsKeptOncePerKindOfDrawInAPass)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind     (swapchain_image);
    helper.draw     (1);
    helper.draw     (1);
    helper.draw     (2);
    helper.end_frame();

    const auto& structure = helper.get_model().pass_structure_interner.get_structure(0);

    ASSERT_EQ(structure.draw_signature_vec.size(),
              2u);
    EXPECT_EQ(structure.draw_structure_key_vec.size(),
              2u);

    /* In the order of the structure keys, which are the keys of the structures of the pass. */
    for (size_t n_draw = 0;
                n_draw < structure.draw_signature_vec.size();
              ++n_draw)
    {
        EXPECT_EQ(structure.draw_signature_vec.at(n_draw).structure_key,
                  structure.draw_structure_key_vec.at(n_draw) );
    }
}

TEST(ModelBuilder, TheSignatureOfTheLastDrawIsKnownAsSoonAsTheDrawIs)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    EXPECT_EQ(helper.get_builder().get_last_draw_signature_key(),
              0u);

    helper.bind(swapchain_image);
    helper.draw(1);

    /* The pass is still open: a converter which plays an application as it runs asks now, not when the pass ends. */
    const uint64_t first_signature_key = helper.get_builder().get_last_draw_signature_key();

    helper.draw(2);

    const uint64_t second_signature_key = helper.get_builder().get_last_draw_signature_key();

    helper.end_frame();

    EXPECT_NE(first_signature_key,
              0u);
    EXPECT_NE(first_signature_key,
              second_signature_key);

    /* The same keys the pass ends up with. */
    const auto& structure = helper.get_model().pass_structure_interner.get_structure(0);

    ASSERT_EQ(structure.draw_signature_vec.size(),
              2u);

    for (const auto& draw_signature : structure.draw_signature_vec)
    {
        EXPECT_TRUE(draw_signature.signature_key == first_signature_key ||
                    draw_signature.signature_key == second_signature_key);
    }
}

TEST(ModelBuilder, ADrawIsCountedAtTheDepthOfItsObjectInTheSpaceOfTheCamera)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    /* The view moves what is seen 4 in front of the camera; the object is 6 from the origin of the world. */
    std::array<float, N_FLOATS_PER_MATRIX> model_f32mat = {1, 0, 0, 0,
                                                           0, 1, 0, 0,
                                                           0, 0, 1, 0,
                                                           0, 0, 6, 1};
    std::array<float, N_FLOATS_PER_MATRIX> view_f32mat  = {1, 0, 0, 0,
                                                           0, 1, 0, 0,
                                                           0, 0, 1, 0,
                                                           0, 0, 4, 1};

    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                      128,
                      view_f32mat);
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_MATRIX,
                      16384,
                      model_f32mat);
    helper.bind(swapchain_image);
    helper.draw(0, 30);
    helper.end_frame();

    const auto& model = helper.get_model();

    ASSERT_EQ(model.depth_histogram_map.size(),
              1u);
    EXPECT_EQ(model.depth_histogram_map.begin()->second.get_total_weight(),
              30u);

    /* Within the width of a range, which is a ninth of the depth. */
    EXPECT_NEAR(model.depth_histogram_map.begin()->second.get_depth_at_fraction(0.5),
                10.0f,
                1.0f);
}

TEST(ModelBuilder, ADrawBehindTheCameraOrInAnOrthographicProjectionHasNoDepth)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    std::array<float, N_FLOATS_PER_MATRIX> behind_f32mat       = {1, 0, 0, 0,
                                                                  0, 1, 0, 0,
                                                                  0, 0, 1, 0,
                                                                  0, 0, -5, 1};
    std::array<float, N_FLOATS_PER_MATRIX> identity_f32mat     = {1, 0, 0, 0,
                                                                  0, 1, 0, 0,
                                                                  0, 0, 1, 0,
                                                                  0, 0, 0, 1};
    std::array<float, N_FLOATS_PER_MATRIX> orthographic_f32mat = identity_f32mat;
    std::array<float, N_FLOATS_PER_MATRIX> view_f32mat         = {1, 0, 0, 0,
                                                                  0, 1, 0, 0,
                                                                  0, 0, 1, 0,
                                                                  0, 0, 4, 1};

    /* Orthographic: the last column is (0, 0, 0, 1). */
    orthographic_f32mat.at(15) = 1.0f;

    {
        Tests::ModelTestHelper helper;
        const auto             swapchain_image = helper.create_swapchain_image();

        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                          128,
                          view_f32mat);
        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_MATRIX,
                          16384,
                          behind_f32mat);
        helper.bind(swapchain_image);
        helper.draw(0, 30);
        helper.end_frame();

        EXPECT_TRUE(helper.get_model().depth_histogram_map.empty() );
    }

    {
        Tests::ModelTestHelper helper;
        const auto             swapchain_image = helper.create_swapchain_image();

        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                          192,
                          orthographic_f32mat);
        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                          128,
                          view_f32mat);
        helper.bind(swapchain_image);
        helper.draw(0, 30);
        helper.end_frame();

        EXPECT_TRUE(helper.get_model().depth_histogram_map.empty() );
    }
}

TEST(ModelBuilder, WithoutHistoryNoDepthIsKept)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper(false); /* in_keeps_history */
    const auto                             swapchain_image = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> view_f32mat     = {1, 0, 0, 0,
                                                              0, 1, 0, 0,
                                                              0, 0, 1, 0,
                                                              0, 0, 4, 1};

    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                      128,
                      view_f32mat);
    helper.bind(swapchain_image);
    helper.draw(0, 30);
    helper.end_frame();

    EXPECT_TRUE(helper.get_model().depth_histogram_map.empty() );
}

TEST(ModelBuilder, TheSurfacesOfADrawAreCountedAtTheDepthOfTheirVerticesInTheSpaceOfTheCamera)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> view_f32mat     = {1, 0, 0, 0,
                                                              0, 1, 0, 0,
                                                              0, 0, 1, 0,
                                                              0, 0, 4, 1};

    /* The object is at the origin of the world, which is 4 in front of the camera: its vertices are 2 and 10 further. */
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                      128,
                      view_f32mat);
    helper.bind(swapchain_image);
    helper.draw_with_geometry({{0.0f, 0.0f, 2.0f},
                               {0.0f, 0.0f, 10.0f}},
                              30);
    helper.end_frame();

    const auto& model = helper.get_model();

    ASSERT_EQ(model.surface_depth_histogram_map.size(),
              1u);

    const auto& histogram = model.surface_depth_histogram_map.begin()->second;

    /* The weight of the draw is shared by the vertices that were looked at. */
    EXPECT_EQ(histogram.get_total_weight(),
              30u);
    EXPECT_NEAR(histogram.get_depth_at_fraction(0.25),
                6.0f,
                0.6f);
    EXPECT_NEAR(histogram.get_depth_at_fraction(0.75),
                14.0f,
                1.4f);
}

TEST(ModelBuilder, AVertexBehindTheCameraOrOutsideTheViewIsNotCounted)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image  = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> projection_f32mat = {1, 0, 0,     0,
                                                                0, 1, 0,     0,
                                                                0, 0, 1,     1,
                                                                0, 0, -0.1f, 0}; /* the near plane is at 0.1 */
    std::array<float, N_FLOATS_PER_MATRIX> view_f32mat       = {1, 0, 0, 0,
                                                                0, 1, 0, 0,
                                                                0, 0, 1, 0,
                                                                0, 0, 0, 1};

    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      192,
                      projection_f32mat);
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                      128,
                      view_f32mat);
    helper.bind(swapchain_image);

    /* Behind the camera, in front of the near plane, far off to the side, and the one that is seen. */
    helper.draw_with_geometry({{0.0f,  0.0f, -3.0f},
                               {0.0f,  0.0f,  0.05f},
                               {50.0f, 0.0f,  2.0f},
                               {0.0f,  0.0f,  5.0f}},
                              4);
    helper.end_frame();

    const auto& model = helper.get_model();

    ASSERT_EQ(model.surface_depth_histogram_map.size(),
              1u);
    EXPECT_EQ(model.surface_depth_histogram_map.begin()->second.get_total_weight(),
              1u);
    EXPECT_NEAR(model.surface_depth_histogram_map.begin()->second.get_depth_at_fraction(0.5),
                5.0f,
                0.5f);
}

TEST(ModelBuilder, PreTransformedVerticesAreCountedByTheReciprocalOfTheirDepthAndNoMatrixIsAsked)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind        (swapchain_image);
    helper.set_viewport(0, 0, 640, 480);

    /* A depth of 10, one of 20, one off the picture, and one that is not in front of the camera (its reciprocal is not above zero). */
    helper.draw_with_screen_geometry({{100.0f, 100.0f,  0.1f},
                                      {200.0f, 200.0f,  0.05f},
                                      {700.0f, 100.0f,  0.2f},
                                      {300.0f, 300.0f, -1.0f}},
                                     40);
    helper.end_frame();

    const auto& model = helper.get_model();

    ASSERT_EQ(model.surface_depth_histogram_map.size(),
              1u);

    const auto& histogram = model.surface_depth_histogram_map.begin()->second;

    /* The two in view have the share of the draw that each of four has. */
    EXPECT_EQ(histogram.get_total_weight(),
              20u);
    EXPECT_NEAR(histogram.get_depth_at_fraction(0.25),
                10.0f,
                1.0f);
    EXPECT_NEAR(histogram.get_depth_at_fraction(0.75),
                20.0f,
                2.0f);

    /* And the draw as a whole is where the middle of what was seen is. */
    ASSERT_EQ(model.depth_histogram_map.size(),
              1u);
    EXPECT_EQ(model.depth_histogram_map.begin()->second.get_total_weight(),
              40u);
}

TEST(ModelBuilder, AFrameHoldsTheCoverKeyOfEachOfItsDraws)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind(swapchain_image);
    helper.draw(1,
                3);
    const uint64_t first_cover_key = helper.get_builder().get_last_draw_cover_key();

    helper.draw(2,
                6);
    const uint64_t second_cover_key = helper.get_builder().get_last_draw_cover_key();

    helper.end_frame();

    const auto& draw_vec = helper.get_builder().get_completed_frame().draw_instance_vec;

    ASSERT_EQ(draw_vec.size(),
              2u);
    EXPECT_EQ(draw_vec.at(0).cover_key,
              first_cover_key);
    EXPECT_EQ(draw_vec.at(1).cover_key,
              second_cover_key);

    /* A draw is told by its signature and its size. */
    EXPECT_NE(first_cover_key,
              second_cover_key);
}

TEST(ModelBuilder, ADrawOfPreTransformedVerticesWhichReachTheEdgesOfTheViewportCoversTheView)
{
    {
        Tests::ModelTestHelper helper;
        const auto             swapchain_image = helper.create_swapchain_image();

        helper.bind        (swapchain_image);
        helper.set_viewport(0, 0, 640, 480);
        helper.draw_with_screen_geometry({{0.0f,   0.0f,   0.2f},
                                          {640.0f, 0.0f,   0.2f},
                                          {0.0f,   480.0f, 0.2f},
                                          {640.0f, 480.0f, 0.2f}},
                                         4);
        helper.end_frame();

        ASSERT_EQ(helper.get_model().covering_draw_key_map.size(),
                  1u);
    }

    /* A flat quad from one side to the other covers the picture when it has bars above and below, and a mesh from one side to the other (a floor)
     * does not: it is not at one depth.
     */
    {
        Tests::ModelTestHelper flat;
        Tests::ModelTestHelper floor;

        for (auto* helper_ptr : {&flat, &floor})
        {
            helper_ptr->bind        (helper_ptr->create_swapchain_image() );
            helper_ptr->set_viewport(0, 0, 640, 480);
        }

        flat.draw_with_screen_geometry({{0.0f,   40.0f,  0.2f},
                                        {640.0f, 40.0f,  0.2f},
                                        {0.0f,   440.0f, 0.2f},
                                        {640.0f, 440.0f, 0.2f}},
                                       6);
        floor.draw_with_screen_geometry({{0.0f,   300.0f, 0.05f},
                                         {640.0f, 300.0f, 0.05f},
                                         {0.0f,   440.0f, 0.5f},
                                         {640.0f, 440.0f, 0.5f}},
                                        6);
        flat.end_frame();
        floor.end_frame();

        EXPECT_EQ(flat.get_model().covering_draw_key_map.size(),
                  1u);
        EXPECT_TRUE(floor.get_model().covering_draw_key_map.empty() );
    }

    /* Not all of it. */
    {
        Tests::ModelTestHelper helper;
        const auto             swapchain_image = helper.create_swapchain_image();

        helper.bind        (swapchain_image);
        helper.set_viewport(0, 0, 640, 480);
        helper.draw_with_screen_geometry({{100.0f, 100.0f, 0.2f},
                                          {540.0f, 100.0f, 0.2f},
                                          {100.0f, 380.0f, 0.2f},
                                          {540.0f, 380.0f, 0.2f}},
                                         4);
        helper.end_frame();

        EXPECT_TRUE(helper.get_model().covering_draw_key_map.empty() );
    }
}

TEST(ModelBuilder, TheFactsOfADrawSayWhereItDrawsAndHowMuchOfThePictureItCovers)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind        (swapchain_image);
    helper.set_viewport(0, 0, 640, 480);
    helper.draw_with_screen_geometry({{100.0f, 100.0f, 0.2f},
                                      {540.0f, 100.0f, 0.2f},
                                      {100.0f, 380.0f, 0.2f},
                                      {540.0f, 380.0f, 0.2f}},
                                     4);
    helper.end_frame();

    ASSERT_EQ(helper.get_model().draw_facts_map.size(),
              1u);

    const auto& facts = helper.get_model().draw_facts_map.begin()->second;

    EXPECT_EQ(facts.n_draws,
              1u);
    EXPECT_EQ(facts.n_draws_with_footprint,
              1u);

    /* 440 of 640 across and 280 of 480 down. */
    EXPECT_NEAR(facts.area_fraction_max,
                (440.0f / 640.0f) * (280.0f / 480.0f),
                1.0e-4f);
    EXPECT_FLOAT_EQ(facts.area_fraction_min,
                    facts.area_fraction_max);
    EXPECT_NEAR(facts.x_min,
                2.0f * 100.0f / 640.0f - 1.0f,
                1.0e-4f);
    EXPECT_NEAR(facts.y_max,
                2.0f * 380.0f / 480.0f - 1.0f,
                1.0e-4f);
    EXPECT_NEAR(facts.view_depth_min,
                5.0f,
                1.0e-4f);
}

TEST(ModelBuilder, TheFactsOfADrawSayWhetherItIsMadeInTheSpaceOfThePictureAndWhetherItIsOverA3DDraw)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image  = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> projection_f32mat = {1, 0, 0,     0,
                                                                0, 1, 0,     0,
                                                                0, 0, 1,     1,
                                                                0, 0, -0.1f, 0}; /* what is far is smaller */
    std::array<float, N_FLOATS_PER_MATRIX> view_f32mat       = {1, 0, 0, 0,
                                                                0, 1, 0, 0,
                                                                0, 0, 1, 0,
                                                                0, 0, 0, 1};

    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      192,
                      projection_f32mat);
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                      128,
                      view_f32mat);
    helper.bind        (swapchain_image);
    helper.set_viewport(0, 0, 640, 480);

    /* A draw in the space of the picture, then one in the 3D scene, then one in the space of the picture again. */
    helper.draw_with_screen_geometry({{100.0f, 100.0f, 0.2f},
                                      {540.0f, 380.0f, 0.2f}},
                                     4);
    helper.draw_with_geometry({{0.0f, 0.0f, 5.0f},
                               {1.0f, 0.0f, 9.0f}},
                              3);
    helper.draw_with_screen_geometry({{100.0f, 100.0f, 0.2f},
                                      {540.0f, 380.0f, 0.2f}},
                                     6);
    helper.end_frame();

    uint64_t n_after_3d_draws = 0;
    uint64_t n_flat_layers    = 0;

    for (const auto& facts_pair : helper.get_model().draw_facts_map)
    {
        n_after_3d_draws += facts_pair.second.n_draws_after_3d_draw;
        n_flat_layers    += facts_pair.second.n_draws_flat_layer;
    }

    EXPECT_EQ(n_flat_layers,
              2u);
    EXPECT_EQ(n_after_3d_draws,
              1u);

    /* The next frame begins without a 3D draw. */
    helper.bind(swapchain_image);
    helper.draw_with_screen_geometry({{100.0f, 100.0f, 0.2f},
                                      {540.0f, 380.0f, 0.2f}},
                                     4);
    helper.end_frame();

    n_after_3d_draws = 0;

    for (const auto& facts_pair : helper.get_model().draw_facts_map)
    {
        n_after_3d_draws += facts_pair.second.n_draws_after_3d_draw;
    }

    EXPECT_EQ(n_after_3d_draws,
              1u);
}

TEST(ModelBuilder, TheFactsOfADrawSayWhetherItsObjectIsAtTheCameraAndItsVerticesAreInFrontOfIt)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    std::array<float, N_FLOATS_PER_MATRIX> projection_f32mat = {1, 0, 0,     0,
                                                                0, 1, 0,     0,
                                                                0, 0, 1,     1,
                                                                0, 0, -0.1f, 0};
    std::array<float, N_FLOATS_PER_MATRIX> view_f32mat       = {1, 0, 0, 0,
                                                                0, 1, 0, 0,
                                                                0, 0, 1, 0,
                                                                0, 0, 0, 1};
    std::array<float, N_FLOATS_PER_MATRIX> world_f32mat      = {1, 0, 0, 0,
                                                                0, 1, 0, 0,
                                                                0, 0, 1, 0,
                                                                0, 0, 6, 1};

    const auto count_eye_space_draws = [&](const std::array<float, N_FLOATS_PER_MATRIX>& in_model_f32mat,
                                           const std::vector<std::array<float, 3> >&     in_position_vec)
    {
        Tests::ModelTestHelper helper;

        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                          192,
                          projection_f32mat);
        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                          128,
                          view_f32mat);
        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_MATRIX,
                          16384,
                          in_model_f32mat);
        helper.bind(helper.create_swapchain_image() );
        helper.draw_with_geometry(in_position_vec,
                                  30);
        helper.end_frame();

        uint64_t result = 0;

        for (const auto& facts_pair : helper.get_model().draw_facts_map)
        {
            result += facts_pair.second.n_draws_eye_space;
        }

        return result;
    };

    /* The vertices are given in the space of the eye: the model matrix is the identity, and they are 5 and 8 away. */
    EXPECT_EQ(count_eye_space_draws(view_f32mat,
                                    {{0.0f, 0.0f, 5.0f},
                                     {1.0f, 0.0f, 8.0f}}),
              1u);

    /* An object that is placed in the world: its origin is where it is. */
    EXPECT_EQ(count_eye_space_draws(world_f32mat,
                                    {{0.0f, 0.0f, 5.0f},
                                     {1.0f, 0.0f, 8.0f}}),
              0u);

    /* A sky around the camera has vertices behind it too. */
    EXPECT_EQ(count_eye_space_draws(view_f32mat,
                                    {{0.0f, 0.0f, 5.0f},
                                     {0.0f, 0.0f, -5.0f}}),
              0u);
}

TEST(ModelBuilder, AProjectionIsAPerspectiveOneWhateverTheHandednessOfTheCameraIs)
{

    std::array<float, 16> orthographic_f32mat = {1, 0, 0, 0,
                                                 0, 1, 0, 0,
                                                 0, 0, 1, 0,
                                                 0, 0, 0, 1};
    std::array<float, 16> perspective_f32mat  = {1, 0, 0,     0,
                                                 0, 1, 0,     0,
                                                 0, 0, 1,     1,
                                                 0, 0, -0.1f, 0};

    /* A camera that looks down plus z has a 1 where one that looks down minus z has a -1. */
    EXPECT_TRUE(Analysis::APIDumpAnalysis::DrawMeasurer::is_perspective_projection(perspective_f32mat) );

    perspective_f32mat.at(11) = -1.0f;

    EXPECT_TRUE(Analysis::APIDumpAnalysis::DrawMeasurer::is_perspective_projection(perspective_f32mat) );

    /* The identity, and an orthographic projection, which has w of 1. */
    EXPECT_FALSE(Analysis::APIDumpAnalysis::DrawMeasurer::is_perspective_projection(orthographic_f32mat) );

    orthographic_f32mat.at(10) = 0.5f;
    orthographic_f32mat.at(14) = -0.2f;

    EXPECT_FALSE(Analysis::APIDumpAnalysis::DrawMeasurer::is_perspective_projection(orthographic_f32mat) );
}

TEST(ModelBuilder, TheFactsOfADrawSayWhetherItBlends)
{
    Tests::ModelTestHelper helper;

    helper.bind(helper.create_swapchain_image() );
    helper.draw_reading_attachments();
    helper.draw_reading_attachments();
    helper.draw(1,
                3);
    helper.end_frame();

    uint64_t n_blended = 0;
    uint64_t n_draws   = 0;

    for (const auto& facts_pair : helper.get_model().draw_facts_map)
    {
        n_blended += facts_pair.second.n_blended_draws;
        n_draws   += facts_pair.second.n_draws;
    }

    EXPECT_EQ(n_draws,
              3u);
    EXPECT_EQ(n_blended,
              2u);
}

TEST(ModelBuilder, TheFactsOfADrawSayWhetherItSamplesACopyOfThePicture)
{
    Tests::ModelTestHelper helper;
    const auto             copy_target     = helper.create_color_texture();
    const auto             static_texture  = helper.create_static_texture();
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind         (swapchain_image);
    helper.draw_textured(copy_target,
                         1); /* before the copy: it is not a copy of the picture yet */
    helper.copy         (swapchain_image,
                         copy_target);
    helper.draw_textured(copy_target,
                         2);
    helper.draw_textured(static_texture,
                         3);
    helper.end_frame();

    uint64_t n_sampling = 0;

    for (const auto& facts_pair : helper.get_model().draw_facts_map)
    {
        n_sampling += facts_pair.second.n_draws_sampling_copied_color;
    }

    EXPECT_EQ(n_sampling,
              1u);
}

TEST(ModelBuilder, EachDrawSaysWhetherItSamplesACopyOfThePictureToTheReplayAndToTheConverter)
{
    Tests::ModelTestHelper helper;
    const auto             copy_target     = helper.create_color_texture();
    const auto             static_texture  = helper.create_static_texture();
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind         (swapchain_image);
    helper.draw_textured(copy_target,
                         1); /* before the copy: it is not a copy of the picture yet */

    EXPECT_FALSE(helper.get_builder().get_last_draw_is_sampling_copied_color() );

    helper.copy         (swapchain_image,
                         copy_target);
    helper.draw_textured(copy_target,
                         2);

    /* The converter asks as each draw is made. */
    EXPECT_TRUE(helper.get_builder().get_last_draw_is_sampling_copied_color() );
    ASSERT_EQ  (helper.get_builder().get_call_draw_key_vec().size(),
                1u);
    EXPECT_TRUE(helper.get_builder().get_call_draw_key_vec().at(0).is_sampling_copied_color);

    helper.draw_textured(static_texture,
                         3);

    EXPECT_FALSE(helper.get_builder().get_last_draw_is_sampling_copied_color() );

    helper.end_frame();

    /* The replay reads it from the draws of the frame it has played. */
    const auto& draw_vec = helper.get_builder().get_completed_frame().draw_instance_vec;

    ASSERT_EQ(draw_vec.size(),
              3u);
    EXPECT_FALSE(draw_vec.at(0).is_sampling_copied_color);
    EXPECT_TRUE (draw_vec.at(1).is_sampling_copied_color);
    EXPECT_FALSE(draw_vec.at(2).is_sampling_copied_color);
}

TEST(ModelBuilder, ADrawWhoseVerticesAreNotKnownHasNoSurfaceDepth)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> view_f32mat     = {1, 0, 0, 0,
                                                              0, 1, 0, 0,
                                                              0, 0, 1, 0,
                                                              0, 0, 4, 1};

    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                      128,
                      view_f32mat);
    helper.bind(swapchain_image);
    helper.draw(0, 30);
    helper.end_frame();

    EXPECT_FALSE(helper.get_model().depth_histogram_map.empty() );
    EXPECT_TRUE (helper.get_model().surface_depth_histogram_map.empty() );
}

TEST(ModelBuilder, VerticesAreWantedOnlyWhenTheHistoryIsKept)
{
    Tests::ModelTestHelper with_history;
    Tests::ModelTestHelper without_history(false); /* in_keeps_history */

    EXPECT_TRUE (with_history.get_builder().wants_geometry() );
    EXPECT_FALSE(without_history.get_builder().wants_geometry() );
}

TEST(ModelBuilder, ADrawWhoseVerticesReachAllFourEdgesOfThePictureCoversTheView)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    std::array<float, N_FLOATS_PER_MATRIX> projection_f32mat = {1, 0, 0,     0,
                                                                0, 1, 0,     0,
                                                                0, 0, 1,     1,
                                                                0, 0, -0.1f, 0};
    std::array<float, N_FLOATS_PER_MATRIX> view_f32mat       = {1, 0, 0, 0,
                                                                0, 1, 0, 0,
                                                                0, 0, 1, 0,
                                                                0, 0, 0, 1};

    /* A quad of the size of the picture at depth 2: its corners are at plus and minus 2 in x and y. */
    {
        Tests::ModelTestHelper helper;
        const auto             swapchain_image = helper.create_swapchain_image();

        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                          192,
                          projection_f32mat);
        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                          128,
                          view_f32mat);
        helper.bind(swapchain_image);
        helper.draw_with_geometry({{-2.0f, -2.0f, 2.0f},
                                   { 2.0f, -2.0f, 2.0f},
                                   {-2.0f,  2.0f, 2.0f},
                                   { 2.0f,  2.0f, 2.0f}},
                                  4);
        helper.end_frame();

        ASSERT_EQ(helper.get_model().covering_draw_key_map.size(),
                  1u);
        EXPECT_EQ(helper.get_model().covering_draw_key_map.begin()->second.size(),
                  1u);
    }

    /* A quad of a part of it, and a quad that covers the width but not the height: neither is. */
    {
        Tests::ModelTestHelper helper;
        const auto             swapchain_image = helper.create_swapchain_image();

        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                          192,
                          projection_f32mat);
        helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                          128,
                          view_f32mat);
        helper.bind(swapchain_image);
        helper.draw_with_geometry({{-0.5f, -0.5f, 2.0f},
                                   { 0.5f, -0.5f, 2.0f},
                                   {-0.5f,  0.5f, 2.0f},
                                   { 0.5f,  0.5f, 2.0f}},
                                  4);
        helper.draw_with_geometry({{-2.0f, -0.5f, 2.0f},
                                   { 2.0f, -0.5f, 2.0f},
                                   {-2.0f,  0.5f, 2.0f},
                                   { 2.0f,  0.5f, 2.0f}},
                                  4);
        helper.end_frame();

        EXPECT_TRUE(helper.get_model().covering_draw_key_map.empty() );
    }
}

TEST(ModelBuilder, TheDrawsOfOneSignatureAreToldApartBySizeAndAKeyThatHasCoveredTheViewIsKept)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image  = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> projection_f32mat = {1, 0, 0,     0,
                                                                0, 1, 0,     0,
                                                                0, 0, 1,     1,
                                                                0, 0, -0.1f, 0};
    std::array<float, N_FLOATS_PER_MATRIX> view_f32mat       = {1, 0, 0, 0,
                                                                0, 1, 0, 0,
                                                                0, 0, 1, 0,
                                                                0, 0, 0, 1};

    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      192,
                      projection_f32mat);
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::VIEW_MATRIX,
                      128,
                      view_f32mat);
    helper.bind(swapchain_image);

    /* The same state and buffers: a quad of the size of the picture of 4 vertices, and a small one of 6. */
    helper.draw_with_geometry({{-2.0f, -2.0f, 2.0f},
                               { 2.0f, -2.0f, 2.0f},
                               {-2.0f,  2.0f, 2.0f},
                               { 2.0f,  2.0f, 2.0f}},
                              4);

    const uint64_t covering_key = helper.get_builder().get_last_draw_cover_key();

    helper.draw_with_geometry({{-0.5f, -0.5f, 2.0f},
                               { 0.5f, -0.5f, 2.0f},
                               {-0.5f,  0.5f, 2.0f},
                               { 0.5f,  0.5f, 2.0f}},
                              6);

    const uint64_t partial_key = helper.get_builder().get_last_draw_cover_key();

    EXPECT_NE(covering_key,
              partial_key);
    ASSERT_EQ(helper.get_model().covering_draw_key_map.size(),
              0u); /* a pass is added to the model when it is over */

    /* The same size as the covering one, and it does not cover: the key stays, for a quad of that size is the whole picture at times. */
    helper.draw_with_geometry({{-0.5f, -0.5f, 2.0f},
                               { 0.5f, -0.5f, 2.0f},
                               {-0.5f,  0.5f, 2.0f},
                               { 0.5f,  0.5f, 2.0f}},
                              4);
    helper.end_frame();

    EXPECT_EQ(helper.get_builder().get_last_draw_cover_key(),
              covering_key);
    ASSERT_EQ(helper.get_model().covering_draw_key_map.size(),
              1u);
    EXPECT_EQ(helper.get_model().covering_draw_key_map.begin()->second,
              std::set<uint64_t>({covering_key}) );
}

TEST(ModelBuilder, AMatrixOfTheModelAndTheViewTogetherIsTheWholeWayToTheCamera)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> modelview_f32mat = {1, 0,  0, 0,
                                                               0, 1,  0, 0,
                                                               0, 0,  1, 0,
                                                               0, 0, -4, 1};

    /* A camera of OpenGL looks down minus z: the origin is 4 in front of it, and the vertices are 2 and 10 further. */
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_VIEW_MATRIX,
                      0,
                      modelview_f32mat);
    helper.bind(swapchain_image);
    helper.draw_with_geometry({{0.0f, 0.0f, -2.0f},
                               {0.0f, 0.0f, -10.0f}},
                              30,
                              true); /* in_is_camera_right_handed */
    helper.end_frame();

    const auto& model = helper.get_model();

    ASSERT_EQ(model.surface_depth_histogram_map.size(),
              1u);

    const auto& histogram = model.surface_depth_histogram_map.begin()->second;

    EXPECT_EQ(histogram.get_total_weight(),
              30u);
    EXPECT_NEAR(histogram.get_depth_at_fraction(0.25),
                6.0f,
                0.6f);
    EXPECT_NEAR(histogram.get_depth_at_fraction(0.75),
                14.0f,
                1.4f);

    /* The depth of the origin of the object is the one of the camera's: 4 in front of it. */
    ASSERT_EQ(model.depth_histogram_map.size(),
              1u);
    EXPECT_NEAR(model.depth_histogram_map.begin()->second.get_depth_at_fraction(0.5),
                4.0f,
                0.5f);
}

TEST(ModelBuilder, AVertexBehindACameraOfOpenGLIsNotCounted)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> modelview_f32mat = {1, 0, 0, 0,
                                                               0, 1, 0, 0,
                                                               0, 0, 1, 0,
                                                               0, 0, 0, 1};

    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_VIEW_MATRIX,
                      0,
                      modelview_f32mat);
    helper.bind(swapchain_image);

    /* One vertex 5 in front of the camera (at minus 5), one 5 behind it: only the first is what the eyes look at. */
    helper.draw_with_geometry({{0.0f, 0.0f, -5.0f},
                               {0.0f, 0.0f,  5.0f}},
                              20,
                              true); /* in_is_camera_right_handed */
    helper.end_frame();

    const auto& model = helper.get_model();

    ASSERT_EQ(model.surface_depth_histogram_map.size(),
              1u);

    const auto& histogram = model.surface_depth_histogram_map.begin()->second;

    EXPECT_EQ(histogram.get_total_weight(),
              10u);
    EXPECT_NEAR(histogram.get_depth_at_fraction(0.5),
                5.0f,
                0.5f);
}

TEST(ModelBuilder, TheNearPlaneOfAProjectionOfOpenGLIsAtTheShiftOverTheScaleLessOne)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> modelview_f32mat = {1, 0, 0, 0,
                                                               0, 1, 0, 0,
                                                               0, 0, 1, 0,
                                                               0, 0, 0, 1};

    /* glFrustum(-1, 1, -0.75, 0.75, 1, 100). */
    std::array<float, N_FLOATS_PER_MATRIX> projection_f32mat = {};

    projection_f32mat.at(0)  = 1.0f;
    projection_f32mat.at(5)  = 1.0f / 0.75f;
    projection_f32mat.at(10) = -101.0f / 99.0f;
    projection_f32mat.at(11) = -1.0f;
    projection_f32mat.at(14) = -200.0f / 99.0f;

    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_VIEW_MATRIX,
                      0,
                      modelview_f32mat);
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      64,
                      projection_f32mat);
    helper.bind(swapchain_image);

    /* One vertex in front of the near plane (0.5, the plane is at 1), one in view at 5. */
    helper.draw_with_geometry({{0.0f, 0.0f, -0.5f},
                               {0.0f, 0.0f, -5.0f}},
                              20,
                              true); /* in_is_camera_right_handed */
    helper.end_frame();

    const auto& model = helper.get_model();

    ASSERT_EQ(model.surface_depth_histogram_map.size(),
              1u);

    const auto& histogram = model.surface_depth_histogram_map.begin()->second;

    EXPECT_EQ(histogram.get_total_weight(),
              10u);
    EXPECT_NEAR(histogram.get_depth_at_fraction(0.5),
                5.0f,
                0.5f);
}

TEST(ModelBuilder, AnOrthographicProjectionOfOpenGLHasNoDepth)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> identity_f32mat  = {1, 0, 0, 0,
                                                               0, 1, 0, 0,
                                                               0, 0, 1, 0,
                                                               0, 0, 0, 1};

    /* The last element of an orthographic projection is 1, as it is in Direct3D. */
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_VIEW_MATRIX,
                      0,
                      identity_f32mat);
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      64,
                      identity_f32mat);
    helper.bind(swapchain_image);
    helper.draw_with_geometry({{0.0f, 0.0f, -5.0f}},
                              3,
                              true); /* in_is_camera_right_handed */
    helper.end_frame();

    EXPECT_TRUE(helper.get_model().depth_histogram_map.empty() );
    EXPECT_TRUE(helper.get_model().surface_depth_histogram_map.empty() );
}

namespace
{
    /* The projection of the first and the second draw of a pass: orthographic (the last element is 1) or perspective (it is 0, and the one before it is 1). */
    /* What glOrtho(0, 640, 0, 480, -1, 1) makes. */
    std::array<float, 16> make_orthographic_f32mat()
    {
        return {2.0f / 640.0f, 0.0f,          0.0f, 0.0f,
                0.0f,          2.0f / 480.0f, 0.0f, 0.0f,
                0.0f,          0.0f,         -1.0f, 0.0f,
               -1.0f,         -1.0f,          0.0f, 1.0f};
    }

    std::array<float, 16> make_perspective_f32mat()
    {
        return {1, 0, 0, 0,
                0, 1, 0, 0,
                0, 0, 1, 1,
                0, 0, 0, 0};
    }
}

namespace
{
    /* How many draws the facts of the model count, and how many of them are flat layers. */
    void count_flat_layer_draws(const Analysis::APIDumpAnalysis::Model& in_model,
                                uint64_t*                               out_n_draws_ptr,
                                uint64_t*                               out_n_flat_layer_draws_ptr)
    {
        *out_n_draws_ptr            = 0;
        *out_n_flat_layer_draws_ptr = 0;

        for (const auto& facts_pair : in_model.draw_facts_map)
        {
            *out_n_draws_ptr            += facts_pair.second.n_draws;
            *out_n_flat_layer_draws_ptr += facts_pair.second.n_draws_flat_layer;
        }
    }
}

namespace
{
    /* How many of the draw structures of the model are orthographic. */
    size_t count_orthographic_structures(const Analysis::APIDumpAnalysis::Model& in_model)
    {
        size_t result = 0;

        for (const auto& structure_pair : in_model.draw_structure_map)
        {
            if (structure_pair.second.is_orthographic)
            {
                ++result;
            }
        }

        return result;
    }
}

TEST(ModelBuilder, ADrawWithAnOrthographicProjectionIsAnotherStructureThanOneWithAPerspective)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind(swapchain_image);

    /* The same state: a scene and a panel of a screen, in the one pass. */
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      64,
                      make_perspective_f32mat() );
    helper.draw      (1);
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      64,
                      make_orthographic_f32mat() );
    helper.draw      (1);
    helper.end_frame ();

    const auto& model = helper.get_model();

    EXPECT_EQ(model.draw_structure_map.size(),
              2u);
    EXPECT_EQ(count_orthographic_structures(model),
              1u);
}

TEST(ModelBuilder, TheIdentityIsNoProjectionAndIsNotToldApart)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind      (swapchain_image);
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      64,
                      {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
    helper.draw      (1);
    helper.end_frame ();

    EXPECT_EQ(count_orthographic_structures(helper.get_model() ),
              0u);
}

TEST(ModelBuilder, AFlatDrawThroughTheIdentityProjectionIsAFlatLayerWithoutBeingOrthographic)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> identity_f32mat  = {1, 0, 0, 0,
                                                               0, 1, 0, 0,
                                                               0, 0, 1, 0,
                                                               0, 0, 0, 1};
    uint64_t                               n_draws          = 0;
    uint64_t                               n_flat_layers    = 0;

    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_VIEW_MATRIX,
                      0,
                      identity_f32mat);
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      64,
                      identity_f32mat);
    helper.bind        (swapchain_image);
    helper.set_viewport(0, 0, 640, 480);

    /* A full-screen quad at one depth, as a program draws the last layer of its picture. */
    helper.draw_with_geometry({{-1.0f, -1.0f, -0.999f},
                               { 1.0f, -1.0f, -0.999f},
                               { 1.0f,  1.0f, -0.999f},
                               {-1.0f,  1.0f, -0.999f}},
                              4);
    helper.end_frame();

    count_flat_layer_draws(helper.get_model(),
                          &n_draws,
                          &n_flat_layers);

    EXPECT_EQ(n_draws,
              1u);
    EXPECT_EQ(n_flat_layers,
              1u);

    /* The structure, and so the keys of a recipe, are those that the identity always gave. */
    EXPECT_EQ(count_orthographic_structures(helper.get_model() ),
              0u);
}

TEST(ModelBuilder, ADrawThroughTheIdentityProjectionWhoseVerticesHaveDepthIsNotAFlatLayer)
{
    constexpr size_t N_FLOATS_PER_MATRIX = 16;

    Tests::ModelTestHelper                 helper;
    const auto                             swapchain_image = helper.create_swapchain_image();
    std::array<float, N_FLOATS_PER_MATRIX> identity_f32mat  = {1, 0, 0, 0,
                                                               0, 1, 0, 0,
                                                               0, 0, 1, 0,
                                                               0, 0, 0, 1};
    uint64_t                               n_draws          = 0;
    uint64_t                               n_flat_layers    = 0;

    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::MODEL_VIEW_MATRIX,
                      0,
                      identity_f32mat);
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      64,
                      identity_f32mat);
    helper.bind        (swapchain_image);
    helper.set_viewport(0, 0, 640, 480);

    /* The same quad with its corners at different depths: a program that sets no projection and puts a scene in the model-view matrix. */
    helper.draw_with_geometry({{-1.0f, -1.0f, -0.2f},
                               { 1.0f, -1.0f, -0.4f},
                               { 1.0f,  1.0f, -0.6f},
                               {-1.0f,  1.0f, -0.8f}},
                              4);
    helper.end_frame();

    count_flat_layer_draws(helper.get_model(),
                          &n_draws,
                          &n_flat_layers);

    EXPECT_EQ(n_draws,
              1u);
    EXPECT_EQ(n_flat_layers,
              0u);
}

TEST(ModelBuilder, NoDrawWithAPerspectiveProjectionOrNoProjectionIsOrthographic)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind(swapchain_image);
    helper.draw(1); /* no projection */
    helper.set_matrix(Analysis::APIDumpAnalysis::ConstantSemantic::PROJECTION_MATRIX,
                      64,
                      make_perspective_f32mat() );
    helper.draw      (2);
    helper.end_frame ();

    EXPECT_EQ(count_orthographic_structures(helper.get_model() ),
              0u);
}

TEST(ModelBuilder, TheCallsOfADrawBeginWithItsOwnUnlessTheFrontEndSaysTheyBeginEarlier)
{
    Tests::ModelTestHelper helper;
    const auto             swapchain_image = helper.create_swapchain_image();

    helper.bind    (swapchain_image);
    helper.draw    (1);
    helper.draw    (2);
    helper.end_frame();

    const auto& draw_vec = helper.get_builder().get_completed_frame().draw_instance_vec;

    ASSERT_EQ(draw_vec.size(),
              2u);

    for (const auto& draw : draw_vec)
    {
        EXPECT_EQ(draw.first_call_index,
                  draw.call_index);
    }
}
