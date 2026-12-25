/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_EYE_CALL_REPEATER_H
#define STEREO_D3D9_D3D9_EYE_CALL_REPEATER_H

#include "analysis/recipe/types.h"
#include "interception/hooks/D3D9/types.h"
#include "stereo/core/eye_content_tracker.h"
#include "stereo/core/eye_draw_planner.h"
#include "stereo/core/types.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include "stereo/D3D9/d3d9_eye_shift_constant_writer.h"
#include "stereo/D3D9/d3d9_right_copy_table.h"
#include <array>
#include <functional>
#include <stdint.h>
#include <string>
#include <vector>

namespace Stereo
{
    namespace D3D9
    {
        /* Makes each call of an application that writes to a render target or depth buffer (a draw, a clear, a copy) once or for each eye, as the pixel shader list of the recipe
         * says (see Analysis::Recipe::EditedPixelShader), and right away: the calls come in the order of the application. This is for an application that draws its scene into textures
         * and computes with pixel shaders in between, where a whole frame cannot be played for one eye and then for the other.
         *
         * The targets of the application are those of the left eye. The class makes the ones of the right eye, and binds them and the textures that belong to them for the calls that
         * it repeats. It leaves them bound until something else is needed, so the owner calls bind_left_copies() before the application asks the device what is bound.
         *
         * The class asks the device for its state only in on_device_reset(). The owner tells it what the application sets, after the call has succeeded. It does not follow state
         * blocks: the owner must refuse them.
         */
        class D3D9EyeCallRepeater
        {
        public:
            /* Makes the call of the application as it is, on the device as it is. Returns false, with the error where the owner of the class has it, if that fails. */
            typedef std::function<bool()> CallFunction;

            /* The table must outlive the class. */
            explicit D3D9EyeCallRepeater(const D3D9EditedShaderTable& in_shader_table);

            ~D3D9EyeCallRepeater();

            /* See Core::EyeDrawPlanner. */
            void begin_frame(const float& in_eye_separation,
                             const float& in_convergence_distance);

            /* Binds what the application has bound. */
            bool bind_left_copies(std::string* out_error_ptr);

            /* To be called before the application writes to a surface or a texture in a way that the class does not repeat, such as a lock. Returns false, with the reason in the error, if the
             * eyes have pictures of their own in it.
             */
            bool check_unrepeated_write(const void*  in_object_ptr,
                                        std::string* out_error_ptr) const;

            /* The texture of the depth buffer that the application has bound, with the depth that the left eye sees, and its size. nullptr if there is no depth buffer, or one that is not
             * a texture and so cannot be read. The caller gets no reference.
             */
            Interception::Hooks::D3D9::IDirect3DTexture9* find_depth_texture_ptr(Interception::Hooks::D3D9::D3DSURFACE_DESC* out_description_ptr) const;

            /* The surface that has the picture of an eye, for a surface of the application. The caller gets no reference. */
            Interception::Hooks::D3D9::IDirect3DSurface9* get_eye_surface_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr,
                                                                              const Analysis::Recipe::Eye&                  in_eye) const;

            /* The render targets and depth buffers that exist once for each eye. */
            uint32_t get_n_right_copies() const;

            /* Each of these makes a call of the application. in_call_func is called once or twice, for a copy once at most. The error is set unless in_call_func has failed. */
            bool make_clear(const CallFunction&                                    in_call_func,
                            const uint32_t&                                        in_n_rectangles,
                            const DWORD&                                           in_flags,
                            std::string*                                           out_error_ptr);
            bool make_copy (const CallFunction&                                    in_call_func,
                            Interception::Hooks::D3D9::IDirect3DSurface9*          in_source_ptr,
                            const RECT*                                            in_source_rectangle_ptr,
                            Interception::Hooks::D3D9::IDirect3DSurface9*          in_destination_ptr,
                            const RECT*                                            in_destination_rectangle_ptr,
                            const Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE& in_filter,
                            const uint32_t&                                        in_n_frame,
                            std::string*                                           out_error_ptr);
            bool make_draw (const CallFunction&                                    in_call_func,
                            const uint32_t&                                        in_n_frame,
                            std::string*                                           out_error_ptr);

            /* To be called after a device was created or reset, before anything is drawn. */
            bool on_device_reset(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                 std::string*                                 out_error_ptr);

            /* To be called for each surface and texture that the application creates: it can be at the address of one that is gone. */
            void on_surface_created(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr);
            void on_texture_created(Interception::Hooks::D3D9::IDirect3DTexture9* in_texture_ptr);

            /* What the application has set. */
            void on_constants_set     (const Analysis::Recipe::ShaderBinding&               in_first_binding,
                                       const uint32_t&                                      in_n_constants,
                                       const float*                                         in_data_ptr);
            bool on_depth_buffer_set  (Interception::Hooks::D3D9::IDirect3DSurface9*        in_surface_ptr,
                                       std::string*                                         out_error_ptr);
            void on_pixel_shader_set  (const void*                                          in_shader_ptr);
            void on_render_state_set  (const Interception::Hooks::D3D9::D3DRENDERSTATETYPE& in_state,
                                       const DWORD&                                         in_value);
            void on_render_target_set (const uint32_t&                                      in_n_target,
                                       Interception::Hooks::D3D9::IDirect3DSurface9*        in_surface_ptr);
            void on_scissor_set       (const RECT&                                          in_rectangle);
            void on_texture_set       (const uint32_t&                                      in_sampler,
                                       Interception::Hooks::D3D9::IDirect3DBaseTexture9*    in_texture_ptr);
            void on_vertex_shader_set (const void*                                          in_shader_ptr);
            void on_viewport_set      (const Interception::Hooks::D3D9::D3DVIEWPORT9&       in_viewport);

            /* Gives up everything that belongs to the device: to be called before the device is reset or released. */
            void release();

            /* The recipe that the shader table has, too. */
            void set_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set);

            /* Whether a draw of the scene was made since the function was called last. If so, gives the projection of the last one and the part of its targets that it was made in. */
            bool take_scene_draw(Analysis::APIDumpAnalysis::DrawProjection* out_projection_ptr,
                                 Core::PixelRect*                           out_picture_ptr);

        private:
            typedef D3D9RightCopyTable::Target Target;

            static constexpr uint32_t N_RENDER_TARGETS = 4;
            static constexpr uint32_t N_SAMPLERS       = 21; /* 16 of the pixel shader, that of the displacement map, 4 of the vertex shader */

            /* The render states that say what a draw writes, as the application has set them. */
            struct WriteState
            {
                std::array<DWORD, N_RENDER_TARGETS> color_mask_array        = {}; /* by render target */
                DWORD                               depth_function          = 0;
                DWORD                               is_alpha_blend_enabled  = FALSE;
                DWORD                               is_alpha_test_enabled   = FALSE;
                DWORD                               is_depth_test_enabled   = FALSE;
                DWORD                               is_depth_write_enabled  = FALSE;
                DWORD                               is_scissor_test_enabled = FALSE;
                DWORD                               is_stencil_enabled      = FALSE;
            };

            /* The render target at an index of the device, or its depth buffer. */
            struct TargetSlot
            {
                bool    is_right_bound = false;   /* the slot then holds a reference to the left copy, as the device would */
                Target* target_ptr     = nullptr;
            };

            struct TextureSlot
            {
                bool                                              is_right_bound = false;   /* as above */
                Target*                                           target_ptr     = nullptr; /* nullptr if the application does not draw to the texture */
                Interception::Hooks::D3D9::IDirect3DBaseTexture9* texture_ptr    = nullptr;
            };

            D3D9EyeCallRepeater           (const D3D9EyeCallRepeater&) = delete;
            D3D9EyeCallRepeater& operator=(const D3D9EyeCallRepeater&) = delete;

            /* The right copy where a target has one that is up to date, or none of them. */
            bool bind_depth_buffer  (const bool&  in_is_right_bound,
                                     std::string* out_error_ptr);
            bool bind_render_targets(const bool&  in_is_right_bound,
                                     std::string* out_error_ptr);
            bool bind_targets       (const bool&  in_is_right_bound,
                                     std::string* out_error_ptr);

            /* The right copies of the textures that a draw reads them of, or none. */
            bool bind_textures(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                               const bool&                          in_is_right_bound,
                               std::string*                         out_error_ptr);

            /* Copies what the plan asks for to the right copies. */
            bool copy_to_right(const Core::EyeWritePlan& in_plan,
                               const uint32_t&           in_n_frame,
                               std::string*              out_error_ptr);

            /* Makes the draw with what belongs to one eye. */
            bool draw_for_eye(const CallFunction&      in_call_func,
                              const Core::EyeDrawPlan& in_plan,
                              const bool&              in_has_pixel_shift,
                              const bool&              in_is_right_eye,
                              std::string*             out_error_ptr);

            /* Makes m_written_target_vec for a draw. */
            void find_written_targets(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                                      const bool&                          in_is_target_filled);

            /* The first render target and the depth buffer, as a recipe describes them. */
            Analysis::Recipe::DrawTarget get_draw_target() const;

            /* The place of a sampler of the device in m_texture_slot_array; N_SAMPLERS if there is no such sampler. */
            static uint32_t get_sampler_index(const uint32_t& in_sampler);

            /* The number of the sampler for the device. */
            static uint32_t get_sampler_number(const uint32_t& in_n_slot);

            Target* get_target_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr);

            /* Whether the shader that fills its targets leaves nothing of what this one held. */
            bool is_draw_replacing(const uint32_t& in_n_target) const;

            /* Whether a call that is limited by the viewport and the scissor rectangle reaches all of the target. */
            bool is_target_reached(const Target& in_target) const;

            /* Whether the texture of the target is bound to a sampler. */
            bool is_target_read(const Target& in_target) const;

            TargetSlot                                   m_depth_slot;
            Interception::Hooks::D3D9::IDirect3DDevice9* m_device_ptr;
            Core::EyeDrawPlanner                         m_draw_planner;
            D3D9EditedShaderTable::DrawTreatment         m_draw_treatment;
            bool                                         m_has_scene_draw;           /* for take_scene_draw()                                          */
            bool                                         m_is_treatment_known;       /* whether m_draw_treatment is about the shaders that are set now */
            D3D9EyeShiftConstantWriter                   m_pixel_constant_writer;
            const void*                                  m_pixel_shader_ptr;
            std::array<TargetSlot, N_RENDER_TARGETS>     m_render_target_slot_array;
            D3D9RightCopyTable                           m_right_copy_table;
            Analysis::APIDumpAnalysis::DrawProjection    m_scene_draw_projection;
            RECT                                         m_scissor_rectangle;
            const D3D9EditedShaderTable&                 m_shader_table;
            std::array<TextureSlot, N_SAMPLERS>          m_texture_slot_array;
            Core::EyeContentTracker                      m_tracker;                  /* knows a target by its left surface                             */
            D3D9EyeShiftConstantWriter                   m_vertex_constant_writer;
            const void*                                  m_vertex_shader_ptr;
            Interception::Hooks::D3D9::D3DVIEWPORT9      m_viewport;
            WriteState                                   m_write_state;
            std::vector<Core::WrittenTarget>             m_written_target_vec;       /* of the call that is made; a member to keep its memory          */
        };
    }
}

#endif /* STEREO_D3D9_D3D9_EYE_CALL_REPEATER_H */
