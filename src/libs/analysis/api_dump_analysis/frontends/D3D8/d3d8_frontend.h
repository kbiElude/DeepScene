/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The front end of Direct3D 8: follows the objects, the state of the device and the draws, and reports them to the model
 * builder. What it has in common with Direct3D 9 is in D3DFrontendBase; here are the methods whose arguments differ, and the shaders, which
 * Direct3D 8 names by handles.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_D3D8_FRONTEND_H
#define APIDUMPANALYSIS_FRONTENDS_D3D8_FRONTEND_H

#include "analysis/api_dump_analysis/frontends/D3D8/d3d8_pipeline_state.h"
#include "analysis/api_dump_analysis/frontends/shared/call_view.h"
#include "analysis/api_dump_analysis/frontends/shared/d3d_frontend_base.h"
#include "analysis/api_dump_analysis/model_builder.h"
#include <map>
#include <stdint.h>

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class D3D8Frontend : public D3DFrontendBase
            {
            public:
                /* The builder must outlive the front end. */
                explicit D3D8Frontend(Analysis::APIDumpAnalysis::ModelBuilder* in_builder_ptr);

                /* Returns true if the vertex shader value is an FVF code (the handle bit is not set) with XYZRHW positions. */
                static bool is_pre_transformed_vertex_shader(const uint32_t& in_vertex_shader);

            private:
                /* A vertex shader that was created: its resource, and a hash of its declaration, which describes the vertex layout. */
                struct VertexShader
                {
                    uint64_t                              declaration_hash = 0;
                    Analysis::APIDumpAnalysis::ResourceId id               = Analysis::APIDumpAnalysis::ResourceId::NONE;
                };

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
                bool                  parse_swap_chain_parameters (const Capture::APIDumpLoader::DataChunk&     in_chunk,
                                                                   D3DResourceDescriber::SwapChainParameters*   out_parameters_ptr) const override;


                void handle_copy_rects            (const CallView& in_view);
                void handle_create_pixel_shader   (const CallView& in_view);
                void handle_create_vertex_shader  (const CallView& in_view);
                void handle_delete_pixel_shader   (const CallView& in_view);
                void handle_delete_vertex_shader  (const CallView& in_view);
                void handle_draw_indexed_primitive(const CallView& in_view);
                void handle_get_back_buffer       (const CallView& in_view);
                void handle_get_render_target     (const CallView& in_view);
                void handle_set_indices           (const CallView& in_view);
                void handle_set_pixel_shader      (const CallView& in_view);
                void handle_set_render_target     (const CallView& in_view);
                void handle_set_stream_source     (const CallView& in_view);
                void handle_set_vertex_shader     (const CallView& in_view);


                uint32_t                                                  m_base_vertex_index; /* added to the indices that are set */
                D3D8PipelineState                                         m_pipeline_state;
                std::map<uint32_t, Analysis::APIDumpAnalysis::ResourceId> m_pixel_shader_map;  /* by handle */
                std::map<uint32_t, VertexShader>                          m_vertex_shader_map; /* by handle */
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D8_FRONTEND_H */
