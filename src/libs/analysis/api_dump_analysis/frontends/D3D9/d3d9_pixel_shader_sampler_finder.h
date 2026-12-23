/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Finds the samplers that a pixel shader of Direct3D 9 reads, from its code. A texture stays bound until the application binds another one, so what is
 * bound does not say what a draw reads.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_D3D9_PIXEL_SHADER_SAMPLER_FINDER_H
#define APIDUMPANALYSIS_FRONTENDS_D3D9_PIXEL_SHADER_SAMPLER_FINDER_H

#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class D3D9PixelShaderSamplerFinder
            {
            public:
                static constexpr uint32_t N_SAMPLERS = 16;

                /* Sets bit n of the mask if the shader reads sampler n. Returns false if the code is not a pixel shader that can be followed to its end; the
                 * mask is not valid then.
                 */
                static bool find(const uint8_t* in_code_ptr,
                                 const size_t&  in_n_code_bytes,
                                 uint32_t*      out_sampler_mask_ptr);

            private:
                /* The number of words that belong to the instruction at the position, without the instruction itself. */
                static size_t get_n_operands(const std::vector<uint32_t>& in_code_word_vec,
                                             const size_t&                in_n_word,
                                             const uint32_t&              in_major_version);

                /* Whether an instruction of the versions 1.x reads the texture of the stage that its first register names. */
                static bool is_texture_read(const uint32_t& in_opcode);
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D9_PIXEL_SHADER_SAMPLER_FINDER_H */
