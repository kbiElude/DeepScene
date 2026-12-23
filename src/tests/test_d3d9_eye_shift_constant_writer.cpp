/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for D3D9EyeShiftConstantWriter: what it writes, and when it writes again. A function that keeps what it is given stands for the device.
 */
#include <gtest/gtest.h>
#include "stereo/D3D9/d3d9_eye_shift_constant_writer.h"
#include <vector>

namespace
{
    constexpr uint32_t SHIFT_REGISTER = 255;

    struct ConstantWrite
    {
        uint32_t           n_registers    = 0;
        uint32_t           start_register = 0;
        std::vector<float> value_vec;
    };

    std::vector<ConstantWrite> g_write_vec;
    HRESULT                    g_hresult = 0;

    HRESULT __stdcall keep_write(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                 UINT                                         in_start_register,
                                 const float*                                 in_data_ptr,
                                 UINT                                         in_n_registers)
    {
        (void) in_device_ptr;

        ConstantWrite write;

        write.n_registers    = in_n_registers;
        write.start_register = in_start_register;
        write.value_vec.assign(in_data_ptr,
                               in_data_ptr + in_n_registers * 4);

        g_write_vec.push_back(write);

        return g_hresult;
    }

    class D3D9EyeShiftConstantWriterTest : public ::testing::Test
    {
    protected:
        D3D9EyeShiftConstantWriterTest()
        {
            g_hresult = 0;

            g_write_vec.clear();
        }

        bool write(const float& in_x_offset,
                   const float& in_x_offset_per_w)
        {
            Stereo::Core::EyeShift eye_shift;

            eye_shift.x_offset       = in_x_offset;
            eye_shift.x_offset_per_w = in_x_offset_per_w;

            return m_writer.write(&keep_write,
                                  nullptr,
                                  SHIFT_REGISTER,
                                  eye_shift,
                                  m_correction,
                                  &m_error);
        }

        Stereo::Core::HalfPixelCorrection        m_correction;
        std::string                              m_error;
        Stereo::D3D9::D3D9EyeShiftConstantWriter m_writer;
    };
}

TEST_F(D3D9EyeShiftConstantWriterTest, TheShiftIsInTheFirstTwoNumbersOfTheRegister)
{
    ASSERT_TRUE(write(0.25f, -0.5f) );
    ASSERT_EQ  (g_write_vec.size(), 1u);

    EXPECT_EQ(g_write_vec.at(0).n_registers,    1u);
    EXPECT_EQ(g_write_vec.at(0).start_register, SHIFT_REGISTER);
    EXPECT_EQ(g_write_vec.at(0).value_vec,      (std::vector<float>{0.25f, -0.5f, 0.0f, 0.0f}) );
}

TEST_F(D3D9EyeShiftConstantWriterTest, TheCorrectionOfTheHalfPixelsIsInTheOtherTwo)
{
    ASSERT_TRUE(write(0.25f, -0.5f) );

    m_correction.x = -0.125f;
    m_correction.y = -0.0625f;

    ASSERT_TRUE(write(0.25f, -0.5f) );
    ASSERT_TRUE(write(0.25f, -0.5f) );
    ASSERT_EQ  (g_write_vec.size(), 2u);
    EXPECT_EQ  (g_write_vec.at(1).value_vec, (std::vector<float>{0.25f, -0.5f, -0.125f, -0.0625f}) );
}

TEST_F(D3D9EyeShiftConstantWriterTest, OnlyAChangeIsWritten)
{
    EXPECT_TRUE(write(0.0f,  0.0f) ); /* what the constant has at first is not known */
    EXPECT_TRUE(write(0.0f,  0.0f) );
    EXPECT_EQ  (g_write_vec.size(), 1u);

    EXPECT_TRUE(write(0.25f, 0.0f) );
    EXPECT_TRUE(write(0.25f, 0.5f) );
    EXPECT_TRUE(write(0.25f, 0.5f) );
    EXPECT_EQ  (g_write_vec.size(), 3u);
}

TEST_F(D3D9EyeShiftConstantWriterTest, WhatWasForgottenIsWrittenAgain)
{
    EXPECT_TRUE(write(0.25f, 0.5f) );

    m_writer.forget();

    EXPECT_TRUE(write(0.25f, 0.5f) );
    EXPECT_EQ  (g_write_vec.size(), 2u);
}

TEST_F(D3D9EyeShiftConstantWriterTest, ARefusalIsAnErrorAndIsTriedAgain)
{
    g_hresult = static_cast<HRESULT>(0x8876086Cu);

    EXPECT_FALSE(write(0.25f, 0.5f) );
    EXPECT_NE   (m_error.find("c255"), std::string::npos) << m_error;

    g_hresult = 0;

    EXPECT_TRUE(write(0.25f, 0.5f) );
    EXPECT_EQ  (g_write_vec.size(), 2u);
}
