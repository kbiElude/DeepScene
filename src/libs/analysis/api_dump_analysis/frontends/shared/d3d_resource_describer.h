/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Describes a Direct3D 8 or 9 resource in the terms of the model, based on the call that creates it. The pool and the usage flags have no general
 * counterpart in the model, so they are stored unchanged in the api_flags of the description.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_D3D_RESOURCE_DESCRIBER_H
#define APIDUMPANALYSIS_FRONTENDS_D3D_RESOURCE_DESCRIBER_H

#include "analysis/api_dump_analysis/frontends/shared/call_view.h"
#include "analysis/api_dump_analysis/types.h"
#include "interception/hooks/common/d3d_types.h"
#include <stdint.h>

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class D3DResourceDescriber
            {
            public:
                /* What the images of a device are made from: the part of the presentation parameters that describes them. */
                struct SwapChainParameters
                {
                    Interception::Hooks::Common::D3DFORMAT           auto_depth_stencil_format = Interception::Hooks::Common::D3DFMT_UNKNOWN;
                    Interception::Hooks::Common::D3DFORMAT           back_buffer_format        = Interception::Hooks::Common::D3DFMT_UNKNOWN;
                    uint32_t                                         back_buffer_height        = 0;
                    uint32_t                                         back_buffer_width         = 0;
                    bool                                             enable_auto_depth_stencil = false;
                    Interception::Hooks::Common::D3DMULTISAMPLE_TYPE multi_sample_type         = Interception::Hooks::Common::D3DMULTISAMPLE_NONE;
                };

                static Analysis::APIDumpAnalysis::Format convert_format(const Interception::Hooks::Common::D3DFORMAT& in_format);

                /* The depth buffer that the device creates for itself, if the application requests one. */
                static Analysis::APIDumpAnalysis::ResourceDescription describe_auto_depth_stencil(const SwapChainParameters& in_parameters);

                static Analysis::APIDumpAnalysis::ResourceDescription describe_back_buffer(const SwapChainParameters& in_parameters);

                /* The describe_* functions below read the arguments of the corresponding CreateXxx methods, which are in the same places in both versions.
                 * CreateImageSurface is of Direct3D 8 only. CreateOffscreenPlainSurface is of Direct3D 9 only, and so are shaders that are objects.
                 */
                static Analysis::APIDumpAnalysis::ResourceDescription describe_cube_texture           (const CallView& in_view);
                static Analysis::APIDumpAnalysis::ResourceDescription describe_depth_stencil_surface  (const CallView& in_view);
                static Analysis::APIDumpAnalysis::ResourceDescription describe_image_surface          (const CallView& in_view);
                static Analysis::APIDumpAnalysis::ResourceDescription describe_index_buffer           (const CallView& in_view);
                static Analysis::APIDumpAnalysis::ResourceDescription describe_offscreen_plain_surface(const CallView& in_view);
                static Analysis::APIDumpAnalysis::ResourceDescription describe_pixel_shader           (const CallView& in_view);
                static Analysis::APIDumpAnalysis::ResourceDescription describe_render_target          (const CallView& in_view);
                static Analysis::APIDumpAnalysis::ResourceDescription describe_texture                (const CallView& in_view);
                static Analysis::APIDumpAnalysis::ResourceDescription describe_vertex_buffer          (const CallView& in_view);
                static Analysis::APIDumpAnalysis::ResourceDescription describe_vertex_shader          (const CallView& in_view);
                static Analysis::APIDumpAnalysis::ResourceDescription describe_volume_texture         (const CallView& in_view);

            private:
                /* Combines the pool and the usage flags into the single number that the description stores. */
                static uint64_t compute_api_flags(const Interception::Hooks::Common::D3DPOOL& in_pool,
                                                  const uint32_t&                             in_usage);

                static Analysis::APIDumpAnalysis::ResourceDescription describe_shader(const CallView&                               in_view,
                                                                                      const Analysis::APIDumpAnalysis::ShaderStage& in_stage);

                /* The part that all 2D surfaces have in common. */
                static Analysis::APIDumpAnalysis::ResourceDescription describe_surface(const uint32_t&                               in_width,
                                                                                       const uint32_t&                               in_height,
                                                                                       const Interception::Hooks::Common::D3DFORMAT& in_format,
                                                                                       const uint32_t&                               in_usage,
                                                                                       const Interception::Hooks::Common::D3DPOOL&   in_pool);

                static uint32_t get_n_samples(const Interception::Hooks::Common::D3DMULTISAMPLE_TYPE& in_type);
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_D3D_RESOURCE_DESCRIBER_H */
