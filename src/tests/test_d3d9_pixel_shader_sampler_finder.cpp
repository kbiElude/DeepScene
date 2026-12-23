/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Checks that the samplers of a pixel shader are found in its code. The shaders here are written for the tests.
 */
#include <gtest/gtest.h>
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_pixel_shader_sampler_finder.h"
#include <vector>

namespace
{
    typedef Analysis::APIDumpAnalysis::Frontends::D3D9PixelShaderSamplerFinder D3D9PixelShaderSamplerFinder;

    constexpr uint32_t END = 0x0000FFFF;

    bool find(const std::vector<uint32_t>& in_code_word_vec,
              uint32_t*                    out_mask_ptr)
    {
        const uint8_t* code_ptr     = reinterpret_cast<const uint8_t*>(in_code_word_vec.data() );
        const size_t   n_code_bytes = in_code_word_vec.size() * sizeof(uint32_t);

        return D3D9PixelShaderSamplerFinder::find(code_ptr,
                                                  n_code_bytes,
                                                  out_mask_ptr);
    }
}

TEST(D3D9PixelShaderSamplerFinder, AVersion1ShaderReadsTheStagesOfItsTextureInstructions)
{
    uint32_t   mask     = 0;
    const bool is_found = find({0xFFFF0101,
                                0x00000051, 0xA00F0000, 0x00000042, 0x00000042, 0x00000042, 0x00000042, /* def c0: numbers that look like tex */
                                0x00000042, 0xB00F0000,                                                 /* tex t0                             */
                                0x00000040, 0xB00F0001,                                                 /* texcoord t1                        */
                                0x00000042, 0xB00F0003,                                                 /* tex t3                             */
                                0x00000001, 0x800F0000, 0xB0E40000,                                     /* mov r0, t0                         */
                                END},
                               &mask);

    EXPECT_TRUE(is_found);
    EXPECT_EQ  (mask,
                0x9u);
}

TEST(D3D9PixelShaderSamplerFinder, AVersion2ShaderReadsTheSamplersThatItDeclares)
{
    uint32_t   mask     = 0;
    const bool is_found = find({0xFFFF0200,
                                0x0002FFFE, 0x0200001F, 0xA00F0801,             /* a comment that looks like a declaration */
                                0x0200001F, 0x80000000, 0xB0030000,             /* dcl t0.xy                               */
                                0x0200001F, 0x90000000, 0xA00F0802,             /* dcl_2d s2                               */
                                0x0200001F, 0x98000000, 0xA00F080F,             /* dcl_cube s15                            */
                                0x03000042, 0x800F0000, 0xB0E40000, 0xA0E40802, /* texld r0, t0, s2                        */
                                END},
                               &mask);

    EXPECT_TRUE(is_found);
    EXPECT_EQ  (mask,
                0x8004u);
}

TEST(D3D9PixelShaderSamplerFinder, WhatIsNotAWholePixelShaderIsRefused)
{
    uint32_t mask = 0;

    EXPECT_FALSE(find({},
                      &mask) );
    EXPECT_FALSE(find({0xFFFE0200, END},                    /* a vertex shader        */
                      &mask) );
    EXPECT_FALSE(find({0xFFFF0400, END},                    /* a version that is not  */
                      &mask) );
    EXPECT_FALSE(find({0xFFFF0200},                         /* no end                 */
                      &mask) );
    EXPECT_FALSE(find({0xFFFF0200, 0x0200001F, 0x90000000}, /* cut in an instruction  */
                      &mask) );
    EXPECT_FALSE(find({0xFFFF0200, 0x0010FFFE, END},        /* cut in a comment       */
                      &mask) );
    EXPECT_FALSE(find({0xFFFF0101, 0x00000042, END},        /* tex without a register */
                      &mask) );
}
