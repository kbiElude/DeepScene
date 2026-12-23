/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The state of a Direct3D 8 or 9 device that a draw depends on: buffers, textures, shaders (or the vertex format), render states, texture
 * stage states and lights. FixedFunctionState keeps the state of the fixed-function pipeline and defines how the state key is built.
 * A version gives the rules of its fixed-function state, and says how the vertex layout and the vertex shader are set.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_D3D_PIPELINE_STATE_BASE_H
#define APIDUMPANALYSIS_FRONTENDS_D3D_PIPELINE_STATE_BASE_H

#include "analysis/api_dump_analysis/frontends/shared/fixed_function_state.h"
#include "analysis/api_dump_analysis/frontends/shared/types.h"
#include "analysis/api_dump_analysis/types.h"
#include <map>
#include <stdint.h>
#include <vector>

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class D3DPipelineStateBase
            {
            public:
                virtual ~D3DPipelineStateBase()
                {
                    /* Stub */
                }

                /* Describes a draw using the current bindings. */
                Analysis::APIDumpAnalysis::DrawDescription describe_draw(const Analysis::APIDumpAnalysis::PrimitiveTopology& in_topology,
                                                                         const uint32_t&                                     in_vertex_count,
                                                                         const bool&                                         in_is_indexed);

                /* Describes a draw whose vertices (and indices) are in the application's memory, not in buffers. */
                Analysis::APIDumpAnalysis::DrawDescription describe_user_pointer_draw(const Analysis::APIDumpAnalysis::PrimitiveTopology& in_topology,
                                                                                      const uint32_t&                                     in_vertex_count,
                                                                                      const bool&                                         in_is_indexed,
                                                                                      const uint32_t&                                     in_stride);

                /* Where a declaration says that the position of a vertex is; returns false if none does, or if it is not a position in model space. */
                virtual bool get_declared_position(VertexPositionLocation* out_location_ptr) const;

                /* The state of the fixed-function pipeline. The front end updates it from the calls that set it. */
                FixedFunctionState& get_fixed_function_state();

                /* The FVF code of the vertices; 0 if a vertex shader is set or a declaration defines the vertex layout. */
                uint32_t get_fvf() const;

                Analysis::APIDumpAnalysis::ResourceId get_index_buffer_id() const;

                /* The vertex buffer of a stream, where the vertices start in it, and their stride; returns false if no buffer is bound to the stream. */
                bool get_stream_source(const uint32_t&                        in_stream,
                                       Analysis::APIDumpAnalysis::ResourceId* out_id_ptr,
                                       uint32_t*                              out_offset_ptr,
                                       uint32_t*                              out_stride_ptr) const;

                /* Restores the state a new device starts with. This is also the state after Reset. */
                virtual void reset();

                void set_index_buffer(const Analysis::APIDumpAnalysis::ResourceId& in_id);

                /* The shader NONE unbinds the pixel shader. */
                void set_pixel_shader(const Analysis::APIDumpAnalysis::ResourceId& in_id);

                /* The vertex buffer of a stream; an id of NONE unbinds the stream. Returns false and changes nothing for a stream that no device has.
                 * Accepting it would only make the state grow.
                 */
                bool set_stream_source(const uint32_t&                              in_stream,
                                       const Analysis::APIDumpAnalysis::ResourceId& in_id,
                                       const uint32_t&                              in_stride,
                                       const uint32_t&                              in_offset = 0);

            protected:
                explicit D3DPipelineStateBase(const FixedFunctionState::Rules& in_rules);

                /* Says how the vertices of the draw are moved (see VertexTransformSource). The base leaves that to the constants with a meaning. */
                virtual void describe_vertex_transform(Analysis::APIDumpAnalysis::DrawDescription* inout_draw_ptr) const;


                uint32_t                              m_fvf;                 /* 0 if a declaration describes the vertices */
                uint64_t                              m_vertex_layout_value; /* from the FVF code, or from the declaration of the vertices */
                Analysis::APIDumpAnalysis::ResourceId m_vertex_shader_id;

            private:
                struct StreamBinding
                {
                    Analysis::APIDumpAnalysis::ResourceId id     = Analysis::APIDumpAnalysis::ResourceId::NONE;
                    uint32_t                              offset = 0; /* in bytes. Not part of what tells draws apart: a buffer that is refilled has another one each time */
                    uint32_t                              stride = 0;
                };

                /* The shaders that are set, in pipeline stage order. */
                std::vector<Analysis::APIDumpAnalysis::ResourceId> get_shader_id_vec() const;


                FixedFunctionState                    m_fixed_function_state;
                Analysis::APIDumpAnalysis::ResourceId m_index_buffer_id;
                Analysis::APIDumpAnalysis::ResourceId m_pixel_shader_id;
                std::map<uint32_t, StreamBinding>     m_stream_binding_map;       /* by stream */
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D_PIPELINE_STATE_BASE_H */
