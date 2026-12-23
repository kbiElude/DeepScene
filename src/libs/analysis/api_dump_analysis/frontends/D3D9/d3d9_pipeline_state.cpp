/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_pipeline_state.h"

#include "interception/hooks/D3D9/types.h"

/* Sampler states are kept as texture stage states with these numbers added. A stage has fewer states than that. */
constexpr uint32_t FIRST_SAMPLER_STATE  = 64;
constexpr uint32_t N_MAX_SAMPLER_STATES = 32;

constexpr uint32_t ALPHA_TEST_DEFAULT        = 0; /* off */
constexpr uint32_t BLEND_DEFAULT             = 0; /* off */
constexpr uint32_t DEPTH_DEFAULT             = 1; /* on  */
constexpr uint32_t SEPARATE_ALPHA_DEFAULT    = 0; /* off */
constexpr uint32_t STENCIL_DEFAULT           = 0; /* off */
constexpr uint32_t TWO_SIDED_STENCIL_DEFAULT = 0; /* off */

Analysis::APIDumpAnalysis::Frontends::D3D9PipelineState::D3D9PipelineState()
    :D3DPipelineStateBase(get_rules() )
{
    /* Stub */
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9PipelineState::get_feature_switch(const uint32_t&                    in_state,
                                                                                 FixedFunctionState::FeatureSwitch* out_switch_ptr)
{
    bool result = true;

    switch (in_state)
    {
        case Interception::Hooks::D3D9::D3DRS_ALPHAFUNC:
        case Interception::Hooks::D3D9::D3DRS_ALPHAREF:
        {
            out_switch_ptr->default_value = ALPHA_TEST_DEFAULT;
            out_switch_ptr->state         = Interception::Hooks::D3D9::D3DRS_ALPHATESTENABLE;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_BLENDFACTOR:
        case Interception::Hooks::D3D9::D3DRS_BLENDOP:
        case Interception::Hooks::D3D9::D3DRS_DESTBLEND:
        case Interception::Hooks::D3D9::D3DRS_SEPARATEALPHABLENDENABLE:
        case Interception::Hooks::D3D9::D3DRS_SRCBLEND:
        {
            out_switch_ptr->default_value = BLEND_DEFAULT;
            out_switch_ptr->state         = Interception::Hooks::D3D9::D3DRS_ALPHABLENDENABLE;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_BLENDOPALPHA:
        case Interception::Hooks::D3D9::D3DRS_DESTBLENDALPHA:
        case Interception::Hooks::D3D9::D3DRS_SRCBLENDALPHA:
        {
            out_switch_ptr->default_value = SEPARATE_ALPHA_DEFAULT;
            out_switch_ptr->state         = Interception::Hooks::D3D9::D3DRS_SEPARATEALPHABLENDENABLE;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_CCW_STENCILFAIL:
        case Interception::Hooks::D3D9::D3DRS_CCW_STENCILFUNC:
        case Interception::Hooks::D3D9::D3DRS_CCW_STENCILPASS:
        case Interception::Hooks::D3D9::D3DRS_CCW_STENCILZFAIL:
        {
            out_switch_ptr->default_value = TWO_SIDED_STENCIL_DEFAULT;
            out_switch_ptr->state         = Interception::Hooks::D3D9::D3DRS_TWOSIDEDSTENCILMODE;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_STENCILFAIL:
        case Interception::Hooks::D3D9::D3DRS_STENCILFUNC:
        case Interception::Hooks::D3D9::D3DRS_STENCILMASK:
        case Interception::Hooks::D3D9::D3DRS_STENCILPASS:
        case Interception::Hooks::D3D9::D3DRS_STENCILREF:
        case Interception::Hooks::D3D9::D3DRS_STENCILWRITEMASK:
        case Interception::Hooks::D3D9::D3DRS_STENCILZFAIL:
        case Interception::Hooks::D3D9::D3DRS_TWOSIDEDSTENCILMODE:
        {
            out_switch_ptr->default_value = STENCIL_DEFAULT;
            out_switch_ptr->state         = Interception::Hooks::D3D9::D3DRS_STENCILENABLE;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_ZFUNC:
        case Interception::Hooks::D3D9::D3DRS_ZWRITEENABLE:
        {
            out_switch_ptr->default_value = DEPTH_DEFAULT;
            out_switch_ptr->state         = Interception::Hooks::D3D9::D3DRS_ZENABLE;

            break;
        }

        default:
        {
            result = false;

            break;
        }
    }

    return result;
}

Analysis::APIDumpAnalysis::Frontends::FixedFunctionState::Rules Analysis::APIDumpAnalysis::Frontends::D3D9PipelineState::get_rules()
{
    /* The limits of a device. An index beyond them does not exist in Direct3D 9. The last samplers are the four of the vertex shaders, from 257 on. */
    constexpr uint32_t N_MAX_LIGHTS        = 256;
    constexpr uint32_t N_MAX_RENDER_STATES = 256;
    constexpr uint32_t N_MAX_STAGES        = 261;

    FixedFunctionState::Rules result;

    result.blend_enable_default                             = BLEND_DEFAULT;
    result.blend_enable_state                               = Interception::Hooks::D3D9::D3DRS_ALPHABLENDENABLE;
    result.depth_enable_default                             = DEPTH_DEFAULT;
    result.depth_enable_state                               = Interception::Hooks::D3D9::D3DRS_ZENABLE;
    result.first_sampler_state                              = FIRST_SAMPLER_STATE;
    result.get_feature_switch_func_ptr                      = &get_feature_switch;
    result.is_render_state_value_irrelevant_func_ptr        = &is_value_irrelevant_render_state;
    result.is_texture_stage_state_value_irrelevant_func_ptr = &is_value_irrelevant_texture_stage_state;
    result.n_max_lights                                     = N_MAX_LIGHTS;
    result.n_max_render_states                              = N_MAX_RENDER_STATES;
    result.n_max_stage_states                               = FIRST_SAMPLER_STATE + N_MAX_SAMPLER_STATES;
    result.n_max_stages                                     = N_MAX_STAGES;
    result.stencil_enable_default                           = STENCIL_DEFAULT;
    result.stencil_enable_state                             = Interception::Hooks::D3D9::D3DRS_STENCILENABLE;

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9PipelineState::is_value_irrelevant_render_state(const uint32_t& in_state)
{
    bool result = false;

    switch (in_state)
    {
        #define D3D_IRRELEVANT_RENDER_STATE(state) case Interception::Hooks::D3D9::state:
        #include "analysis/api_dump_analysis/frontends/shared/d3d_shared_states.inl"
        case Interception::Hooks::D3D9::D3DRS_BLENDFACTOR:
        case Interception::Hooks::D3D9::D3DRS_DEPTHBIAS:
        case Interception::Hooks::D3D9::D3DRS_SLOPESCALEDEPTHBIAS:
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

bool Analysis::APIDumpAnalysis::Frontends::D3D9PipelineState::is_value_irrelevant_texture_stage_state(const uint32_t& in_state)
{
    bool result = false;

    switch (in_state)
    {
        #define D3D_IRRELEVANT_TEXTURE_STAGE_STATE(state) case Interception::Hooks::D3D9::state:
        #include "analysis/api_dump_analysis/frontends/shared/d3d_shared_states.inl"
        case FIRST_SAMPLER_STATE + Interception::Hooks::D3D9::D3DSAMP_BORDERCOLOR:
        case FIRST_SAMPLER_STATE + Interception::Hooks::D3D9::D3DSAMP_MIPMAPLODBIAS:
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

void Analysis::APIDumpAnalysis::Frontends::D3D9PipelineState::set_fvf(const uint32_t& in_fvf)
{
    m_fvf                 = in_fvf;
    m_vertex_layout_value = in_fvf;
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9PipelineState::set_sampler_state(const uint32_t& in_sampler,
                                                                                const uint32_t& in_state,
                                                                                const uint32_t& in_value)
{
    bool result = false;

    if (in_state < N_MAX_SAMPLER_STATES)
    {
        result = get_fixed_function_state().set_texture_stage_state(in_sampler,
                                                                    FIRST_SAMPLER_STATE + in_state,
                                                                    in_value);
    }

    return result;
}

void Analysis::APIDumpAnalysis::Frontends::D3D9PipelineState::set_vertex_declaration(const uint64_t& in_declaration_hash)
{
    m_fvf                 = 0;
    m_vertex_layout_value = in_declaration_hash;
}

void Analysis::APIDumpAnalysis::Frontends::D3D9PipelineState::set_vertex_shader(const Analysis::APIDumpAnalysis::ResourceId& in_id)
{
    m_vertex_shader_id = in_id;
}
