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
#include "stereo/core/resolution_policy.h"
#include "stereo/core/target_size_tracker.h"
#include "stereo/core/types.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include "stereo/D3D9/d3d9_eye_shift_constant_writer.h"
#include "stereo/D3D9/d3d9_eye_target_table.h"
#include "stereo/D3D9/d3d9_eye_texture_binder.h"
#include "stereo/D3D9/d3d9_target_copy_slot.h"
#include "stereo/D3D9/d3d9_unwritten_depth_buffer.h"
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
         * it repeats. If the picture is enlarged (see set_resolution_policy()), it does the same with larger targets for the draws whose targets follow the picture. It leaves them bound
         * until something else is needed, so the owner calls bind_application_objects() before the application asks the device what is bound.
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

            /* Binds what the application has bound, with its viewport and scissor rectangle, and gives the shaders its constants. */
            bool bind_application_objects(std::string* out_error_ptr);

            /* To be called before the application reads the pixels of a surface or a texture. Returns false, with the reason in the error, if only a larger version of it has the picture. */
            bool check_unrepeated_read(const void*  in_object_ptr,
                                       std::string* out_error_ptr) const;

            /* To be called before the application writes to a surface or a texture in a way that the class does not repeat, such as a lock. Returns false, with the reason in the error, if the
             * eyes have pictures of their own in it, or a larger version of it has the picture.
             */
            bool check_unrepeated_write(const void*  in_object_ptr,
                                        std::string* out_error_ptr) const;

            /* The texture of the depth buffer that the application has bound, with the depth that the left eye sees, and its size: the version that the last draw of the scene was made with
             * (see take_scene_draw()). nullptr if there is no depth buffer, or one that is not a texture and so cannot be read. The caller gets no reference.
             *
             * If no draw of the scene has written depth in this pass, it is the depth of those that the recipe measures all the same, if there are any (see is_measured_depth_unwritten()).
             */
            Interception::Hooks::D3D9::IDirect3DTexture9* find_depth_texture_ptr(Interception::Hooks::D3D9::D3DSURFACE_DESC* out_description_ptr) const;

            /* The surface that has the picture of an eye, for a surface of the application. Its size is that of get_picture_mode(). The caller gets no reference. */
            Interception::Hooks::D3D9::IDirect3DSurface9* get_eye_surface_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr,
                                                                              const Analysis::Recipe::Eye&                  in_eye) const;

            /* The render targets and depth buffers that exist once for each eye. */
            uint32_t get_n_right_copies() const;

            /* Whether the larger version of a surface of the application has its picture (FOLLOWS_PICTURE). */
            Analysis::Recipe::ResolutionMode get_picture_mode(const void* in_surface_ptr) const;

            /* Whether find_depth_texture_ptr() gives the depth of draws that write none (see Analysis::Recipe::EditedShader::measures_unwritten_depth). */
            bool is_measured_depth_unwritten() const;

            /* Each of these makes a call of the application. in_call_func is called once for each eye and size that needs it, for a copy once at most. The error is set unless in_call_func
             * has failed.
             */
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

            /* How much larger than the application asks its picture is drawn. To be called before on_device_reset(). */
            void set_resolution_policy(const Core::ResolutionPolicy& in_policy);

            /* Whether a draw of the scene was made since the function was called last. If so, gives the projection of the last one and the part of its targets that it was made in. */
            bool take_scene_draw(Analysis::APIDumpAnalysis::DrawProjection* out_projection_ptr,
                                 Core::PixelRect*                           out_picture_ptr);

        private:
            typedef D3D9EyeTargetTable::Target Target;

            static constexpr uint32_t N_RENDER_TARGETS = 4;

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

            D3D9EyeCallRepeater           (const D3D9EyeCallRepeater&) = delete;
            D3D9EyeCallRepeater& operator=(const D3D9EyeCallRepeater&) = delete;

            /* Each of these binds the copies that a call for one eye and size writes to (see find_written_copy_id()). bind_targets() makes those that do not exist. */
            bool bind_depth_buffer  (const TargetCopyId& in_copy_id,
                                     std::string*        out_error_ptr);
            bool bind_render_targets(const TargetCopyId& in_copy_id,
                                     std::string*        out_error_ptr);
            bool bind_targets       (const TargetCopyId& in_copy_id,
                                     std::string*        out_error_ptr);

            /* Binds the copies that a draw for one eye and size reads. */
            bool bind_textures(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                               const TargetCopyId&                  in_copy_id,
                               std::string*                         out_error_ptr);

            /* Makes a clear with the targets of one size. */
            bool clear_for_eyes(const CallFunction&                     in_call_func,
                                const bool&                             in_is_made_twice,
                                const Analysis::Recipe::ResolutionMode& in_mode,
                                std::string*                            out_error_ptr);

            /* Brings the pictures that the plan names to the versions of the size, for each eye that has one of its own. */
            bool convert_targets(const Core::SizeWritePlan&              in_plan,
                                 const Analysis::Recipe::ResolutionMode& in_mode,
                                 const uint32_t&                         in_n_frame,
                                 std::string*                            out_error_ptr);

            /* Makes a copy of the application between the copies of one eye and size. The rectangles are those of the application. */
            bool copy_for_eye(Target*                                                in_source_ptr,
                              const RECT*                                            in_source_rectangle_ptr,
                              Target*                                                in_destination_ptr,
                              const RECT*                                            in_destination_rectangle_ptr,
                              const Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE& in_filter,
                              const TargetCopyId&                                    in_copy_id,
                              std::string*                                           out_error_ptr);

            /* Copies what the plan asks for to the right copies of the size. */
            bool copy_to_right(const Core::EyeWritePlan&               in_plan,
                               const Analysis::Recipe::ResolutionMode& in_mode,
                               const uint32_t&                         in_n_frame,
                               std::string*                            out_error_ptr);

            bool create_bound_copies(const TargetCopyId& in_copy_id,
                                     std::string*        out_error_ptr);

            /* Makes the draw with what belongs to one eye. */
            bool draw_for_eye(const CallFunction&      in_call_func,
                              const Core::EyeDrawPlan& in_plan,
                              const bool&              in_has_pixel_shift,
                              const TargetCopyId&      in_copy_id,
                              std::string*             out_error_ptr);

            /* The depth buffer is cleared or replaced, or the frame ends. */
            void end_depth_pass();

            /* in_object_ptr is a surface or a texture of the application. nullptr if it does not draw to it. */
            const Target* find_object_target_ptr(const void* in_object_ptr) const;

            /* The copy of a target that a call for one eye and size writes to: that of the left eye if the target holds one picture for both. */
            TargetCopyId find_written_copy_id(const Target&       in_target,
                                              const TargetCopyId& in_copy_id) const;

            /* Makes the lists of targets for a draw. */
            void find_written_targets(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                                      const bool&                          in_is_target_filled);

            /* The first render target and the depth buffer, as a recipe describes them. */
            Analysis::Recipe::DrawTarget get_draw_target() const;

            Target* get_target_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr);

            /* The size of the version of a target. */
            Core::PixelRect get_target_extent(const Target&                           in_target,
                                              const Analysis::Recipe::ResolutionMode& in_mode) const;

            /* The viewport of the application, for the first render target at that size. */
            Interception::Hooks::D3D9::D3DVIEWPORT9 get_viewport(const Analysis::Recipe::ResolutionMode& in_mode) const;

            /* Whether the shader that fills its targets leaves nothing of what this one held. */
            bool is_draw_replacing(const uint32_t& in_n_target) const;

            /* If not, there is one size, and m_size_tracker is not used. */
            bool is_picture_enlarged() const;

            /* Whether a call that is limited by the viewport and the scissor rectangle reaches all of the target. */
            bool is_target_reached(const Target& in_target) const;

            /* Makes the draw of the application, which writes no depth, for measuring it. To be called right after it was made for the left eye. */
            bool measure_unwritten_depth(const CallFunction& in_call_func,
                                         const TargetCopyId& in_copy_id,
                                         std::string*        out_error_ptr);

            /* Gives the device the viewport and the scissor rectangle of the application, for targets of that size. */
            bool set_draw_area(const Analysis::Recipe::ResolutionMode& in_mode,
                               std::string*                            out_error_ptr);

            bool write_constants(const std::vector<Core::ShaderConstantWrite>& in_write_vec,
                                 std::string*                                  out_error_ptr);

            /* The trackers know a target by the surface of the application. The lists are those of the call that is made, and members to keep their memory. */
            Core::EyeContentTracker                          m_content_tracker;
            D3D9TargetCopySlot                               m_depth_slot;
            Interception::Hooks::D3D9::IDirect3DDevice9*     m_device_ptr;
            Analysis::Recipe::ResolutionMode                 m_draw_area_mode;           /* the size that the viewport of the device is for                */
            Core::EyeDrawPlanner                             m_draw_planner;
            D3D9EditedShaderTable::DrawTreatment             m_draw_treatment;
            Core::HalfPixelCorrection                        m_half_pixel_correction;    /* for draws to larger targets, by the size of the back buffer    */
            bool                                             m_has_scene_depth;          /* whether a draw of the scene has written depth in this pass     */
            bool                                             m_has_scene_draw;           /* for take_scene_draw()                                          */
            bool                                             m_is_treatment_known;       /* whether m_draw_treatment is about the shaders that are set now */
            D3D9EyeShiftConstantWriter                       m_pixel_constant_writer;
            const void*                                      m_pixel_shader_ptr;
            std::array<D3D9TargetCopySlot, N_RENDER_TARGETS> m_render_target_slot_array;
            Analysis::Recipe::ResolutionMode                 m_scene_draw_mode;          /* of the last draw of the scene, as the next two                 */
            Analysis::APIDumpAnalysis::DrawProjection        m_scene_draw_projection;
            Interception::Hooks::D3D9::D3DVIEWPORT9          m_scene_draw_viewport = {};
            RECT                                             m_scissor_rectangle;
            const D3D9EditedShaderTable&                     m_shader_table;
            Core::TargetSizeTracker                          m_size_tracker;
            std::vector<Core::WrittenTarget>                 m_sized_target_vec;         /* m_written_target_vec for m_size_tracker                        */
            D3D9EyeTargetTable                               m_target_table;
            D3D9EyeTextureBinder                             m_texture_binder;
            D3D9UnwrittenDepthBuffer                         m_unwritten_depth_buffer;
            std::vector<const void*>                         m_unwritten_target_vec;     /* those that a draw only tests against                           */
            D3D9EyeShiftConstantWriter                       m_vertex_constant_writer;
            const void*                                      m_vertex_shader_ptr;
            Interception::Hooks::D3D9::D3DVIEWPORT9          m_viewport;
            WriteState                                       m_write_state;
            std::vector<Core::WrittenTarget>                 m_written_target_vec;
        };
    }
}

#endif /* STEREO_D3D9_D3D9_EYE_CALL_REPEATER_H */
