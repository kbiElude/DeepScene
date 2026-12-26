/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Finds how far away a draw is whose shaders do not know it: a flat picture, such as a slice of a volume that the application simulates and puts over the scene. The recipe says
 * which constant of an earlier draw has the depth (see Analysis::Recipe::FlatDepth).
 */
#ifndef STEREO_CORE_FLAT_DRAW_DEPTH_FINDER_H
#define STEREO_CORE_FLAT_DRAW_DEPTH_FINDER_H

#include "analysis/recipe/shader_constant_table.h"
#include "analysis/recipe/types.h"
#include <map>
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace Core
    {
        class FlatDrawDepthFinder
        {
        public:
            /* Forgets the depths, not what the recipe says. */
            void clear();

            /* To be called for each draw, before it is made. Sets the depth, in the units of the camera, if the shader is one of a flat draw, which out_is_flat_ptr says. Returns
             * false, with the reason in the error, if the depth of a flat draw is not known.
             */
            bool on_draw(const Analysis::Recipe::EditedPixelShader&   in_pixel_shader,
                         const Analysis::Recipe::ShaderConstantTable& in_constant_table,
                         bool*                                        out_is_flat_ptr,
                         float*                                       out_depth_ptr,
                         std::string*                                 out_error_ptr);

            /* Forgets the depths, too. */
            void set_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set);

        private:
            /* Where the eyes have a draw: FlatDepth::spread times as far from the middle of the draws as the application has it. The spread is made smaller if the nearest draw would come
             * nearer than half of the way to the middle.
             */
            static float spread_depth(const Analysis::Recipe::FlatDepth&                     in_flat_depth,
                                      const Analysis::Recipe::ShaderConstantTable::Constant& in_depth_constant,
                                      const float&                                           in_depth);

            /* The depths that the draws of one pixel shader are given. */
            struct DepthSource
            {
                Analysis::Recipe::ShaderConstantTable::Constant depth_constant = {};
                Analysis::Recipe::FlatDepth                     flat_depth;
                bool                                            is_known       = false; /* whether the draw that has the constant was made */
                uint32_t                                        n_draws        = 0;     /* flat draws made since then                      */
            };

            std::map<uint64_t, DepthSource> m_source_map; /* by the hash of the pixel shader of the flat draws */
        };
    }
}

#endif /* STEREO_CORE_FLAT_DRAW_DEPTH_FINDER_H */
