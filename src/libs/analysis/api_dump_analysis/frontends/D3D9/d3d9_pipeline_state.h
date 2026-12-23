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
#include "analysis/api_dump_analysis/frontends/shared/types.h"
#include "analysis/api_dump_analysis/types.h"
#include <array>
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
                /* A declaration of vertices. */
                struct VertexDeclaration
                {
                    uint64_t               elements_hash = 0;
                    bool                   has_position  = false; /* one that a sample can be taken of: three or four floats in model space */
                    VertexPositionLocation position;
                };

                D3D9PipelineState();

                bool get_declared_position(VertexPositionLocation* out_location_ptr) const override;

                /* Whether set_vertex_shader_constants() is of use: only if the matrix of some shader is known. */
                bool needs_vertex_shader_constants() const;

                void reset() override;

                /* The vertices have the format given by the FVF code. */
                void set_fvf(const uint32_t& in_fvf);

                /* Returns false and changes nothing for a sampler or a state that no device has. */
                bool set_sampler_state(const uint32_t& in_sampler,
                                       const uint32_t& in_state,
                                       const uint32_t& in_value);

                /* Where the shaders find the matrix for the position. Call it before the first shader is set. */
                void set_shader_position_matrices(const Analysis::APIDumpAnalysis::ShaderPositionMatrixMap& in_matrix_map);

                /* The declaration describes the vertices. */
                void set_vertex_declaration(const VertexDeclaration& in_declaration);

                /* The shader NONE leaves the vertices to the fixed-function pipeline. The hash is that of the code. */
                void set_vertex_shader(const Analysis::APIDumpAnalysis::ResourceId& in_id,
                                       const uint64_t&                              in_code_hash);

                /* Float constants of the vertex shaders, of four floats each. Returns false and changes nothing if the device does not have them all. */
                bool set_vertex_shader_constants(const uint32_t& in_first_constant,
                                                 const uint32_t& in_n_constants,
                                                 const uint8_t*  in_data_ptr);

            private:
                static constexpr uint32_t N_VERTEX_SHADER_CONSTANTS = 256;

                void describe_vertex_transform(Analysis::APIDumpAnalysis::DrawDescription* inout_draw_ptr) const override;

                /* What only matters while blending, the alpha test, the depth test or the stencil test is on. */
                static bool get_feature_switch(const uint32_t&                    in_state,
                                               FixedFunctionState::FeatureSwitch* out_switch_ptr);

                static FixedFunctionState::Rules get_rules();

                static bool is_value_irrelevant_render_state       (const uint32_t& in_state);
                static bool is_value_irrelevant_texture_stage_state(const uint32_t& in_state);

                Analysis::APIDumpAnalysis::ShaderPositionMatrixMap     m_position_matrix_map;
                const Analysis::APIDumpAnalysis::ShaderPositionMatrix* m_position_matrix_ptr;           /* of the shader that is set; nullptr if it is not known */
                VertexDeclaration                                      m_vertex_declaration;
                std::array<float, N_VERTEX_SHADER_CONSTANTS * 4>       m_vertex_shader_constant_f32vec;
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D9_PIPELINE_STATE_H */
