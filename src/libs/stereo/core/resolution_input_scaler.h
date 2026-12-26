/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Finds out what the shaders of a draw to larger targets are given in place of the numbers that the application worked out from the size it knows, whatever the API is.
 */
#ifndef STEREO_CORE_RESOLUTION_INPUT_SCALER_H
#define STEREO_CORE_RESOLUTION_INPUT_SCALER_H

#include "analysis/recipe/shader_constant_table.h"
#include "analysis/recipe/types.h"
#include "stereo/core/types.h"
#include <map>
#include <stdint.h>
#include <utility>
#include <vector>

namespace Stereo
{
    namespace Core
    {
        /* A constant belongs to the device, not to a shader: the next draw can use the same one for something else. So the class remembers which constants of the device do not have the
         * value of the application, and gives that back when a draw comes that needs it.
         */
        class ResolutionInputScaler
        {
        public:
            typedef std::vector<Analysis::Recipe::ResolutionInput> InputVector;

            /* To be called when the constants of the device are new. */
            void clear();

            /* To be called for each call of the application that sets constants: the device has its values then. */
            void on_constants_set(const Analysis::Recipe::ShaderBinding& in_first_binding,
                                  const uint32_t&                        in_n_constants);

            /* What to write to the device before a draw, and nothing that it has already. The table has the values of the application. The lists are those of the shaders of the draw, and
             * nullptr if a shader has none. in_scale is how much larger the targets of the draw are: 1 for targets of the size that the application asked for.
             */
            void plan_draw(const Analysis::Recipe::ShaderConstantTable& in_constant_table,
                           const float&                                 in_scale,
                           const InputVector*                           in_pixel_input_vec_ptr,
                           const InputVector*                           in_vertex_input_vec_ptr,
                           std::vector<ShaderConstantWrite>*            out_write_vec_ptr);

            /* What to write to the device for it to have the values of the application only. */
            void plan_restoration(const Analysis::Recipe::ShaderConstantTable& in_constant_table,
                                  std::vector<ShaderConstantWrite>*            out_write_vec_ptr);

        private:
            /* By the kind and the index of a ShaderBinding. */
            typedef std::pair<Analysis::Recipe::ShaderBindingKind, uint32_t>              BindingKey;
            typedef std::map<BindingKey, Analysis::Recipe::ShaderConstantTable::Constant> ConstantMap;

            /* Adds what the constants of the list are at that scale. */
            static void add_scaled_constants(const Analysis::Recipe::ShaderConstantTable& in_constant_table,
                                             const float&                                 in_scale,
                                             const InputVector&                           in_input_vec,
                                             ConstantMap*                                 inout_constant_map_ptr);

            static Analysis::Recipe::ShaderBinding get_binding(const BindingKey&                      in_key);
            static BindingKey                      get_key    (const Analysis::Recipe::ShaderBinding& in_binding);

            ConstantMap m_changed_constant_map; /* what the device has where that is not the value of the application */
        };
    }
}

#endif /* STEREO_CORE_RESOLUTION_INPUT_SCALER_H */
