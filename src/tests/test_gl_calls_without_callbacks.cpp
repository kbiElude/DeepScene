/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Checks of the OpenGL calls that the converter does not need a callback after (the calls that pass a vertex) or at all (the calls that set a color, a normal or a texture
 * coordinate): the analysis finds the same of a frame whether or not it sees what the vertex calls returned and the calls that set an attribute.
 */
#include <gtest/gtest.h>
#include "analysis/api_dump_analysis/frontends/analysis_session.h"
#include "analysis/api_dump_analysis/frontends/OpenGL/gl_function_policy.h"
#include "capture/api_dump_names/function_names.h"
#include "common/callbacks.h"
#include "gl_frontend_fixture.h"
#include "live_call_analyzer.h"
#include <vector>

namespace
{
    class GLCallsWithoutCallbacks : public Tests::GLFrontendFixture
    {
    protected:
        /* A frame of two blocks with every kind of vertex call and with calls that set attributes, under a perspective projection. */
        void make_frame()
        {
            constexpr uint32_t QUAD_STRIP = 0x8;
            constexpr uint32_t TRIANGLES  = 0x4;

            start(640,
                  480);

            m_builder.matrix_mode  (PROJECTION);
            m_builder.load_identity();
            m_builder.frustum      (-1.0,
                                    1.0,
                                    -1.0,
                                    1.0,
                                    1.0,
                                    100.0);
            m_builder.matrix_mode  (MODELVIEW);
            m_builder.load_identity();
            m_builder.clear        (COLOR_BUFFER_BIT);

            for (uint32_t n_block = 0;
                          n_block < 2;
                        ++n_block)
            {
                const float depth = -2.0f - 3.0f * static_cast<float>(n_block);

                m_builder.begin((n_block == 0) ? TRIANGLES
                                               : QUAD_STRIP);

                m_builder.add_call(APIInterceptor::APIFUNCTION_GL_GLCOLOR4F,
                                   {APIInterceptor::APIFunctionArgument::create_fp32(1.0f),
                                    APIInterceptor::APIFunctionArgument::create_fp32(0.5f),
                                    APIInterceptor::APIFunctionArgument::create_fp32(0.25f),
                                    APIInterceptor::APIFunctionArgument::create_fp32(1.0f)});
                m_builder.add_call(APIInterceptor::APIFUNCTION_GL_GLTEXCOORD2F,
                                   {APIInterceptor::APIFunctionArgument::create_fp32(0.0f),
                                    APIInterceptor::APIFunctionArgument::create_fp32(1.0f)});
                m_builder.vertex3f(0.0f,
                                   0.0f,
                                   depth);
                m_builder.add_call(APIInterceptor::APIFUNCTION_GL_GLNORMAL3F,
                                   {APIInterceptor::APIFunctionArgument::create_fp32(0.0f),
                                    APIInterceptor::APIFunctionArgument::create_fp32(0.0f),
                                    APIInterceptor::APIFunctionArgument::create_fp32(1.0f)});
                m_builder.vertex3fv({1.0f, 0.0f, depth});
                m_builder.vertex2f (0.0f,
                                    1.0f);
                m_builder.vertex3f (1.0f,
                                    1.0f,
                                    depth - 1.0f);
                m_builder.end();
            }

            m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);
        }
    };

    /* What of a frame the analysis finds: the keys, the facts of the draws, and the counts. */
    std::vector<uint64_t> summarize(const Analysis::APIDumpAnalysis::Model& in_model)
    {
        std::vector<uint64_t> result_vec;

        for (const auto& entry : in_model.draw_structure_map)
        {
            result_vec.push_back(entry.first);
        }

        for (const auto& entry : in_model.draw_facts_map)
        {
            const auto& facts = entry.second;

            result_vec.push_back(entry.first.first);
            result_vec.push_back(entry.first.second);
            result_vec.push_back(facts.n_draws);
            result_vec.push_back(facts.n_draws_flat_layer);
            result_vec.push_back(facts.n_draws_with_footprint);
            result_vec.push_back(*reinterpret_cast<const uint32_t*>(&facts.view_depth_max) );
            result_vec.push_back(*reinterpret_cast<const uint32_t*>(&facts.view_depth_min) );
            result_vec.push_back(*reinterpret_cast<const uint32_t*>(&facts.x_max) );
            result_vec.push_back(*reinterpret_cast<const uint32_t*>(&facts.y_max) );
        }

        for (const auto& frame : in_model.frame_record_vec)
        {
            result_vec.push_back(frame.n_draws);
            result_vec.push_back(frame.n_passes);
            result_vec.push_back(frame.shape_id);
        }

        return result_vec;
    }
}

TEST_F(GLCallsWithoutCallbacks, TheFrontEndFindsTheSameWithoutWhatTheVertexCallsReturned)
{
    make_frame();
    feed();

    ASSERT_EQ(m_harness.get_model().frame_record_vec.size(),
              1u);
    ASSERT_EQ(m_harness.get_model().frame_record_vec.at(0).n_draws,
              2u);

    const auto with_outputs = summarize(m_harness.get_model() );

    /* The calls as a call that is analysed before it is made has them: no outputs, and nothing that it returned. */
    auto& call_vec = *m_builder.get_workload().dumped_api_call_vec_ptr;

    for (auto& call : call_vec)
    {
        if (Stereo::ConverterDLL::LiveCallAnalyzer::is_analyzed_before_the_call(call.func) ||
            Stereo::ConverterDLL::LiveCallAnalyzer::is_attribute_call           (call.func) )
        {
            call.arg_out_vec.clear();

            call.returned_value_ptr.reset();
        }
    }

    Harness harness;

    harness.feed(m_builder);

    EXPECT_EQ(summarize(harness.get_model() ),
              with_outputs);
    EXPECT_EQ(harness.get_frontend().get_n_unsupported_calls(),
              0u);
}

TEST_F(GLCallsWithoutCallbacks, TheFrontEndFindsTheSameWithoutTheCallsThatSetAnAttribute)
{
    make_frame();
    feed();

    const auto with_attributes = summarize(m_harness.get_model() );

    Harness harness;

    {
        const auto& call_vec = *m_builder.get_workload().dumped_api_call_vec_ptr;

        for (size_t n_call = 0;
                    n_call < call_vec.size();
                  ++n_call)
        {
            if (Stereo::ConverterDLL::LiveCallAnalyzer::is_attribute_call(call_vec.at(n_call).func) == false)
            {
                harness.get_builder().begin_call(n_call,
                                                 call_vec.at(n_call).timestamp_qpc);
                harness.get_frontend().on_call  (call_vec.at(n_call),
                                                 m_builder.get_workload() );
            }
        }
    }

    EXPECT_EQ(summarize(harness.get_model() ),
              with_attributes);
}

TEST_F(GLCallsWithoutCallbacks, TheFrontEndFindsTheSameWhenTheVerticesOfABlockAreCountedAndNotGiven)
{
    make_frame();
    feed();

    ASSERT_EQ(m_harness.get_frontend().get_n_unsupported_calls(),
              0u);

    /* The model as the live converter builds it: no history, so no positions are kept. */
    Harness reference(false); /* in_keeps_history */

    reference.feed(m_builder);

    const auto with_vertex_calls = summarize(reference.get_model() );

    ASSERT_FALSE(with_vertex_calls.empty() );

    /* The vertex calls that a block records are not given to the front end. It is given how many there were, before the call that ends the block. */
    Harness harness(false); /* in_keeps_history */

    {
        const auto& call_vec    = *m_builder.get_workload().dumped_api_call_vec_ptr;
        uint32_t    n_vertices  = 0;

        for (size_t n_call = 0;
                    n_call < call_vec.size();
                  ++n_call)
        {
            const auto& call      = call_vec.at(n_call);
            const bool  is_vertex = (call.func == APIInterceptor::APIFUNCTION_GL_GLVERTEX2F  ||
                                     call.func == APIInterceptor::APIFUNCTION_GL_GLVERTEX2FV ||
                                     call.func == APIInterceptor::APIFUNCTION_GL_GLVERTEX3F  ||
                                     call.func == APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV);

            if (is_vertex)
            {
                n_vertices++;
            }
            else
            {
                if (call.func == APIInterceptor::APIFUNCTION_GL_GLEND)
                {
                    harness.get_frontend().add_block_vertices(call.thread_id,
                                                              n_vertices);

                    n_vertices = 0;
                }

                harness.get_builder().begin_call(n_call,
                                                 call.timestamp_qpc);
                harness.get_frontend().on_call  (call,
                                                 m_builder.get_workload() );
            }
        }
    }

    EXPECT_EQ(summarize(harness.get_model() ),
              with_vertex_calls);
}

TEST_F(GLCallsWithoutCallbacks, ASessionNumbersTheCallsTheSameWhenTheCallsOfABlockAreOnlyCounted)
{
    constexpr uint32_t COMPILE_AND_EXECUTE = 0x1301;
    constexpr uint32_t LIST                = 1;
    constexpr uint32_t TRIANGLES           = 0x4;

    typedef Analysis::APIDumpAnalysis::Frontends::AnalysisSession AnalysisSession;

    make_frame();

    /* A block of a display list that is being made is given as calls: the list keeps them. */
    m_builder.new_list(LIST,
                       COMPILE_AND_EXECUTE);
    m_builder.begin   (TRIANGLES);
    m_builder.vertex3f(0.0f,
                       0.0f,
                       -2.0f);
    m_builder.vertex3f(1.0f,
                       0.0f,
                       -2.0f);
    m_builder.vertex3f(0.0f,
                       1.0f,
                       -2.0f);
    m_builder.end      ();
    m_builder.end_list ();
    m_builder.call_list(LIST);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    const auto& workload     = m_builder.get_workload();
    AnalysisSession session  (false); /* in_keeps_history */
    AnalysisSession reference(false); /* in_keeps_history */
    bool            is_block_counted = false;
    uint32_t        n_counted_blocks = 0;
    uint32_t        n_frames         = 0;

    for (const auto& call : *workload.dumped_api_call_vec_ptr)
    {
        const bool is_vertex    = (call.func == APIInterceptor::APIFUNCTION_GL_GLVERTEX2F  ||
                                   call.func == APIInterceptor::APIFUNCTION_GL_GLVERTEX3F  ||
                                   call.func == APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV);
        const bool is_attribute = (call.func == APIInterceptor::APIFUNCTION_GL_GLCOLOR4F   ||
                                   call.func == APIInterceptor::APIFUNCTION_GL_GLNORMAL3F  ||
                                   call.func == APIInterceptor::APIFUNCTION_GL_GLTEXCOORD2F);
        const bool is_frame_ended_in_reference = reference.process_call(call,
                                                                        workload);
        bool       is_frame_ended              = false;

        if (is_block_counted           &&
            (is_vertex || is_attribute) )
        {
            session.process_block_call(call.thread_id,
                                       is_vertex,
                                       call.timestamp_qpc);
        }
        else
        {
            is_frame_ended = session.process_call(call,
                                                  workload);

            if (call.func == APIInterceptor::APIFUNCTION_GL_GLBEGIN)
            {
                is_block_counted = session.can_count_block_vertices(call.thread_id);

                if (is_block_counted)
                {
                    n_counted_blocks++;
                }
            }
            else
            {
                is_block_counted = false;
            }
        }

        ASSERT_EQ(is_frame_ended,
                  is_frame_ended_in_reference);

        if (is_frame_ended)
        {
            const auto& frame          = session.get_completed_frame  ();
            const auto& expected_frame = reference.get_completed_frame();

            n_frames++;

            EXPECT_EQ(frame.first_call_index,
                      expected_frame.first_call_index);
            EXPECT_EQ(frame.shape_key,
                      expected_frame.shape_key);
            ASSERT_EQ(frame.draw_instance_vec.size(),
                      expected_frame.draw_instance_vec.size() );

            for (size_t n_draw = 0;
                        n_draw < frame.draw_instance_vec.size();
                      ++n_draw)
            {
                const auto& draw          = frame.draw_instance_vec.at         (n_draw);
                const auto& expected_draw = expected_frame.draw_instance_vec.at(n_draw);

                EXPECT_EQ(draw.call_index,
                          expected_draw.call_index);
                EXPECT_EQ(draw.cover_key,
                          expected_draw.cover_key);
                EXPECT_EQ(draw.first_call_index,
                          expected_draw.first_call_index);
                EXPECT_EQ(draw.structure_key,
                          expected_draw.structure_key);
            }
        }
    }

    /* The two blocks of the first frame, and not the one of the list. */
    EXPECT_EQ(n_counted_blocks,
              2u);
    EXPECT_EQ(n_frames,
              2u);

    const auto summary          = session.get_summary  ();
    const auto expected_summary = reference.get_summary();

    EXPECT_EQ(summary.first_timestamp_qpc,
              expected_summary.first_timestamp_qpc);
    EXPECT_EQ(summary.last_timestamp_qpc,
              expected_summary.last_timestamp_qpc);
    EXPECT_EQ(summary.n_calls,
              expected_summary.n_calls);
    EXPECT_EQ(summary.n_calls_by_group_map,
              expected_summary.n_calls_by_group_map);
}

TEST_F(GLCallsWithoutCallbacks, TheVerticesOfABlockAreNotCountedWhenTheirPositionsAreKept)
{
    constexpr uint32_t TRIANGLES = 0x4;

    Analysis::APIDumpAnalysis::Frontends::AnalysisSession session(true); /* in_keeps_history */

    start          (640,
                    480);
    m_builder.begin(TRIANGLES);

    for (const auto& call : *m_builder.get_workload().dumped_api_call_vec_ptr)
    {
        session.process_call(call,
                             m_builder.get_workload() );

        EXPECT_FALSE(session.can_count_block_vertices(call.thread_id) );
    }
}

TEST(LiveCallAnalyzerPredicates, VertexCallsAreAnalysedBeforeTheyAreMadeAndNothingElseIs)
{
    using Stereo::ConverterDLL::LiveCallAnalyzer;

    EXPECT_TRUE (LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX3F) );
    EXPECT_TRUE (LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV) );
    EXPECT_TRUE (LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX2I) );
    EXPECT_TRUE (LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX4DV) );
    EXPECT_FALSE(LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_GL_GLBEGIN) );
    EXPECT_FALSE(LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_GL_GLEND) );
    EXPECT_FALSE(LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_GL_GLCOLOR4F) );
    EXPECT_FALSE(LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_GL_GLBINDTEXTURE) );
    EXPECT_FALSE(LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_GL_GLGENTEXTURES) );
    EXPECT_FALSE(LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_GDI32_SWAPBUFFERS) );
    EXPECT_FALSE(LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_PRESENT) );
    EXPECT_FALSE(LiveCallAnalyzer::is_analyzed_before_the_call(APIInterceptor::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_SETRENDERSTATE) );
}

TEST(LiveCallAnalyzerPredicates, EveryAttributeCallIsOneThatTheFrontEndLeavesOut)
{
    using Stereo::ConverterDLL::LiveCallAnalyzer;

    uint32_t n_attribute_calls = 0;

    for (uint32_t n_api_func = 0;
                  n_api_func < APIInterceptor::APIFUNCTION_COUNT;
                ++n_api_func)
    {
        const auto function = static_cast<APIInterceptor::APIFunction>(n_api_func);

        if (LiveCallAnalyzer::is_attribute_call(function) )
        {
            n_attribute_calls++;

            EXPECT_TRUE (Analysis::APIDumpAnalysis::Frontends::GLFunctionPolicy::is_left_out_by_design(function) ) << Capture::APIDumpNames::get_function_name(function);
            EXPECT_FALSE(LiveCallAnalyzer::is_analyzed_before_the_call(function) )                                  << Capture::APIDumpNames::get_function_name(function);
            EXPECT_FALSE(LiveCallAnalyzer::is_draw(function) )                                                      << Capture::APIDumpNames::get_function_name(function);
        }
    }

    EXPECT_GT(n_attribute_calls,
              100u);
}

TEST(LiveCallAnalyzerPredicates, AVertexCallGivesUpItsChunkWhenItStartsAndNeedsNoCallAfterIt)
{
    Stereo::ConverterDLL::LiveCallAnalyzer call_analyzer;

    const std::vector<uint8_t> bytes_u8_vec(12, 7);
    const auto                 held_before = APIInterceptor::get_n_held_data_chunks();
    const auto                 chunk_id    = APIInterceptor::register_data_chunk(bytes_u8_vec.data(),
                                                                                 static_cast<uint32_t>(bytes_u8_vec.size() ) );
    const auto                 argument    = APIInterceptor::APIFunctionArgument::create_data_chunk_id(chunk_id);

    call_analyzer.on_pre(APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV,
                         1,
                        &argument);

    const void* data_ptr = nullptr;
    uint32_t    n_bytes  = 0;

    EXPECT_TRUE(call_analyzer.get_last_call_chunk(chunk_id,
                                                 &data_ptr,
                                                 &n_bytes) );
    EXPECT_EQ  (n_bytes,
                bytes_u8_vec.size() );
    EXPECT_EQ  (APIInterceptor::get_n_held_data_chunks(),
                held_before);
}
