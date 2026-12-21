/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "gl_texture_selection_binder.h"
#include "common/macros.h"
#include "gl_driver_functions.h"

void Stereo::ConverterDLL::GLTextureSelectionBinder::bind(const TextureSelection&     in_selection,
                                                          const bool&                 in_are_twins,
                                                          const uint32_t&             in_active_unit,
                                                          const GLExtensionFunctions& in_functions)
{
    constexpr uint32_t TEXTURE0   = 0x84C0;
    constexpr uint32_t TEXTURE_2D = 0x0DE1;

    if (in_selection.has_twin)
    {
        GLDriverFunctions::get().bind_texture_func_ptr(TEXTURE_2D,
                                                       (in_are_twins) ? in_selection.twin
                                                                      : in_selection.texture);
    }

    if (in_selection.other_unit_twin_vec.empty() == false)
    {
        AI_ASSERT_ALWAYS(in_functions.active_texture_func_ptr != nullptr,
                         "A program that binds textures to more than one unit has the function that changes the active unit");

        for (const auto& unit_twin : in_selection.other_unit_twin_vec)
        {
            in_functions.active_texture_func_ptr(TEXTURE0 + unit_twin.unit);

            GLDriverFunctions::get().bind_texture_func_ptr(TEXTURE_2D,
                                                           (in_are_twins) ? unit_twin.twin
                                                                          : unit_twin.texture);
        }

        in_functions.active_texture_func_ptr(TEXTURE0 + in_active_unit);
    }
}
