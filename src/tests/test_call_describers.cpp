/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Checks of the describers of the calls of OpenGL and of Direct3D 7, 8 and 9.
 */
#include <gtest/gtest.h>
#include "analysis/api_dump_index/call_describer_set.h"

namespace
{
    Capture::APIDumpLoader::DumpedAPICall make_call(const APIInterceptor::APIFunction& in_function)
    {
        Capture::APIDumpLoader::DumpedAPICall result;

        result.func = in_function;

        return result;
    }
}

TEST(CallDescribers, DrawsAndClearsAreContentInEveryApi)
{
    using Analysis::APIDumpIndex::CallClass;
    using Analysis::APIDumpIndex::CallDescriberSet;

    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV),
              CallClass::CONTENT);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_GL_GLDRAWARRAYS),
              CallClass::CONTENT);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_DRAWPRIMITIVE),
              CallClass::CONTENT);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_CLEAR),
              CallClass::CONTENT);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_DRAWPRIMITIVE),
              CallClass::CONTENT);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_UPDATETEXTURE),
              CallClass::CONTENT);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DTEXTURE8_UNLOCKRECT),
              CallClass::CONTENT);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE),
              CallClass::CONTENT);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT),
              CallClass::CONTENT);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DVERTEXBUFFER9_UNLOCK),
              CallClass::CONTENT);
}

TEST(CallDescribers, StateAndObjectCallsAreStateInEveryApi)
{
    using Analysis::APIDumpIndex::CallClass;
    using Analysis::APIDumpIndex::CallDescriberSet;

    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_GL_GLENABLE),
              CallClass::STATE);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_GL_GLTEXIMAGE2D),
              CallClass::STATE);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_SETRENDERSTATE),
              CallClass::STATE);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAW7_CREATESURFACE),
              CallClass::STATE);
    /* It copies the pixels, but it also creates the surface that later calls use: a dead frame must run it. */
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAW7_DUPLICATESURFACE),
              CallClass::STATE);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATETEXTURE),
              CallClass::STATE);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF),
              CallClass::STATE);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_GDI32_SWAPBUFFERS),
              CallClass::STATE);
}

TEST(CallDescribers, ACallOfADisplayListIsConditionalAndACallOfSeveralIsState)
{
    using Analysis::APIDumpIndex::CallClass;
    using Analysis::APIDumpIndex::CallDescriberSet;

    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_GL_GLCALLLIST),
              CallClass::CONDITIONAL);
    EXPECT_EQ(CallDescriberSet::get_function_class(APIInterceptor::APIFUNCTION_GL_GLCALLLISTS),
              CallClass::STATE);
}

TEST(CallDescribers, WhatADeadFrameOfASliceLeavesOutIsNotState)
{
    using Analysis::APIDumpIndex::CallClass;
    using Analysis::APIDumpIndex::CallDescriberSet;

    const APIInterceptor::APIFunction content_function_array[] =
    {
        APIInterceptor::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_CLEAR,
        APIInterceptor::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_DRAWINDEXEDPRIMITIVE,
        APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAWSURFACE7_BLT,
        APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAWSURFACE7_LOCK,
        APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_DRAWPRIMITIVE,
        APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DTEXTURE8_UNLOCKRECT,
        APIInterceptor::APIFUNCTION_GL_GLBEGIN,
        APIInterceptor::APIFUNCTION_GL_GLCALLLIST,
        APIInterceptor::APIFUNCTION_GL_GLCLEAR,
        APIInterceptor::APIFUNCTION_GL_GLCOPYTEXSUBIMAGE2D,
        APIInterceptor::APIFUNCTION_GL_GLDRAWARRAYS,
        APIInterceptor::APIFUNCTION_GL_GLDRAWELEMENTS,
        APIInterceptor::APIFUNCTION_GL_GLEND,
        APIInterceptor::APIFUNCTION_GL_GLREADPIXELS,
        APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV
    };

    /* The state and the objects stay: the frames after go on from them. The lists that glCallLists names in an array are not known without reading it. */
    const APIInterceptor::APIFunction state_function_array[] =
    {
        APIInterceptor::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_BEGINSCENE,
        APIInterceptor::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_SETRENDERSTATE,
        APIInterceptor::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_SETTEXTURE,
        APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAW7_CREATESURFACE,
        APIInterceptor::APIFUNCTION_D3D7_IDIRECTDRAWSURFACE7_FLIP,
        APIInterceptor::APIFUNCTION_GL_GLBINDTEXTURE,
        APIInterceptor::APIFUNCTION_GL_GLCALLLISTS,
        APIInterceptor::APIFUNCTION_GL_GLENABLE,
        APIInterceptor::APIFUNCTION_GL_GLENDLIST,
        APIInterceptor::APIFUNCTION_GL_GLLOADIDENTITY,
        APIInterceptor::APIFUNCTION_GL_GLNEWLIST,
        APIInterceptor::APIFUNCTION_GL_GLTEXIMAGE2D
    };

    for (const auto& function : content_function_array)
    {
        EXPECT_NE(CallDescriberSet::get_function_class(function),
                  CallClass::STATE) << static_cast<uint32_t>(function);
    }

    for (const auto& function : state_function_array)
    {
        EXPECT_EQ(CallDescriberSet::get_function_class(function),
                  CallClass::STATE) << static_cast<uint32_t>(function);
    }
}

TEST(CallDescribers, TheCallsOfAListThatIsBeingRecordedAreState)
{
    using Analysis::APIDumpIndex::CallClass;

    Analysis::APIDumpIndex::CallDescriberSet set;

    EXPECT_EQ(set.describe(make_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV) ),
              CallClass::CONTENT);
    EXPECT_EQ(set.describe(make_call(APIInterceptor::APIFUNCTION_GL_GLNEWLIST) ),
              CallClass::STATE);
    EXPECT_EQ(set.describe(make_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV) ),
              CallClass::STATE);
    EXPECT_EQ(set.describe(make_call(APIInterceptor::APIFUNCTION_GL_GLENDLIST) ),
              CallClass::STATE);
    EXPECT_EQ(set.describe(make_call(APIInterceptor::APIFUNCTION_GL_GLVERTEX3FV) ),
              CallClass::CONTENT);
}

TEST(CallDescribers, ARecordingOfOpenGLDoesNotChangeWhatTheOtherApisAre)
{
    using Analysis::APIDumpIndex::CallClass;

    Analysis::APIDumpIndex::CallDescriberSet set;

    set.describe(make_call(APIInterceptor::APIFUNCTION_GL_GLNEWLIST) );

    EXPECT_EQ(set.describe(make_call(APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_DRAWPRIMITIVE) ),
              CallClass::CONTENT);
}
