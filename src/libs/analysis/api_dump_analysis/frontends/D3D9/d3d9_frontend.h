/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The front end of the analysis for Direct3D 9: follows the state of the device and its objects, and reports what the calls mean to the model
 * builder. What it has in common with Direct3D 8 is in D3DFrontendBase; here are the methods whose arguments differ, and what only Direct3D 9 has:
 * declarations of vertices, samplers, a scissor rectangle, and more ways to copy between surfaces.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_D3D9_FRONTEND_H
#define APIDUMPANALYSIS_FRONTENDS_D3D9_FRONTEND_H

#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_pipeline_state.h"
#include "analysis/api_dump_analysis/frontends/shared/call_view.h"
#include "analysis/api_dump_analysis/frontends/shared/d3d_frontend_base.h"
#include "analysis/api_dump_analysis/model_builder.h"
#include <map>
#include <stddef.h>
#include <stdint.h>

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class D3D9Frontend : public D3DFrontendBase
            {
            public:
                /* The builder must outlive the front end. */
                explicit D3D9Frontend(Analysis::APIDumpAnalysis::ModelBuilder* in_builder_ptr);

                /* See D3D9PipelineState::set_shader_position_matrices. */
                void set_shader_position_matrices(const Analysis::APIDumpAnalysis::ShaderPositionMatrixMap& in_matrix_map);

            private:
                /* The functions that the base class requires from the front end. */
                bool                  classify_resolution_hazard  (const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                   Analysis::APIDumpAnalysis::ResolutionHazard* out_hazard_ptr)     const override;
                void                  forget_device_objects       ()                                                                      override;
                const char*           get_created_api_name_ptr    (const APIInterceptor::APIFunction&           in_function)        const override;
                DescribeFuncPtr       get_describe_func_ptr       (const APIInterceptor::APIFunction&           in_function)        const override;
                const char*           get_method_name_ptr         (const APIInterceptor::APIFunction&           in_function)        const override;
                uint32_t              get_n_arguments             (const APIInterceptor::APIFunction&           in_function)        const override;
                const char*           get_out_object_type_name_ptr(const APIInterceptor::APIFunction&           in_function,
                                                                   const uint32_t&                              in_n_argument)      const override;
                D3DPipelineStateBase& get_pipeline_state          ()                                                                      override;
                const char*           get_unsupported_reason_ptr  (const APIInterceptor::APIFunction&           in_function)        const override;
                bool                  handle_call                 (const CallView&                              in_view)                  override;
                bool                  is_left_out_by_design       (const APIInterceptor::APIFunction&           in_function)        const override;
                bool                  is_state_function           (const APIInterceptor::APIFunction&           in_function)        const override;
                void                  on_resource_created         (const CallView&                              in_view,
                                                                   const Analysis::APIDumpAnalysis::ResourceId& in_id)                    override;
                bool                  parse_swap_chain_parameters (const Capture::APIDumpLoader::DataChunk&     in_chunk,
                                                                   D3DResourceDescriber::SwapChainParameters*   out_parameters_ptr) const override;


                /* The resource of the object that the argument names; NONE if the argument is null. Returns false if the front end does not know the object. */
                bool find_bound_resource_id(const CallView&                        in_view,
                                            const size_t&                          in_n_argument,
                                            Analysis::APIDumpAnalysis::ResourceId* out_id_ptr) const;

                /* The part of the surface that a call writes: the rectangle, or all of the surface if the application gives none. */
                Analysis::APIDumpAnalysis::AccessRectangle get_written_rectangle(const CallView& in_view,
                                                                                 const size_t&   in_surface_argument,
                                                                                 const size_t&   in_rectangle_argument) const;

                void handle_clear                      (const CallView& in_view);
                void handle_color_fill                 (const CallView& in_view);
                void handle_create_vertex_declaration  (const CallView& in_view);
                void handle_draw_indexed_primitive     (const CallView& in_view);
                void handle_get_back_buffer            (const CallView& in_view);
                void handle_get_render_target          (const CallView& in_view);
                void handle_get_render_target_data     (const CallView& in_view);
                void handle_get_swap_chain_back_buffer (const CallView& in_view);
                void handle_set_depth_stencil_surface  (const CallView& in_view);
                void handle_set_fvf                    (const CallView& in_view);
                void handle_set_pixel_shader           (const CallView& in_view);
                void handle_set_render_target          (const CallView& in_view);
                void handle_set_sampler_state          (const CallView& in_view);
                void handle_set_scissor_rect           (const CallView& in_view);
                void handle_set_stream_source          (const CallView& in_view);
                void handle_set_stream_source_frequency(const CallView& in_view);
                void handle_set_vertex_declaration     (const CallView& in_view);
                void handle_set_vertex_shader          (const CallView& in_view);
                void handle_set_vertex_shader_constants(const CallView& in_view);
                void handle_stretch_rect               (const CallView& in_view);
                void handle_update_surface             (const CallView& in_view);

                /* Returns true if the scissor rectangle is in use and leaves out a part of the viewport. */
                bool is_viewport_cut_by_scissor();


                /* Reads the elements of a declaration. */
                static D3D9PipelineState::VertexDeclaration parse_vertex_declaration(const Capture::APIDumpLoader::DataChunk& in_elements);

                /* Reads a RECT that the argument points to. Returns a rectangle that is not known if there is none. */
                static Analysis::APIDumpAnalysis::AccessRectangle read_rectangle(const CallView& in_view,
                                                                                 const size_t&   in_n_argument);


                D3D9PipelineState                                         m_pipeline_state;
                std::map<Analysis::APIDumpAnalysis::ResourceId, uint32_t> m_sampler_mask_map;       /* by pixel shader: bit n is set if it reads sampler n */
                Analysis::APIDumpAnalysis::AccessRectangle                m_scissor_rectangle;      /* not known: the whole render target                 */
                std::map<uint64_t, D3D9PipelineState::VertexDeclaration>  m_vertex_declaration_map; /* by address                                         */
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D9_FRONTEND_H */
