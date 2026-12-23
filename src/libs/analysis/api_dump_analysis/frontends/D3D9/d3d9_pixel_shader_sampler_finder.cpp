/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_pixel_shader_sampler_finder.h"

#include <string.h>

/* The numbers are those of d3d9types.h (D3DSHADER_INSTRUCTION_OPCODE_TYPE). */
constexpr uint32_t OPCODE_COMMENT      = 0xFFFE;
constexpr uint32_t OPCODE_DCL          = 31;
constexpr uint32_t OPCODE_DEF          = 81;
constexpr uint32_t OPCODE_END          = 0xFFFF;
constexpr uint32_t OPCODE_MASK         = 0xFFFF;
constexpr uint32_t OPCODE_TEX          = 66;
constexpr uint32_t OPCODE_TEXBEM       = 67;
constexpr uint32_t OPCODE_TEXBEML      = 68;
constexpr uint32_t OPCODE_TEXDP3TEX    = 83;
constexpr uint32_t OPCODE_TEXM3X2TEX   = 72;
constexpr uint32_t OPCODE_TEXM3X3SPEC  = 76;
constexpr uint32_t OPCODE_TEXM3X3TEX   = 74;
constexpr uint32_t OPCODE_TEXM3X3VSPEC = 77;
constexpr uint32_t OPCODE_TEXREG2AR    = 69;
constexpr uint32_t OPCODE_TEXREG2GB    = 70;
constexpr uint32_t OPCODE_TEXREG2RGB   = 82;

bool Analysis::APIDumpAnalysis::Frontends::D3D9PixelShaderSamplerFinder::find(const uint8_t* in_code_ptr,
                                                                              const size_t&  in_n_code_bytes,
                                                                              uint32_t*      out_sampler_mask_ptr)
{
    constexpr uint32_t COMMENT_LENGTH_MASK   = 0x7FFF;
    constexpr uint32_t COMMENT_LENGTH_SHIFT  = 16;
    constexpr uint32_t MAX_MAJOR_VERSION     = 3;
    constexpr uint32_t PIXEL_SHADER_TAG      = 0xFFFF;
    constexpr uint32_t REGISTER_NUMBER_MASK  = 0x7FF;
    constexpr uint32_t REGISTER_TYPE_SAMPLER = 10;

    const size_t          n_code_words  = in_n_code_bytes / sizeof(uint32_t);
    std::vector<uint32_t> code_word_vec   (n_code_words);
    bool                  is_at_end     = false;
    bool                  is_understood = false;
    uint32_t              major_version = 0;
    size_t                n_word        = 1;

    *out_sampler_mask_ptr = 0;

    if (n_code_words > 0)
    {
        ::memcpy(code_word_vec.data(),
                 in_code_ptr,
                 n_code_words * sizeof(uint32_t) );

        const uint32_t version_word = code_word_vec.at(0);

        major_version = (version_word >> 8) & 0xFF;
        is_understood = ( (version_word >> 16) == PIXEL_SHADER_TAG  &&
                          major_version        >= 1                 &&
                          major_version        <= MAX_MAJOR_VERSION);
    }

    while (is_understood                 &&
           is_at_end     == false        &&
           n_word        <  n_code_words)
    {
        const uint32_t instruction_word = code_word_vec.at(n_word);
        const uint32_t opcode           = instruction_word & OPCODE_MASK;

        if (opcode == OPCODE_END)
        {
            is_at_end = true;
        }
        else
        if (opcode == OPCODE_COMMENT)
        {
            n_word += 1 + ( (instruction_word >> COMMENT_LENGTH_SHIFT) & COMMENT_LENGTH_MASK);
        }
        else
        {
            const size_t n_operands      = get_n_operands(code_word_vec,
                                                          n_word,
                                                          major_version);
            bool         names_sampler   = false;
            size_t       n_register_word = 0;

            is_understood = (n_word + n_operands < n_code_words);

            if (major_version == 1)
            {
                n_register_word = n_word + 1;
                names_sampler   = is_texture_read(opcode);

                /* The register must be there. */
                if (names_sampler      &&
                    n_operands    == 0)
                {
                    is_understood = false;
                }
            }
            else
            if (opcode     == OPCODE_DCL &&
                n_operands == 2)
            {
                /* The type of a register is in two parts of the word. */
                n_register_word = n_word + 2;

                if (is_understood)
                {
                    const uint32_t register_word = code_word_vec.at(n_register_word);
                    const uint32_t register_type = ( (register_word >> 28) & 0x7) | ( (register_word >> 8) & 0x18);

                    names_sampler = (register_type == REGISTER_TYPE_SAMPLER);
                }
            }

            if (is_understood &&
                names_sampler)
            {
                const uint32_t n_sampler = code_word_vec.at(n_register_word) & REGISTER_NUMBER_MASK;

                if (n_sampler < N_SAMPLERS)
                {
                    *out_sampler_mask_ptr |= (1u << n_sampler);
                }
                else
                {
                    is_understood = false;
                }
            }

            n_word += 1 + n_operands;
        }
    }

    return (is_understood && is_at_end);
}

size_t Analysis::APIDumpAnalysis::Frontends::D3D9PixelShaderSamplerFinder::get_n_operands(const std::vector<uint32_t>& in_code_word_vec,
                                                                                          const size_t&                in_n_word,
                                                                                          const uint32_t&              in_major_version)
{
    constexpr uint32_t LENGTH_MASK    = 0xF;
    constexpr uint32_t LENGTH_SHIFT   = 24;
    constexpr size_t   N_DEF_OPERANDS = 5; /* a register and four numbers */
    constexpr uint32_t OPERAND_FLAG   = 0x80000000u;

    const uint32_t instruction_word = in_code_word_vec.at(in_n_word);
    size_t         result           = 0;

    if (in_major_version > 1)
    {
        result = (instruction_word >> LENGTH_SHIFT) & LENGTH_MASK;
    }
    else
    if ( (instruction_word & OPCODE_MASK) == OPCODE_DEF)
    {
        result = N_DEF_OPERANDS;
    }
    else
    {
        /* The versions 1.x do not give the length, but mark every operand. */
        bool is_operand = true;

        while (is_operand)
        {
            const size_t n_next_word = in_n_word + result + 1;

            is_operand = (n_next_word < in_code_word_vec.size() );

            if (is_operand)
            {
                is_operand = ( (in_code_word_vec.at(n_next_word) & OPERAND_FLAG) != 0);
            }

            if (is_operand)
            {
                ++result;
            }
        }
    }

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9PixelShaderSamplerFinder::is_texture_read(const uint32_t& in_opcode)
{
    bool result = false;

    switch (in_opcode)
    {
        case OPCODE_TEX:
        case OPCODE_TEXBEM:
        case OPCODE_TEXBEML:
        case OPCODE_TEXDP3TEX:
        case OPCODE_TEXM3X2TEX:
        case OPCODE_TEXM3X3SPEC:
        case OPCODE_TEXM3X3TEX:
        case OPCODE_TEXM3X3VSPEC:
        case OPCODE_TEXREG2AR:
        case OPCODE_TEXREG2GB:
        case OPCODE_TEXREG2RGB:
        {
            result = true;

            break;
        }

        /* The others compute, or only prepare a coordinate (texcoord, texkill, texm3x2pad, ...). */
        default:
        {
            break;
        }
    }

    return result;
}
