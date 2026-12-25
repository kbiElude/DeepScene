/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for DepthReplacementDetector: the depth of a pass has to be read before the call that overwrites it.
 */
#include <gtest/gtest.h>
#include "stereo/core/depth_replacement_detector.h"
#include <vector>

namespace
{
    typedef APIInterceptor::APIFunctionArgument Argument;

    bool is_depth_replaced(const APIInterceptor::APIFunction& in_function,
                           const std::vector<Argument>&       in_argument_vec)
    {
        return Stereo::Core::DepthReplacementDetector::is_depth_replaced(in_function,
                                                                         static_cast<uint32_t>(in_argument_vec.size() ),
                                                                         in_argument_vec.data() );
    }

    /* Clear(self, Count, pRects, Flags, Color, Z, Stencil) */
    std::vector<Argument> make_clear_arguments(const uint32_t& in_flags)
    {
        return {Argument::create_void_ptr(nullptr),
                Argument::create_u32     (0),
                Argument::create_void_ptr(nullptr),
                Argument::create_u32     (in_flags),
                Argument::create_u32     (0),
                Argument::create_fp32    (1.0f),
                Argument::create_u32     (0)};
    }
}

TEST(DepthReplacementDetector, AClearCountsOnlyIfItClearsTheDepth)
{
    constexpr auto     CLEAR         = APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR;
    constexpr uint32_t STENCIL_FLAG  = 4;
    constexpr uint32_t TARGET_FLAG   = 1;
    constexpr uint32_t Z_BUFFER_FLAG = 2;

    EXPECT_TRUE (is_depth_replaced(CLEAR, make_clear_arguments(Z_BUFFER_FLAG) ) );
    EXPECT_TRUE (is_depth_replaced(CLEAR, make_clear_arguments(TARGET_FLAG | Z_BUFFER_FLAG | STENCIL_FLAG) ) );
    EXPECT_FALSE(is_depth_replaced(CLEAR, make_clear_arguments(TARGET_FLAG | STENCIL_FLAG) ) );
}

TEST(DepthReplacementDetector, ACallWithTooFewArgumentsDoesNotCount)
{
    EXPECT_FALSE(is_depth_replaced(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR,
                                   {}) );
}

TEST(DepthReplacementDetector, AnotherDepthBufferCounts)
{
    EXPECT_TRUE (is_depth_replaced(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE,
                                   {}) );
    EXPECT_FALSE(is_depth_replaced(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERTARGET,
                                   {}) );
}

TEST(DepthReplacementDetector, KnowsTheClearOfOpenGL)
{
    constexpr uint32_t COLOR_BUFFER_BIT = 0x00004000;
    constexpr uint32_t DEPTH_BUFFER_BIT = 0x00000100;

    EXPECT_TRUE (is_depth_replaced(APIInterceptor::APIFUNCTION_GL_GLCLEAR,
                                   {Argument::create_u32(COLOR_BUFFER_BIT | DEPTH_BUFFER_BIT)}) );
    EXPECT_FALSE(is_depth_replaced(APIInterceptor::APIFUNCTION_GL_GLCLEAR,
                                   {Argument::create_u32(COLOR_BUFFER_BIT)}) );
}
