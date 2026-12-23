/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/D3D8/d3d8_pipeline_state.h"

#include "interception/hooks/D3D8/types.h"

Analysis::APIDumpAnalysis::Frontends::D3D8PipelineState::D3D8PipelineState()
    :D3DPipelineStateBase(get_rules() )
{
    /* Stub */
}

Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::Rules Analysis::APIDumpAnalysis::Frontends::D3D8PipelineState::get_rules()
{
    constexpr uint32_t BLEND_DEFAULT       = 0; /* off */
    constexpr uint32_t DEPTH_DEFAULT       = 1; /* on  */
    constexpr uint32_t STENCIL_DEFAULT     = 0; /* off */

    /* The limits of a device. An index beyond them does not exist in Direct3D 8. */
    constexpr uint32_t N_MAX_LIGHTS        = 256;
    constexpr uint32_t N_MAX_RENDER_STATES = 256;
    constexpr uint32_t N_MAX_STAGE_STATES  = 32;
    constexpr uint32_t N_MAX_STAGES        = 8;

    FixedFunctionState::Rules result;

    result.blend_enable_default                            = BLEND_DEFAULT;
    result.blend_enable_state                              = Interception::Hooks::D3D8::D3DRS_ALPHABLENDENABLE;
    result.depth_enable_default                            = DEPTH_DEFAULT;
    result.depth_enable_state                              = Interception::Hooks::D3D8::D3DRS_ZENABLE;
    result.is_render_state_value_irrelevant_func_ptr       = &is_value_irrelevant_render_state;
    result.is_texture_stage_state_value_irrelevant_func_ptr = &is_value_irrelevant_texture_stage_state;
    result.n_max_lights                                    = N_MAX_LIGHTS;
    result.n_max_render_states                             = N_MAX_RENDER_STATES;
    result.n_max_stage_states                              = N_MAX_STAGE_STATES;
    result.n_max_stages                                    = N_MAX_STAGES;
    result.stencil_enable_default                          = STENCIL_DEFAULT;
    result.stencil_enable_state                            = Interception::Hooks::D3D8::D3DRS_STENCILENABLE;

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::D3D8PipelineState::is_value_irrelevant_render_state(const uint32_t& in_state)
{
    bool result = false;

    switch (in_state)
    {
        case Interception::Hooks::D3D8::D3DRS_ALPHAREF:
        case Interception::Hooks::D3D8::D3DRS_AMBIENT:
        case Interception::Hooks::D3D8::D3DRS_FOGCOLOR:
        case Interception::Hooks::D3D8::D3DRS_FOGDENSITY:
        case Interception::Hooks::D3D8::D3DRS_FOGEND:
        case Interception::Hooks::D3D8::D3DRS_FOGSTART:
        case Interception::Hooks::D3D8::D3DRS_LINEPATTERN:
        case Interception::Hooks::D3D8::D3DRS_POINTSCALE_A:
        case Interception::Hooks::D3D8::D3DRS_POINTSCALE_B:
        case Interception::Hooks::D3D8::D3DRS_POINTSCALE_C:
        case Interception::Hooks::D3D8::D3DRS_POINTSIZE:
        case Interception::Hooks::D3D8::D3DRS_POINTSIZE_MAX:
        case Interception::Hooks::D3D8::D3DRS_POINTSIZE_MIN:
        case Interception::Hooks::D3D8::D3DRS_STENCILMASK:
        case Interception::Hooks::D3D8::D3DRS_STENCILREF:
        case Interception::Hooks::D3D8::D3DRS_STENCILWRITEMASK:
        case Interception::Hooks::D3D8::D3DRS_TEXTUREFACTOR:
        case Interception::Hooks::D3D8::D3DRS_TWEENFACTOR:
        case Interception::Hooks::D3D8::D3DRS_ZBIAS:
        {
            result = true;

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::D3D8PipelineState::is_value_irrelevant_texture_stage_state(const uint32_t& in_state)
{
    bool result = false;

    switch (in_state)
    {
        case Interception::Hooks::D3D8::D3DTSS_BORDERCOLOR:
        case Interception::Hooks::D3D8::D3DTSS_BUMPENVLOFFSET:
        case Interception::Hooks::D3D8::D3DTSS_BUMPENVLSCALE:
        case Interception::Hooks::D3D8::D3DTSS_BUMPENVMAT00:
        case Interception::Hooks::D3D8::D3DTSS_BUMPENVMAT01:
        case Interception::Hooks::D3D8::D3DTSS_BUMPENVMAT10:
        case Interception::Hooks::D3D8::D3DTSS_BUMPENVMAT11:
        case Interception::Hooks::D3D8::D3DTSS_MIPMAPLODBIAS:
        {
            result = true;

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::D3D8PipelineState::set_vertex_shader(const uint32_t& in_fvf)
{
    m_vertex_layout_value = in_fvf;
    m_vertex_shader_id    = Analysis::APIDumpAnalysis::ResourceId::NONE;
}

void Analysis::APIDumpAnalysis::Frontends::D3D8PipelineState::set_vertex_shader(const Analysis::APIDumpAnalysis::ResourceId& in_id,
                                                                                const uint64_t&                              in_declaration_hash)
{
    m_vertex_layout_value = in_declaration_hash;
    m_vertex_shader_id    = in_id;
}
