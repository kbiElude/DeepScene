/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Keeps the float constants that an application has given to its shaders, whatever the API is: the adapter of the API reports each call that sets some.
 */
#ifndef RECIPE_SHADER_CONSTANT_TABLE_H
#define RECIPE_SHADER_CONSTANT_TABLE_H

#include "analysis/recipe/types.h"
#include <array>
#include <map>
#include <stdint.h>
#include <vector>

namespace Analysis
{
    namespace Recipe
    {
        class ShaderConstantTable
        {
        public:
            static constexpr uint32_t N_COMPONENTS = 4;

            typedef std::array<float, N_COMPONENTS> Constant;

            /* To be called when the constants of the device are new. */
            void clear();

            /* A constant that was never set is all zeros. */
            Constant get(const ShaderBinding& in_binding) const;

            float get_component(const ShaderConstantComponent& in_component) const;

            /* Copies constants that follow each other. out_data_ptr has room for N_COMPONENTS numbers for each. */
            void read(const ShaderBinding& in_first_binding,
                      const uint32_t&      in_n_constants,
                      float*               out_data_ptr) const;

            /* in_data_ptr has N_COMPONENTS numbers for each constant. */
            void set(const ShaderBinding& in_first_binding,
                     const uint32_t&      in_n_constants,
                     const float*         in_data_ptr);

        private:
            std::map<ShaderBindingKind, std::vector<Constant> > m_constant_vec_map;
        };
    }
}

#endif /* RECIPE_SHADER_CONSTANT_TABLE_H */
