/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_DRAW_SHIFT_BINDER_H
#define STEREO_D3D9_D3D9_DRAW_SHIFT_BINDER_H

#include "interception/hooks/D3D9/types.h"
#include "stereo/core/types.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include "stereo/D3D9/d3d9_eye_shift_constant_writer.h"
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace D3D9
    {
        /* Gives the device the shift of an eye before a draw, or no shift if the shaders that the device has now are not shifted (see D3D9EditedShaderTable). */
        class D3D9DrawShiftBinder
        {
        public:
            /* The table must outlive the binder. */
            explicit D3D9DrawShiftBinder(const D3D9EditedShaderTable& in_shader_table);

            /* To be called before each draw. The shift is that of a draw which is moved for the eye; the caller gives an empty one for a draw that it leaves alone. Returns
             * false, with the reason in the error, if the recipe does not say what the shaders do, or if the device refuses.
             */
            bool bind(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                      const Core::EyeShift&                        in_eye_shift,
                      const uint32_t&                              in_n_frame,
                      std::string*                                 out_error_ptr);

            /* Returns false, with the reason in the error, if the application has written the constant of the shift since the last draw. For a caller that does not see the
             * constants that the application writes (see D3D9EditedShaderTable::check_constant_write()): once a frame is enough to find out about such an application.
             */
            bool check_shift_is_kept(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                     const uint32_t&                              in_n_frame,
                                     std::string*                                 out_error_ptr) const;

            /* To be called when the device can have other shaders than at the last draw. */
            void on_shaders_changed();

            /* To be called when the device can have other shaders and constants: a reset or a new device, or a state block that was applied. */
            void on_state_replaced();

        private:
            /* Asks the device for its shaders (a state block can set them, too) and the table for what they do. */
            bool find_is_shifted(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                 const uint32_t&                              in_n_frame,
                                 std::string*                                 out_error_ptr);

            D3D9EyeShiftConstantWriter   m_constant_writer;
            bool                         m_is_known;   /* whether m_is_shifted is about the shaders that the device has now */
            bool                         m_is_shifted;
            const D3D9EditedShaderTable& m_shader_table;
        };
    }
}

#endif /* STEREO_D3D9_D3D9_DRAW_SHIFT_BINDER_H */
