/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for D3D9EyeCallDispatcher: what kind of call each function is, and the calls that it refuses. What the repeater makes of the others, the tests of D3D9EyeCallRepeater say.
 */
#include <gtest/gtest.h>
#include "stereo/D3D9/d3d9_eye_call_dispatcher.h"
#include <map>

namespace
{
    /* Numbers are known; objects and memory are known only if the test gives them. */
    class FakeArguments : public Stereo::D3D9::ID3D9CallArguments
    {
    public:
        bool get_created_object(const size_t& in_n_argument,
                                void**        out_object_ptr_ptr,
                                std::string*  out_error_ptr) const override
        {
            return get_object(in_n_argument,
                              out_object_ptr_ptr,
                              out_error_ptr);
        }

        bool get_data(const size_t& in_n_argument,
                      const size_t& in_n_bytes,
                      const void**  out_data_ptr_ptr,
                      std::string*  out_error_ptr) const override
        {
            void*      object_ptr = nullptr;
            const bool result     = get_object(in_n_argument,
                                              &object_ptr,
                                               out_error_ptr);

            (void) in_n_bytes;

            *out_data_ptr_ptr = object_ptr;

            return result;
        }

        bool get_object(const size_t& in_n_argument,
                        void**        out_object_ptr_ptr,
                        std::string*  out_error_ptr) const override
        {
            const auto iterator = pointer_map.find(in_n_argument);
            const bool result   = (iterator != pointer_map.end() );

            if (result)
            {
                *out_object_ptr_ptr = iterator->second;
            }
            else
            {
                *out_error_ptr = "unknown";
            }

            return result;
        }

        uint32_t get_u32(const size_t& in_n_argument) const override
        {
            const auto iterator = number_map.find(in_n_argument);

            return (iterator != number_map.end() ) ? iterator->second
                                                   : 0;
        }

        std::map<size_t, uint32_t> number_map;
        std::map<size_t, void*>    pointer_map;
    };

    class D3D9EyeCallDispatcherTest : public ::testing::Test
    {
    protected:
        D3D9EyeCallDispatcherTest()
            :m_repeater  (m_table),
             m_dispatcher(m_table,
                         &m_repeater)
        {
            /* Stub */
        }

        FakeArguments                         m_arguments;
        std::string                           m_error;
        Stereo::D3D9::D3D9EditedShaderTable   m_table;
        Stereo::D3D9::D3D9EyeCallRepeater     m_repeater;   /* after the table, which it reads */
        Stereo::D3D9::D3D9EyeCallDispatcher   m_dispatcher; /* after both, which it uses       */
    };
}

TEST_F(D3D9EyeCallDispatcherTest, ConstantsThatAreNotKnownAreRefused)
{
    constexpr size_t COUNT_ARGUMENT          = 3;
    constexpr size_t DATA_ARGUMENT           = 4;
    constexpr size_t START_REGISTER_ARGUMENT = 1;

    /* The empty recipe keeps register 0 for itself. */
    m_arguments.number_map[COUNT_ARGUMENT]          = 1;
    m_arguments.number_map[START_REGISTER_ARGUMENT] = 1;

    EXPECT_FALSE(m_dispatcher.follow_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF, m_arguments, 0, &m_error) );
    EXPECT_EQ   (m_error, "unknown");

    m_arguments.pointer_map[DATA_ARGUMENT] = nullptr;

    EXPECT_FALSE(m_dispatcher.follow_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF, m_arguments, 0, &m_error) );
    EXPECT_NE   (m_error.find("not known"), std::string::npos) << m_error;
}

TEST_F(D3D9EyeCallDispatcherTest, EachFunctionHasItsKind)
{
    typedef Stereo::D3D9::EyeCallKind Kind;

    const auto get_kind_func = &Stereo::D3D9::D3D9EyeCallDispatcher::get_kind;

    EXPECT_EQ(get_kind_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATETEXTURE),    Kind::CREATION);
    EXPECT_EQ(get_kind_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGET),  Kind::PREPARED);
    EXPECT_EQ(get_kind_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_LOCKRECT),        Kind::PREPARED);

    for (const auto& function : {APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETPIXELSHADERCONSTANTF,
                                 APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGETDATA,
                                 APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETSCISSORRECT,
                                 APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF,
                                 APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVIEWPORT})
    {
        EXPECT_EQ(get_kind_func(function), Kind::PREPARED);
    }

    EXPECT_EQ(get_kind_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR),            Kind::REPEATED);
    EXPECT_EQ(get_kind_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVE),    Kind::REPEATED);
    EXPECT_EQ(get_kind_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT),      Kind::REPEATED);
    EXPECT_EQ(get_kind_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETTEXTURE),       Kind::SETTING);
    EXPECT_EQ(get_kind_func(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSTREAMSOURCE),  Kind::UNRELATED);
}

TEST_F(D3D9EyeCallDispatcherTest, StateBlocksAreRefused)
{
    EXPECT_FALSE(m_dispatcher.prepare_call(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATESTATEBLOCK, m_arguments, &m_error) );
    EXPECT_NE   (m_error.find("state blocks"), std::string::npos) << m_error;
}
