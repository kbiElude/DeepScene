/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for ModelviewKeeper: how long a model-view matrix that was read from the device is used.
 */
#include <gtest/gtest.h>
#include "modelview_keeper.h"

class ModelviewKeeperTest : public ::testing::Test
{
protected:
    static const uint32_t THREAD_ID = 7;

    ModelviewKeeperTest()
    {
        m_modelview_f32mat.fill(2.0f);
    }

    bool is_kept(const uint32_t& in_thread_id = THREAD_ID)
    {
        std::array<float, 16> modelview_f32mat = {};

        const bool result = m_keeper.get(in_thread_id,
                                        &modelview_f32mat);

        if (result)
        {
            EXPECT_EQ(modelview_f32mat,
                      m_modelview_f32mat);
        }

        return result;
    }

    void keep()
    {
        m_keeper.keep(THREAD_ID,
                      m_modelview_f32mat);
    }

    Stereo::Replay::EngineDLL::ModelviewKeeper m_keeper;
    std::array<float, 16>                      m_modelview_f32mat;
};

TEST_F(ModelviewKeeperTest, ThereIsNoMatrixUntilOneIsKept)
{
    EXPECT_FALSE(is_kept() );

    keep();

    EXPECT_TRUE(is_kept() );

    m_keeper.forget();

    EXPECT_FALSE(is_kept() );
}

TEST_F(ModelviewKeeperTest, ItIsKeptOverTheBlocksOfVertices)
{
    keep();

    m_keeper.on_call_made(APIInterceptor::APIFUNCTION_GL_GLBEGIN);
    m_keeper.on_call_made(APIInterceptor::APIFUNCTION_GL_GLEND);
    m_keeper.on_call_made(APIInterceptor::APIFUNCTION_GL_GLBEGIN);

    EXPECT_TRUE(is_kept() );
}

TEST_F(ModelviewKeeperTest, EveryOtherCallEndsIt)
{
    /* The last ones can change the matrix without being about a matrix: a list, the attributes, another context. */
    for (const auto& function : {APIInterceptor::APIFUNCTION_GL_GLLOADIDENTITY,
                                 APIInterceptor::APIFUNCTION_GL_GLPOPMATRIX,
                                 APIInterceptor::APIFUNCTION_GL_GLTRANSLATEF,
                                 APIInterceptor::APIFUNCTION_GL_GLDISABLE,
                                 APIInterceptor::APIFUNCTION_GL_GLCALLLIST,
                                 APIInterceptor::APIFUNCTION_GL_GLPOPATTRIB,
                                 APIInterceptor::APIFUNCTION_WGL_WGLMAKECURRENT})
    {
        keep();

        m_keeper.on_call_made(function);

        EXPECT_FALSE(is_kept() ) << function;
    }
}

TEST_F(ModelviewKeeperTest, AnotherThreadDoesNotGetIt)
{
    keep();

    EXPECT_FALSE(is_kept(THREAD_ID + 1) );
    EXPECT_TRUE (is_kept() );
}
