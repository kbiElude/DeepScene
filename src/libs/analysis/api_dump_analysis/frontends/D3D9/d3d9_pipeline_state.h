/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The state of the Direct3D 9 device that a draw depends on (see D3DPipelineStateBase). The layout of the vertices comes from a declaration or
 * from a format, whichever was set last, and the vertex shader is set by itself. Textures are read through samplers, whose states are kept
 * with the texture stage states.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_D3D9_PIPELINE_STATE_H
#define APIDUMPANALYSIS_FRONTENDS_D3D9_PIPELINE_STATE_H

#include "analysis/api_dump_analysis/frontends/shared/d3d_pipeline_state_base.h"
#include <stdint.h>

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class D3D9PipelineState : public D3DPipelineStateBase
            {
            public:
                D3D9PipelineState();

                /* The vertices have the format given by the FVF code. */
                void set_fvf(const uint32_t& in_fvf);

                /* Returns false and changes nothing for a sampler or a state that no device has. */
                bool set_sampler_state(const uint32_t& in_sampler,
                                       const uint32_t& in_state,
                                       const uint32_t& in_value);

                /* A declaration describes the vertices; the hash is that of its elements. */
                void set_vertex_declaration(const uint64_t& in_declaration_hash);

                /* The shader NONE leaves the vertices to the fixed-function pipeline. */
                void set_vertex_shader(const Analysis::APIDumpAnalysis::ResourceId& in_id);

            private:
                /* What only matters while blending, the alpha test, the depth test or the stencil test is on. */
                static bool get_feature_switch(const uint32_t&                    in_state,
                                               FixedFunctionState::FeatureSwitch* out_switch_ptr);

                static FixedFunctionState::Rules get_rules();

                static bool is_value_irrelevant_render_state       (const uint32_t& in_state);
                static bool is_value_irrelevant_texture_stage_state(const uint32_t& in_state);
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D9_PIPELINE_STATE_H */
