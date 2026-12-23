/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The state of the Direct3D 8 device that a draw depends on (see D3DPipelineStateBase). SetVertexShader sets either the format of the vertices
 * or a shader, which brings the declaration of its vertices with it.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_D3D8_PIPELINE_STATE_H
#define APIDUMPANALYSIS_FRONTENDS_D3D8_PIPELINE_STATE_H

#include "analysis/api_dump_analysis/frontends/shared/d3d_pipeline_state_base.h"
#include <stdint.h>

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class D3D8PipelineState : public D3DPipelineStateBase
            {
            public:
                D3D8PipelineState();

                /* The vertices have the format given by the FVF code, and the fixed-function pipeline processes them. */
                void set_vertex_shader(const uint32_t& in_fvf);

                /* A vertex shader. Its declaration defines the vertex layout. */
                void set_vertex_shader(const Analysis::APIDumpAnalysis::ResourceId& in_id,
                                       const uint64_t&                              in_declaration_hash);

            private:
                static FixedFunctionState::Rules get_rules();

                static bool is_value_irrelevant_render_state       (const uint32_t& in_state);
                static bool is_value_irrelevant_texture_stage_state(const uint32_t& in_state);
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D8_PIPELINE_STATE_H */
