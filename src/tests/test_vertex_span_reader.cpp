/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for VertexSpanReader (which calls of a frame are kept as vertex spans) and for GLRecordedCallPlayer, which makes them again.
 */
#include <gtest/gtest.h>
#include "dumped_call_factory.h"
#include "map_chunk_source.h"
#include "stereo/OpenGL/gl_recorded_call_player.h"
#include "vertex_span_reader.h"
#include <string.h>
#include <string>
#include <vector>

class VertexSpanReaderTest : public ::testing::Test
{
protected:
    static const uint32_t THREAD_ID = 7;

    /* A call of the thread with numbers for arguments. */
    static Capture::APIDumpLoader::DumpedAPICall make_float_call(const APIInterceptor::APIFunction& in_function,
                                                                 const std::vector<float>&          in_value_vec)
    {
        Capture::APIDumpLoader::DumpedAPICall result = Tests::make_call(in_function);

        result.thread_id = THREAD_ID;

        for (const auto& value : in_value_vec)
        {
            result.arg_in_vec.push_back(APIInterceptor::APIFunctionArgument::create_fp32(value) );
        }

        return result;
    }

    /* A call that gives its numbers in memory: they are in the chunk. */
    Capture::APIDumpLoader::DumpedAPICall make_vector_call(const APIInterceptor::APIFunction& in_function,
                                                           const std::vector<float>&          in_value_vec)
    {
        constexpr uint32_t CHUNK_ID = 3;

        Capture::APIDumpLoader::DumpedAPICall result = make_float_call(in_function,
                                                                       {});
        Capture::APIDumpLoader::DataChunk     chunk_u8vec(in_value_vec.size() * sizeof(float) );

        ::memcpy(chunk_u8vec.data(),
                 in_value_vec.data(),
                 chunk_u8vec.size() );

        m_source.chunk_map[CHUNK_ID] = chunk_u8vec;

        result.arg_in_vec.push_back(APIInterceptor::APIFunctionArgument::create_data_chunk_id(CHUNK_ID) );

        return result;
    }

    void open_block()
    {
        m_reader.on_call(make_float_call(APIInterceptor::APIFUNCTION_GL_GLBEGIN,
                                         {}),
                         true); /* in_opens_block */
    }

    bool read(const Capture::APIDumpLoader::DumpedAPICall& in_call)
    {
        return m_reader.read(in_call,
                             m_source,
                            &m_read_call);
    }

    bool reads_a_vertex()
    {
        return read(make_float_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX2F,
                                    {1.0f, 2.0f}) );
    }

    Stereo::OpenGL::RecordedCall                m_read_call;
    Stereo::Replay::EngineDLL::VertexSpanReader m_reader;
    Tests::MapChunkSource                       m_source;
};

TEST_F(VertexSpanReaderTest, OnlyTheCallsOfAnOpenBlockAreRead)
{
    EXPECT_FALSE(reads_a_vertex() );

    open_block();

    EXPECT_TRUE(reads_a_vertex() );

    m_reader.on_call(make_float_call(APIInterceptor::APIFUNCTION_GL_GLEND,
                                     {}),
                     false); /* in_opens_block */

    EXPECT_FALSE(reads_a_vertex() );
}

TEST_F(VertexSpanReaderTest, ABlockWhoseVerticesCannotBeCountedIsNotOpened)
{
    open_block();

    m_reader.on_call(make_float_call(APIInterceptor::APIFUNCTION_GL_GLBEGIN,
                                     {}),
                     false); /* in_opens_block */

    EXPECT_FALSE(reads_a_vertex() );
}

TEST_F(VertexSpanReaderTest, TheNumbersAreReadFromTheArgumentsAndFromMemory)
{
    typedef Stereo::OpenGL::RecordedCallKind RecordedCallKind;

    open_block();

    ASSERT_TRUE(read(make_float_call(APIInterceptor::APIFUNCTION_GL_GLCOLOR4F,
                                     {0.1f, 0.2f, 0.3f, 0.4f}) ) );
    EXPECT_EQ  (m_read_call.kind,
                RecordedCallKind::COLOR4);
    EXPECT_EQ  (m_read_call.value_fp32vec4,
                (std::array<float, 4>{0.1f, 0.2f, 0.3f, 0.4f}) );

    /* What the call does not give is 0, and not what the call before it gave. */
    ASSERT_TRUE(read(make_vector_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV,
                                      {5.0f, 6.0f, 7.0f}) ) );
    EXPECT_EQ  (m_read_call.kind,
                RecordedCallKind::VERTEX3);
    EXPECT_EQ  (m_read_call.value_fp32vec4,
                (std::array<float, 4>{5.0f, 6.0f, 7.0f, 0.0f}) );
}

TEST_F(VertexSpanReaderTest, ACallThatCannotBeReadIsAnOrdinaryOne)
{
    open_block();

    /* Too few arguments, too few bytes, no chunk, and a function that does not give floats. */
    EXPECT_FALSE(read(make_float_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX3F,
                                      {1.0f, 2.0f}) ) );
    EXPECT_FALSE(read(make_vector_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV,
                                       {1.0f, 2.0f}) ) );

    m_source.chunk_map.clear();

    EXPECT_FALSE(read(make_float_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV,
                                      {}) ) );
    EXPECT_FALSE(read(make_float_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX3D,
                                      {1.0f, 2.0f, 3.0f}) ) );
    EXPECT_FALSE(read(make_float_call(APIInterceptor::APIFUNCTION_GL_GLEND,
                                      {}) ) );

    /* None of them closed the block. */
    EXPECT_TRUE(reads_a_vertex() );
}

TEST_F(VertexSpanReaderTest, ACallOfAnotherThreadIsAnOrdinaryOne)
{
    auto call = make_float_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX2F,
                                {1.0f, 2.0f});

    open_block();

    call.thread_id = THREAD_ID + 1;

    EXPECT_FALSE(read(call) );
}

TEST_F(VertexSpanReaderTest, AnotherApiOrANewDisplayListClosesTheBlockAndAnotherGLCallDoesNot)
{
    open_block();

    m_reader.on_call(make_float_call(APIInterceptor::APIFUNCTION_GL_GLMATERIALFV,
                                     {}),
                     false); /* in_opens_block */

    EXPECT_TRUE(reads_a_vertex() );

    m_reader.on_call(make_float_call(APIInterceptor::APIFUNCTION_WGL_WGLMAKECURRENT,
                                     {}),
                     false); /* in_opens_block */

    EXPECT_FALSE(reads_a_vertex() );

    open_block();

    m_reader.on_call(make_float_call(APIInterceptor::APIFUNCTION_GL_GLNEWLIST,
                                     {}),
                     false); /* in_opens_block */

    EXPECT_FALSE(reads_a_vertex() );
}

/* What the functions given to the player were called with. */
static std::vector<std::string> g_made_call_vec;

static void note_call(const char*               in_name_ptr,
                      const std::vector<float>& in_value_vec)
{
    std::string text = in_name_ptr;

    for (const auto& value : in_value_vec)
    {
        text += " "                                      +
                std::to_string(static_cast<int>(value) );
    }

    g_made_call_vec.push_back(text);
}

TEST(GLRecordedCallPlayer, EachCallIsMadeWithItsOwnFunctionAndInOrder)
{
    typedef Stereo::OpenGL::RecordedCallKind RecordedCallKind;

    Stereo::OpenGL::GLVertexFunctions         functions;
    std::vector<Stereo::OpenGL::RecordedCall> recorded_call_vec;

    functions.color3f_func_ptr     = [](GLfloat in_red, GLfloat in_green, GLfloat in_blue)                   { note_call("color3", {in_red, in_green, in_blue}); };
    functions.color4f_func_ptr     = [](GLfloat in_red, GLfloat in_green, GLfloat in_blue, GLfloat in_alpha) { note_call("color4", {in_red, in_green, in_blue, in_alpha}); };
    functions.normal3f_func_ptr    = [](GLfloat in_x, GLfloat in_y, GLfloat in_z)                            { note_call("normal3", {in_x, in_y, in_z}); };
    functions.tex_coord2f_func_ptr = [](GLfloat in_s, GLfloat in_t)                                          { note_call("texcoord2", {in_s, in_t}); };
    functions.vertex2f_func_ptr    = [](GLfloat in_x, GLfloat in_y)                                          { note_call("vertex2", {in_x, in_y}); };
    functions.vertex3f_func_ptr    = [](GLfloat in_x, GLfloat in_y, GLfloat in_z)                            { note_call("vertex3", {in_x, in_y, in_z}); };

    for (const auto& kind : {RecordedCallKind::VERTEX3,
                             RecordedCallKind::COLOR3,
                             RecordedCallKind::COLOR4,
                             RecordedCallKind::NORMAL3,
                             RecordedCallKind::TEXCOORD2,
                             RecordedCallKind::VERTEX2})
    {
        Stereo::OpenGL::RecordedCall call;

        call.kind           = kind;
        call.value_fp32vec4 = {1.0f, 2.0f, 3.0f, 4.0f};

        recorded_call_vec.push_back(call);
    }

    g_made_call_vec.clear();

    Stereo::OpenGL::GLRecordedCallPlayer::play(functions,
                                               recorded_call_vec.data(),
                                               recorded_call_vec.size() );

    EXPECT_EQ(g_made_call_vec,
              (std::vector<std::string>{"vertex3 1 2 3",
                                        "color3 1 2 3",
                                        "color4 1 2 3 4",
                                        "normal3 1 2 3",
                                        "texcoord2 1 2",
                                        "vertex2 1 2"}) );
}
