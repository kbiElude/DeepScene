/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Checks of the OpenGL front end following display lists: the calls made between glNewList and glEndList are kept in the list, with the data
 * that they refer to, and are made each time the list is called.
 */
#include "analysis/api_dump_analysis/frontends/OpenGL/gl_list_handler.h"
#include <gtest/gtest.h>
#include "gl_frontend_fixture.h"

namespace
{
    class GLFrontendLists : public Tests::GLFrontendFixture
    {
    protected:
        enum : uint32_t
        {
            COMPILE             = 0x00001300,
            COMPILE_AND_EXECUTE = 0x00001301,
            GL_TRIANGLES        = 0x00000004
        };

        /* A triangle between three vertices, which are given as the data of a pointer (the calls of a list keep it). */
        void add_triangle()
        {
            m_builder.begin    (GL_TRIANGLES);
            m_builder.vertex3fv({0.0f, 0.0f, -1.0f});
            m_builder.vertex3fv({1.0f, 0.0f, -1.0f});
            m_builder.vertex3fv({0.0f, 1.0f, -1.0f});
            m_builder.end      ();
        }

        /* A list of one triangle. */
        void make_triangle_list(const uint32_t& in_list)
        {
            m_builder.new_list(in_list,
                               COMPILE);
            add_triangle      ();
            m_builder.end_list();
        }

        /* What the list does to what an eye has of its own. */
        Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence get_eye_dependence(const uint32_t& in_list)
        {
            Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence result = Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::INDEPENDENT;

            EXPECT_TRUE(m_harness.get_frontend().find_list_eye_dependence(in_list,
                                                                          &result) ) << "list " << in_list;

            return result;
        }

        uint64_t get_n_draws() const
        {
            return m_harness.get_model().frame_record_vec.at(0).n_draws;
        }

        /* A block of vertices that are given as arguments, with positions that differ from vertex to vertex. */
        void add_block(Tests::GLCallBuilder* inout_builder_ptr,
                       const uint32_t&       in_n_vertices)
        {
            inout_builder_ptr->begin(GL_TRIANGLES);
            add_vertices            (inout_builder_ptr,
                                     in_n_vertices);
            inout_builder_ptr->end  ();
        }

        /* The same with a normal before each vertex. */
        void add_block_with_normals(Tests::GLCallBuilder* inout_builder_ptr,
                                    const uint32_t&       in_n_vertices)
        {
            inout_builder_ptr->begin(GL_TRIANGLES);

            for (uint32_t n_vertex = 0;
                          n_vertex < in_n_vertices;
                        ++n_vertex)
            {
                inout_builder_ptr->add_call(APIInterceptor::APIFUNCTION_GL_GLNORMAL3F,
                                            {APIInterceptor::APIFunctionArgument::create_fp32(0.0f),
                                             APIInterceptor::APIFunctionArgument::create_fp32(0.0f),
                                             APIInterceptor::APIFunctionArgument::create_fp32(1.0f)});

                add_vertices(inout_builder_ptr,
                             1);
            }

            inout_builder_ptr->end();
        }

        void add_vertices(Tests::GLCallBuilder* inout_builder_ptr,
                          const uint32_t&       in_n_vertices)
        {
            for (uint32_t n_vertex = 0;
                          n_vertex < in_n_vertices;
                        ++n_vertex)
            {
                inout_builder_ptr->vertex3f(static_cast<float>(n_vertex) * 0.01f,
                                            static_cast<float>(n_vertex % 7),
                                            -1.0f);
            }
        }

        /* The keys of the draws that the last call made. */
        static std::vector<Analysis::APIDumpAnalysis::DrawKeys> get_draw_key_vec(Harness* inout_harness_ptr)
        {
            return inout_harness_ptr->get_builder().get_call_draw_key_vec();
        }

        /* A context which is current, for a builder that the test makes itself. */
        void start_builder(Tests::GLCallBuilder* inout_builder_ptr)
        {
            inout_builder_ptr->make_current(DEVICE_CONTEXT_ADDRESS,
                                            CONTEXT_ADDRESS);
            inout_builder_ptr->viewport    (0,
                                            0,
                                            640,
                                            480);
        }

        /* A list that holds a block makes the draw that the same block makes in the program, whether or not the analysis keeps the positions of the vertices. */
        void test_list_block_equals_program_block(const bool&     in_keeps_history,
                                                  const uint32_t& in_n_vertices)
        {
            Tests::GLCallBuilder listed_builder;
            Harness              listed_harness(in_keeps_history);
            Tests::GLCallBuilder program_builder;
            Harness              program_harness(in_keeps_history);

            start_builder(&program_builder);
            add_block    (&program_builder,
                          in_n_vertices);
            program_harness.feed(program_builder);

            start_builder(&listed_builder);
            listed_builder.new_list (1,
                                     COMPILE);
            add_block               (&listed_builder,
                                     in_n_vertices);
            listed_builder.end_list ();
            listed_builder.call_list(1);
            listed_harness.feed(listed_builder);

            const auto listed_key_vec  = get_draw_key_vec(&listed_harness);
            const auto program_key_vec = get_draw_key_vec(&program_harness);

            ASSERT_EQ(program_key_vec.size(),
                      1u);
            ASSERT_EQ(listed_key_vec.size(),
                      1u);
            EXPECT_EQ(listed_key_vec.at(0).cover_key,
                      program_key_vec.at(0).cover_key);
            EXPECT_EQ(listed_key_vec.at(0).signature_key,
                      program_key_vec.at(0).signature_key);
            EXPECT_EQ(listed_harness.get_frontend().get_n_unfollowed_calls(),
                      0u);
        }
    };
}

TEST_F(GLFrontendLists, ACallOfAListMakesItsCalls)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    make_triangle_list    (1);
    m_builder.call_list   (1);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              1u);
    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              0u);
    EXPECT_EQ(m_harness.get_frontend().get_n_unsupported_calls(),
              0u);
}

TEST_F(GLFrontendLists, AListIsMadeEachTimeItIsCalled)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    make_triangle_list    (1);
    m_builder.call_list   (1);
    m_builder.call_list   (1);
    m_builder.call_list   (1);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              3u);
    EXPECT_EQ(m_harness.get_model().draw_structure_map.size(),
              1u);
}

TEST_F(GLFrontendLists, AListWhichIsNotCalledMakesNothing)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    make_triangle_list    (1);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              0u);
}

TEST_F(GLFrontendLists, ACallMadeWhileAListIsMadeIsNotMadeThen)
{
    start(640,
          480);

    m_builder.new_list (1,
                        COMPILE);
    m_builder.translate(5.0,
                        0.0,
                        0.0);
    m_builder.end_list ();

    feed         ();
    read_matrices();

    EXPECT_FLOAT_EQ(m_modelview_f32mat.at(12),
                    0.0f);
}

TEST_F(GLFrontendLists, ACallOfAListMakesItsStateChangesEachTime)
{
    start(640,
          480);

    m_builder.new_list (1,
                        COMPILE);
    m_builder.translate(5.0,
                        0.0,
                        0.0);
    m_builder.end_list ();
    m_builder.call_list(1);
    m_builder.call_list(1);

    feed         ();
    read_matrices();

    EXPECT_FLOAT_EQ(m_modelview_f32mat.at(12),
                    10.0f);
}

TEST_F(GLFrontendLists, AListWithAnotherPipelineStateMakesAnotherDraw)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    m_builder.new_list    (1,
                           COMPILE);
    m_builder.enable      (0x0B71); /* GL_DEPTH_TEST */
    add_triangle          ();
    m_builder.end_list    ();
    add_triangle          ();
    m_builder.call_list   (1);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              2u);
    EXPECT_EQ(m_harness.get_model().draw_structure_map.size(),
              2u);
}

TEST_F(GLFrontendLists, AListCanCallAnotherList)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    make_triangle_list    (1);
    m_builder.new_list    (2,
                           COMPILE);
    m_builder.call_list   (1);
    m_builder.call_list   (1);
    m_builder.end_list    ();
    m_builder.call_list   (2);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              2u);
}

TEST_F(GLFrontendLists, AListWhichCallsItselfIsNotMadeForEver)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    m_builder.new_list    (1,
                           COMPILE);
    m_builder.call_list   (1);
    m_builder.end_list    ();
    m_builder.call_list   (1);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              0u);
    EXPECT_GE(m_harness.get_frontend().get_n_unfollowed_calls(),
              1u);
}

TEST_F(GLFrontendLists, ADeletedListIsNotCalled)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    make_triangle_list    (1);
    make_triangle_list    (2);
    make_triangle_list    (3);
    m_builder.delete_lists(1,
                           2);
    m_builder.call_list   (1);
    m_builder.call_list   (2);
    m_builder.call_list   (3);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              1u);
    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              2u);
}

TEST_F(GLFrontendLists, AListThatWasGeneratedAndNeverCompiledIsEmptyAndFollowed)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    m_builder.gen_lists   (3,
                           10);
    make_triangle_list    (11);
    m_builder.call_list   (10);
    m_builder.call_list   (11);
    m_builder.call_list   (12);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              1u);
    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              0u);
}

TEST_F(GLFrontendLists, AGeneratedListThatWasDeletedIsNotFollowedAgain)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    m_builder.gen_lists   (2,
                           5);
    m_builder.delete_lists(5,
                           1);
    m_builder.call_list   (5);
    m_builder.call_list   (6);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              1u);
}

TEST_F(GLFrontendLists, AListBeyondTheGeneratedRangeIsNotFollowed)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    m_builder.gen_lists   (2,
                           5);
    m_builder.call_list   (4);
    m_builder.call_list   (7);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              2u);
}

TEST_F(GLFrontendLists, AGenListsCallThatFailedGeneratesNothing)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    m_builder.gen_lists   (2,
                           0);
    m_builder.call_list   (1);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              1u);
}

TEST_F(GLFrontendLists, AListWhichWasNeverMadeIsNotFollowed)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    m_builder.call_list   (7);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              0u);
    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              1u);
}

TEST_F(GLFrontendLists, ACompileAndExecuteListIsMadeAtOnceAndWhenCalled)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    m_builder.new_list    (1,
                           COMPILE_AND_EXECUTE);
    add_triangle          ();
    m_builder.end_list    ();
    m_builder.call_list   (1);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              2u);
}

TEST_F(GLFrontendLists, ADrawOfArraysInAListKeepsItsData)
{
    typedef Tests::GLCallBuilder::ClientArray ClientArray;

    const ClientArray vertices = Tests::GLCallBuilder::make_vertex_array({{0.0f, 0.0f, -1.0f},
                                                                          {1.0f, 0.0f, -1.0f},
                                                                          {0.0f, 1.0f, -1.0f} });

    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    m_builder.new_list    (1,
                           COMPILE);
    m_builder.draw_arrays (GL_TRIANGLES,
                           0,
                           3,
                           {vertices});
    m_builder.end_list    ();
    m_builder.call_list   (1);
    m_builder.call_list   (1);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    size_t n_buffers = 0;

    for (const auto& resource : m_harness.get_model().resource_vec)
    {
        if (resource.description.kind == Analysis::APIDumpAnalysis::ResourceKind::BUFFER_VERTEX)
        {
            ++n_buffers;
        }
    }

    EXPECT_EQ(get_n_draws(),
              2u);
    EXPECT_EQ(n_buffers,
              1u);
    EXPECT_EQ(m_harness.get_frontend().get_n_unfollowed_calls(),
              0u);
}

TEST_F(GLFrontendLists, AListMadeInOneContextIsCalledInAnother)
{
    start(640,
          480);

    m_builder.clear       (COLOR_BUFFER_BIT);
    make_triangle_list    (1);
    m_builder.make_current(DEVICE_CONTEXT_ADDRESS,
                           OTHER_CONTEXT_ADDRESS);
    m_builder.viewport    (0,
                           0,
                           640,
                           480);
    m_builder.call_list   (1);
    m_builder.swap_buffers(DEVICE_CONTEXT_ADDRESS);

    feed();

    EXPECT_EQ(get_n_draws(),
              1u);
}

TEST_F(GLFrontendLists, AListWhichOnlyDrawsAndSetsStateIsEyeIndependent)
{
    start(640,
          480);

    m_builder.new_list (1,
                        COMPILE);
    m_builder.enable   (0x0B71); /* GL_DEPTH_TEST */
    add_triangle       ();
    m_builder.end_list ();

    feed();

    EXPECT_EQ(get_eye_dependence(1),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::INDEPENDENT);
}

TEST_F(GLFrontendLists, AListWhichMovesTheMatricesRelativeToTheCurrentOnesIsToldSo)
{
    start(640,
          480);

    m_builder.new_list (1,
                        COMPILE);
    m_builder.translate(1.0,
                        0.0,
                        0.0);
    m_builder.rotate   (90.0f,
                        0.0f,
                        1.0f,
                        0.0f);
    m_builder.push_matrix();
    m_builder.pop_matrix ();
    add_triangle       ();
    m_builder.end_list ();

    feed();

    EXPECT_EQ(get_eye_dependence(1),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::RELATIVE_MATRIX_ONLY);
}

TEST_F(GLFrontendLists, AListThatMakesSomethingRelativeToTheMatrixOfTheMomentIsRelativeToTheMatrix)
{
    start(640,
          480);

    /* The position of a light, and a clip plane: each is turned into the coordinates of the eye by the matrix that is there when the list is called. */
    m_builder.new_list(1,
                       COMPILE);
    m_builder.add_call(APIInterceptor::APIFUNCTION_GL_GLLIGHTFV,
                       {APIInterceptor::APIFunctionArgument::create_u32_glenum(0x4000),
                        APIInterceptor::APIFunctionArgument::create_u32_glenum(0x1203),
                        APIInterceptor::APIFunctionArgument::create_i32       (0)});
    m_builder.end_list();
    m_builder.new_list(2,
                       COMPILE);
    m_builder.add_call(APIInterceptor::APIFUNCTION_GL_GLCLIPPLANE,
                       {APIInterceptor::APIFunctionArgument::create_u32_glenum(0x3000),
                        APIInterceptor::APIFunctionArgument::create_i32       (0)});
    m_builder.end_list();

    /* A list that calls such a list is too. */
    m_builder.new_list (3,
                        COMPILE);
    m_builder.call_list(1);
    m_builder.end_list ();

    /* A material is not. */
    m_builder.new_list(4,
                       COMPILE);
    m_builder.add_call(APIInterceptor::APIFUNCTION_GL_GLMATERIALFV,
                       {APIInterceptor::APIFunctionArgument::create_u32_glenum(0x0408),
                        APIInterceptor::APIFunctionArgument::create_u32_glenum(0x1200),
                        APIInterceptor::APIFunctionArgument::create_i32       (0)});
    m_builder.end_list();

    feed();

    EXPECT_EQ(get_eye_dependence(1),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::RELATIVE_MATRIX_ONLY);
    EXPECT_EQ(get_eye_dependence(2),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::RELATIVE_MATRIX_ONLY);
    EXPECT_EQ(get_eye_dependence(3),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::RELATIVE_MATRIX_ONLY);
    EXPECT_EQ(get_eye_dependence(4),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::INDEPENDENT);
}

TEST_F(GLFrontendLists, AListWhichSetsAValueOfItsOwnIsEyeDependent)
{
    start(640,
          480);

    m_builder.new_list     (1,
                            COMPILE);
    m_builder.load_identity();
    m_builder.end_list     ();
    m_builder.new_list     (2,
                            COMPILE);
    m_builder.frustum      (-1.0, 1.0, -1.0, 1.0, 1.0, 100.0);
    m_builder.end_list     ();
    m_builder.new_list     (3,
                            COMPILE);
    m_builder.ortho        (0.0, 640.0, 0.0, 480.0, -1.0, 1.0);
    m_builder.end_list     ();
    m_builder.new_list     (4,
                            COMPILE);
    m_builder.viewport     (0,
                            0,
                            320,
                            480);
    m_builder.end_list     ();
    m_builder.new_list     (5,
                            COMPILE);
    m_builder.scissor      (0,
                            0,
                            320,
                            480);
    m_builder.end_list     ();
    m_builder.new_list     (6,
                            COMPILE);
    m_builder.load_matrix  ({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
    m_builder.end_list     ();

    feed();

    for (uint32_t list = 1;
                  list <= 6;
                ++list)
    {
        EXPECT_EQ(get_eye_dependence(list),
                  Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::EYE_DEPENDENT) << "list " << list;
    }
}

TEST_F(GLFrontendLists, TheStrongestCallOfAListTellsWhatItIs)
{
    start(640,
          480);

    m_builder.new_list     (1,
                            COMPILE);
    m_builder.translate    (1.0,
                            0.0,
                            0.0);
    m_builder.load_identity();
    m_builder.translate    (1.0,
                            0.0,
                            0.0);
    m_builder.end_list     ();

    feed();

    EXPECT_EQ(get_eye_dependence(1),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::EYE_DEPENDENT);
}

TEST_F(GLFrontendLists, AListWhichCallsAnotherIsWhatTheOtherIs)
{
    start(640,
          480);

    make_triangle_list (1);
    m_builder.new_list (2,
                        COMPILE);
    m_builder.translate(1.0,
                        0.0,
                        0.0);
    m_builder.end_list ();
    m_builder.new_list     (3,
                            COMPILE);
    m_builder.load_identity();
    m_builder.end_list     ();
    m_builder.new_list (4,
                        COMPILE);
    m_builder.call_list(1);
    m_builder.end_list ();
    m_builder.new_list (5,
                        COMPILE);
    m_builder.call_list(2);
    m_builder.end_list ();
    m_builder.new_list (6,
                        COMPILE);
    m_builder.call_list(3);
    m_builder.end_list ();
    m_builder.new_list (7,
                        COMPILE);
    m_builder.call_list(99); /* not made (yet): it is taken for the worst */
    m_builder.end_list ();

    feed();

    EXPECT_EQ(get_eye_dependence(4),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::INDEPENDENT);
    EXPECT_EQ(get_eye_dependence(5),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::RELATIVE_MATRIX_ONLY);
    EXPECT_EQ(get_eye_dependence(6),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::EYE_DEPENDENT);
    EXPECT_EQ(get_eye_dependence(7),
              Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::EYE_DEPENDENT);
}

TEST_F(GLFrontendLists, AListWhichWasNeverMadeHasNoDependence)
{
    start(640,
          480);

    feed();

    Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence dependence = Analysis::APIDumpAnalysis::Frontends::GLListEyeDependence::INDEPENDENT;

    EXPECT_FALSE(m_harness.get_frontend().find_list_eye_dependence(42,
                                                                   &dependence) );
}

TEST_F(GLFrontendLists, ACallOfAListGivesTheKeysOfEachDrawItMakes)
{
    start(640,
          480);

    make_triangle_list(1);
    m_builder.call_list(1);
    feed();

    EXPECT_EQ(m_harness.get_builder().get_call_draw_key_vec().size(),
              1u);

    m_builder.call_list(1);
    m_builder.call_list(1);
    feed();

    EXPECT_EQ(m_harness.get_builder().get_call_draw_key_vec().size(),
              1u);
}

TEST_F(GLFrontendLists, ACallThatDrawsNothingGivesNoKeys)
{
    start(640,
          480);

    make_triangle_list(1);
    m_builder.call_list(1);
    m_builder.clear    (COLOR_BUFFER_BIT);
    feed();

    EXPECT_TRUE(m_harness.get_builder().get_call_draw_key_vec().empty() );
}

TEST_F(GLFrontendLists, AListWithManyVerticesMakesTheDrawOfTheSameBlockInTheProgram)
{
    constexpr uint32_t N_VERTICES = 300;

    /* The live converter builds the model without history: the vertices of the list are taken as a count. */
    test_list_block_equals_program_block(false, /* in_keeps_history */
                                         N_VERTICES);
}

TEST_F(GLFrontendLists, AListWithManyVerticesMakesTheDrawOfTheSameBlockInTheProgramWhenThePositionsAreKept)
{
    constexpr uint32_t N_VERTICES = 300;

    /* With the history, the positions are kept, so the vertices of the list are made one by one. */
    test_list_block_equals_program_block(true, /* in_keeps_history */
                                         N_VERTICES);
}

TEST_F(GLFrontendLists, TheVerticesOfAListContinueTheBlockThatTheProgramHasOpen)
{
    constexpr uint32_t N_LIST_VERTICES = 5;
    constexpr uint32_t N_VERTICES      = 7;

    Tests::GLCallBuilder listed_builder;
    Harness              listed_harness(false); /* in_keeps_history */
    Tests::GLCallBuilder program_builder;
    Harness              program_harness(false); /* in_keeps_history */

    start_builder(&program_builder);
    add_block    (&program_builder,
                  N_VERTICES);
    program_harness.feed(program_builder);

    start_builder(&listed_builder);
    listed_builder.new_list (1,
                             COMPILE);
    add_vertices            (&listed_builder,
                             N_LIST_VERTICES);
    listed_builder.end_list ();
    listed_builder.begin    (GL_TRIANGLES);
    listed_builder.call_list(1);
    add_vertices            (&listed_builder,
                             N_VERTICES - N_LIST_VERTICES);
    listed_builder.end      ();
    listed_harness.feed(listed_builder);

    const auto listed_key_vec  = get_draw_key_vec(&listed_harness);
    const auto program_key_vec = get_draw_key_vec(&program_harness);

    ASSERT_EQ(program_key_vec.size(),
              1u);
    ASSERT_EQ(listed_key_vec.size(),
              1u);
    EXPECT_EQ(listed_key_vec.at(0).cover_key,
              program_key_vec.at(0).cover_key);
}

TEST_F(GLFrontendLists, AListWithVerticesOnlyMakesNothingWhenNoBlockIsOpen)
{
    constexpr uint32_t N_VERTICES = 40;

    Tests::GLCallBuilder builder;
    Harness              harness(false); /* in_keeps_history */

    start_builder(&builder);
    builder.new_list (1,
                      COMPILE);
    add_vertices     (&builder,
                      N_VERTICES);
    builder.end_list ();
    builder.call_list(1);
    harness.feed(builder);

    EXPECT_TRUE(get_draw_key_vec(&harness).empty() );
    EXPECT_EQ(harness.get_frontend().get_n_unfollowed_calls(),
              0u);
}

TEST_F(GLFrontendLists, AListWithSeveralBlocksMakesTheDrawsOfTheSameBlocksInTheProgram)
{
    constexpr uint32_t N_FIRST_VERTICES  = 90;
    constexpr uint32_t N_SECOND_VERTICES = 30;

    Tests::GLCallBuilder listed_builder;
    Harness              listed_harness(false); /* in_keeps_history */
    Tests::GLCallBuilder program_builder;
    Harness              program_harness(false); /* in_keeps_history */

    start_builder(&program_builder);
    add_block    (&program_builder,
                  N_FIRST_VERTICES);
    program_harness.feed(program_builder);

    const auto first_program_key_vec = get_draw_key_vec(&program_harness);

    add_block(&program_builder,
              N_SECOND_VERTICES);
    program_harness.feed(program_builder);

    const auto second_program_key_vec = get_draw_key_vec(&program_harness);

    start_builder(&listed_builder);
    listed_builder.new_list (1,
                             COMPILE);
    add_block               (&listed_builder,
                             N_FIRST_VERTICES);
    add_block               (&listed_builder,
                             N_SECOND_VERTICES);
    listed_builder.end_list ();
    listed_builder.call_list(1);
    listed_harness.feed(listed_builder);

    const auto listed_key_vec = get_draw_key_vec(&listed_harness);

    ASSERT_EQ(first_program_key_vec.size(),
              1u);
    ASSERT_EQ(second_program_key_vec.size(),
              1u);
    ASSERT_EQ(listed_key_vec.size(),
              2u);
    EXPECT_EQ(listed_key_vec.at(0).cover_key,
              first_program_key_vec.at(0).cover_key);
    EXPECT_EQ(listed_key_vec.at(1).cover_key,
              second_program_key_vec.at(0).cover_key);
    EXPECT_NE(listed_key_vec.at(0).cover_key,
              listed_key_vec.at(1).cover_key);
}

TEST_F(GLFrontendLists, NormalsBetweenTheVerticesOfAListDoNotBreakUpTheirRun)
{
    constexpr uint32_t N_VERTICES = 50;

    Tests::GLCallBuilder                                 builder;
    Analysis::APIDumpAnalysis::Frontends::GLListHandler  handler;
    uint32_t                                             n_calls_made = 0;
    std::vector<uint32_t>                                n_vertices_vec;
    Analysis::APIDumpAnalysis::Frontends::GLContextState state;

    const auto call_func = [&n_calls_made](const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                           const Capture::APIDumpLoader::Workload&      in_workload)
    {
        (void) in_call;
        (void) in_workload;

        n_calls_made++;
    };

    const auto vertex_run_func = [&n_vertices_vec](const uint32_t& in_n_vertices)
    {
        n_vertices_vec.push_back(in_n_vertices);

        return true;
    };

    builder.new_list      (1,
                           COMPILE);
    add_block_with_normals(&builder,
                           N_VERTICES);
    builder.end_list      ();
    builder.call_list     (1);

    const auto& call_vec = *builder.get_workload().dumped_api_call_vec_ptr;

    handler.handle_new_list(call_vec.front(),
                            &state);

    for (size_t n_call = 1;
                n_call < call_vec.size() - 2;
              ++n_call)
    {
        handler.record_call(call_vec.at(n_call),
                            builder.get_workload(),
                            &state);
    }

    handler.handle_end_list (&state);
    handler.handle_call_list(call_vec.back(),
                             call_func,
                             vertex_run_func);

    /* All the vertices in one run, and glBegin and glEnd made as calls. */
    ASSERT_EQ(n_vertices_vec.size(),
              1u);
    EXPECT_EQ(n_vertices_vec.at(0),
              N_VERTICES);
    EXPECT_EQ(n_calls_made,
              2u);
    EXPECT_EQ(handler.get_n_unfollowed_calls(),
              0u);
}

TEST_F(GLFrontendLists, AListWithNormalsMakesTheDrawOfTheSameBlockInTheProgram)
{
    constexpr uint32_t N_VERTICES = 60;

    for (const bool keeps_history : {false, true})
    {
        Tests::GLCallBuilder listed_builder;
        Harness              listed_harness(keeps_history);
        Tests::GLCallBuilder program_builder;
        Harness              program_harness(keeps_history);

        start_builder         (&program_builder);
        add_block_with_normals(&program_builder,
                               N_VERTICES);
        program_harness.feed(program_builder);

        start_builder           (&listed_builder);
        listed_builder.new_list (1,
                                 COMPILE);
        add_block_with_normals  (&listed_builder,
                                 N_VERTICES);
        listed_builder.end_list ();
        listed_builder.call_list(1);
        listed_harness.feed(listed_builder);

        const auto listed_key_vec  = get_draw_key_vec(&listed_harness);
        const auto program_key_vec = get_draw_key_vec(&program_harness);

        ASSERT_EQ(program_key_vec.size(),
                  1u);
        ASSERT_EQ(listed_key_vec.size(),
                  1u);
        EXPECT_EQ(listed_key_vec.at(0).cover_key,
                  program_key_vec.at(0).cover_key);
        EXPECT_EQ(listed_key_vec.at(0).signature_key,
                  program_key_vec.at(0).signature_key);
    }
}
