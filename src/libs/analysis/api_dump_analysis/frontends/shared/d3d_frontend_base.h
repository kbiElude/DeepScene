/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * What the front ends of Direct3D 8 and 9 have in common: the order in which a call is looked at, and the methods that have the same arguments in both
 * versions (see d3d_shared_calls.inl). The front end of a version says what its functions are, and follows the methods that are its own.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_D3D_FRONTEND_BASE_H
#define APIDUMPANALYSIS_FRONTENDS_D3D_FRONTEND_BASE_H

#include "analysis/api_dump_analysis/frontends/shared/call_view.h"
#include "analysis/api_dump_analysis/frontends/shared/d3d_geometry_tracker.h"
#include "analysis/api_dump_analysis/frontends/shared/d3d_pipeline_state_base.h"
#include "analysis/api_dump_analysis/frontends/shared/d3d_resource_describer.h"
#include "analysis/api_dump_analysis/frontends/shared/fixed_function_frontend_base.h"
#include "analysis/api_dump_analysis/frontends/shared/object_tracker.h"
#include "analysis/api_dump_analysis/model_builder.h"
#include "interception/hooks/common/d3d_types.h"
#include <memory>
#include <stddef.h>
#include <stdint.h>

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class D3DFrontendBase : public FixedFunctionFrontendBase
            {
            public:
                /* The number of vertices the primitives use. A list takes new vertices for every primitive. A strip or a fan takes one new vertex for every primitive after the first. */
                static uint32_t get_vertex_count(const Interception::Hooks::Common::D3DPRIMITIVETYPE& in_type,
                                                 const uint32_t&                                      in_n_primitives);

                void on_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                             const Capture::APIDumpLoader::Workload&      in_workload) override;

            protected:
                /* Describes the resource that a Create* method creates. */
                typedef Analysis::APIDumpAnalysis::ResourceDescription (*DescribeFuncPtr)(const CallView& in_view);

                /* A draw whose vertices are in buffers. */
                struct BufferDraw
                {
                    uint32_t                                      base_vertex_index = 0; /* added to the indices                                     */
                    uint32_t                                      first             = 0; /* the first index of an indexed draw, else the first vertex */
                    bool                                          is_indexed        = false;
                    uint32_t                                      n_primitives      = 0;
                    Interception::Hooks::Common::D3DPRIMITIVETYPE type              = Interception::Hooks::Common::D3DPT_TRIANGLELIST;
                };

                /* The builder must outlive the front end. */
                explicit D3DFrontendBase(Analysis::APIDumpAnalysis::ModelBuilder* in_builder_ptr);

                /* Binds the buffer to the stream, from the offset on. The place of the stride depends on the version. */
                void bind_stream_source(const CallView& in_view,
                                        const size_t&   in_stride_argument,
                                        const uint32_t& in_offset = 0);

                void handle_clear                    (const CallView& in_view);
                void handle_create_device            (const CallView& in_view);
                void handle_draw_indexed_primitive_up(const CallView& in_view);
                void handle_draw_primitive           (const CallView& in_view);
                void handle_draw_primitive_up        (const CallView& in_view);
                void handle_get_cube_map_surface     (const CallView& in_view);
                void handle_get_depth_stencil_surface(const CallView& in_view);
                void handle_get_surface_level        (const CallView& in_view);
                void handle_lock                     (const CallView& in_view);
                void handle_present                  (const CallView& in_view);
                void handle_reset                    (const CallView& in_view);
                void handle_set_indices              (const CallView& in_view);
                void handle_set_viewport             (const CallView& in_view);
                void handle_unlock_buffer            (const CallView& in_view);
                void handle_unlock_cube_texture      (const CallView& in_view);
                void handle_unlock_surface           (const CallView& in_view);
                void handle_unlock_texture           (const CallView& in_view);
                void handle_update_texture           (const CallView& in_view);

                /* Reports a clear. It is cut if something else than the viewport and the rectangles of the call keeps it from a part of the target. */
                void report_clear(const CallView& in_view,
                                  const bool&     in_is_cut);

                /* Reports a copy between the two objects that the arguments name. The rectangle is the part of the destination that is written, if it is known. */
                void report_copy(const CallView&                                   in_view,
                                 const size_t&                                     in_source_argument,
                                 const size_t&                                     in_destination_argument,
                                 const Analysis::APIDumpAnalysis::AccessRectangle& in_destination_rectangle = Analysis::APIDumpAnalysis::AccessRectangle() );

                /* Reports a draw that the call made. */
                void report_draw(const CallView&   in_view,
                                 const BufferDraw& in_draw);

                /* Follows the surface that the call returned through the argument, as the view. A null view is a surface of something that the front end does not know. */
                void track_surface(const CallView&                                in_view,
                                   const size_t&                                  in_surface_argument,
                                   const Analysis::APIDumpAnalysis::ResourceView* in_view_ptr);


                Analysis::APIDumpAnalysis::ResourceId   m_auto_depth_stencil_id; /* created by the device; NONE if none */
                Analysis::APIDumpAnalysis::ResourceView m_back_buffer_view;
                D3DGeometryTracker                      m_geometry_tracker;

            private:
                /* What a version says about its functions. */

                /* Returns true and sets the hazard if the call depends on the pixel size of the render target. */
                virtual bool classify_resolution_hazard(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                        Analysis::APIDumpAnalysis::ResolutionHazard* out_hazard_ptr) const = 0;

                /* A new device was created: drops the objects that belonged to the one before. */
                virtual void forget_device_objects() = 0;

                /* The type name of the object that a function outside of the interfaces returns (Direct3DCreate8); nullptr for all other functions. */
                virtual const char* get_created_api_name_ptr(const APIInterceptor::APIFunction& in_function) const = 0;

                /* Returns nullptr for methods that do not create a resource. */
                virtual DescribeFuncPtr get_describe_func_ptr(const APIInterceptor::APIFunction& in_function) const = 0;

                /* The name of a method without its interface; nullptr for a function that is not a method. */
                virtual const char* get_method_name_ptr(const APIInterceptor::APIFunction& in_function) const = 0;

                /* The number of arguments of the method itself; 0 for a function that is not a method. */
                virtual uint32_t get_n_arguments(const APIInterceptor::APIFunction& in_function) const = 0;

                /* The type name of the object that the method returns through the argument; nullptr if it returns none through it. */
                virtual const char* get_out_object_type_name_ptr(const APIInterceptor::APIFunction& in_function,
                                                                 const uint32_t&                    in_n_argument) const = 0;

                virtual D3DPipelineStateBase& get_pipeline_state() = 0;

                /* Why the analysis cannot go on after the function; nullptr if it can. */
                virtual const char* get_unsupported_reason_ptr(const APIInterceptor::APIFunction& in_function) const = 0;

                /* Follows the call. Returns false if the version does not follow the function. */
                virtual bool handle_call(const CallView& in_view) = 0;

                virtual bool is_left_out_by_design(const APIInterceptor::APIFunction& in_function) const = 0;

                /* Returns true for the methods that set the state of the device. */
                virtual bool is_state_function(const APIInterceptor::APIFunction& in_function) const = 0;

                /* The call created the resource. */
                virtual void on_resource_created(const CallView&                              in_view,
                                                 const Analysis::APIDumpAnalysis::ResourceId& in_id);

                /* Returns false if the bytes are not the presentation parameters of the version. */
                virtual bool parse_swap_chain_parameters(const Capture::APIDumpLoader::DataChunk&   in_chunk,
                                                         D3DResourceDescriber::SwapChainParameters* out_parameters_ptr) const = 0;


                /* The functions that the base class requires from the front end. */
                void                                        forget_resource         (const Analysis::APIDumpAnalysis::ResourceId& in_id)    override;
                FixedFunctionState&                         get_fixed_function_state()                                                      override;
                Analysis::APIDumpAnalysis::ConstantSemantic get_transform_semantic  (const uint32_t&                              in_state) const override;


                /* Creates the back buffer and the depth buffer of a device. The device initially renders to them. */
                void create_swap_chain_resources(const D3DResourceDescriber::SwapChainParameters& in_parameters);

                void handle_create_resource  (const CallView&        in_view,
                                              const DescribeFuncPtr& in_describe_func_ptr);
                void handle_draw_user_pointer(const CallView&        in_view,
                                              const bool&            in_is_indexed);
                void handle_unlock           (const CallView&        in_view,
                                              const uint32_t&        in_layer,
                                              const uint32_t&        in_mip_level);

                /* The presentation parameters after the call, in which the device has filled in what the application left unspecified (the size of the window).
                 * Returns false if they are missing or cannot be read.
                 */
                bool read_swap_chain_parameters(const CallView&                            in_view,
                                                const size_t&                              in_argument,
                                                D3DResourceDescriber::SwapChainParameters* out_parameters_ptr) const;

                /* Names the objects that the call created or returned, as the printer does. */
                void register_names(const CallView& in_view);

                /* Ends the process if the function may not be left out. */
                void report_unhandled_call(const CallView& in_view) const;

                /* A sample of the vertices of a draw; null if the front end cannot determine them. */
                std::shared_ptr<const Analysis::APIDumpAnalysis::GeometrySample> sample_geometry(const BufferDraw& in_draw,
                                                                                                 const uint32_t&   in_vertex_count);

                /* The same, for a draw from application memory (DrawPrimitiveUP, DrawIndexedPrimitiveUP). Its vertices and indices are stored with the call. */
                std::shared_ptr<const Analysis::APIDumpAnalysis::GeometrySample> sample_user_pointer_geometry(const CallView& in_view,
                                                                                                              const bool&     in_is_indexed,
                                                                                                              const uint32_t& in_vertex_count,
                                                                                                              const uint32_t& in_stride);


                static Analysis::APIDumpAnalysis::PrimitiveTopology get_primitive_topology(const Interception::Hooks::Common::D3DPRIMITIVETYPE& in_type);
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D_FRONTEND_BASE_H */
