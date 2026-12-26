/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_EYE_RENDERER_BASE_H
#define STEREO_CONVERTERDLL_D3D9_EYE_RENDERER_BASE_H

#include "analysis/recipe/types.h"
#include "D3D9/d3d9_driver_functions.h"
#include "D3D9/d3d9_scene_depth_reader.h"
#include "D3D9/d3d9_side_by_side_target.h"
#include "D3D9/i_d3d9_eye_renderer.h"
#include "resolution_mode_finder.h"
#include "stereo/core/types.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include <functional>
#include <string>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* What the renderers of Direct3D 9 have in common: the device, the surface with the images of both eyes, the changed shaders, and what is measured for placing the eyes. */
        class D3D9EyeRendererBase : public ID3D9EyeRenderer
        {
        public:
            /* Ends the application, and says why. */
            typedef std::function<void(const std::string& in_message)> FailFunc;

            Interception::Hooks::D3D9::IDirect3DDevice9*  get_device_ptr         () const override;
            Interception::Hooks::D3D9::IDirect3DSurface9* get_picture_surface_ptr() const override;
            const PicturePlacement&                       get_placement          () const override;
            EyeRendererStatistics                         get_statistics         () const override;

            void on_post(const APIInterceptor::APIFunction&         in_function,
                         const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                         const HRESULT&                             in_hresult) override;

            bool read_eyes(uint32_t*             out_width_ptr,
                           uint32_t*             out_height_ptr,
                           std::vector<uint8_t>* out_pixel_u8_vec_ptr) const override;

            void set_target_eye_size(const uint32_t& in_width,
                                     const uint32_t& in_height) override;

            EyeFrameReport take_frame_report() override;

        protected:
            D3D9EyeRendererBase(const Analysis::Recipe::Recipe& in_recipe,
                                const FailFunc&                 in_fail_func,
                                const Core::LogFunc&            in_log_func);

            /* The application is about to make a device. Ends it if that is the second one, or if the recipe is not one for shaders. */
            void check_new_device() const;

            /* The application calls SetFVF(). Ends it if its vertices are in pixels while the picture is enlarged. */
            void check_vertex_format(const uint32_t&                            in_n_arguments,
                                     const APIInterceptor::APIFunctionArgument* in_arguments_ptr) const;

            /* Counts a draw of the application. */
            void count_draw(const bool& in_is_made_for_each_eye);

            /* Makes the shader that the application asks for, changed as the recipe says. */
            void create_shader(const APIInterceptor::APIFunction&         in_function,
                               const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            /* The frame ends, after its last pass. */
            void end_measuring_frame();

            /* The depth buffer is about to be cleared or replaced, or the frame ends. The texture is that of the depth buffer, nullptr if there is none. in_is_depth_unwritten: see
             * Core::DepthRange::is_depth_unwritten.
             */
            void end_measuring_pass(Interception::Hooks::D3D9::IDirect3DTexture9* in_depth_texture_ptr,
                                    const uint32_t&                               in_texture_width,
                                    const uint32_t&                               in_texture_height,
                                    const bool&                                   in_is_depth_unwritten);

            /* A draw of the scene has the projection. in_picture is the part of the depth buffer that the left eye has it in. */
            void follow_scene_camera(const Analysis::APIDumpAnalysis::DrawProjection& in_projection,
                                     const Core::PixelRect&                           in_picture);

            /* Identifies the scene of the frame that ended last. */
            virtual uint64_t get_scene_key() const = 0;

            /* Makes a clear, a copy or a draw of the application with the state that the device has. */
            HRESULT make_call(const APIInterceptor::APIFunction&         in_function,
                              const APIInterceptor::APIFunctionArgument* in_arguments_ptr) const;

            /* A call that on_pre() has let through was made, and has succeeded. Not called for one that makes or resets the device. */
            virtual void on_call_made(const APIInterceptor::APIFunction&         in_function,
                                      const APIInterceptor::APIFunctionArgument* in_arguments_ptr) = 0;

            /* The device is new, or was reset, and has a surface for both eyes. */
            virtual void on_device_ready() = 0;

            /* Ends the application if the condition is not met. */
            void require(const bool&        in_is_ok,
                         const std::string& in_error) const;

            /* Ends the application if it does something that would show that its picture is enlarged, or that does not get larger with it. */
            void require_unaffected_by_change(const Analysis::APIDumpAnalysis::ResolutionHazard& in_hazard) const;

            /* The object that an argument holds. */
            template<typename Object>
            static Object* get_object_ptr(const APIInterceptor::APIFunctionArgument& in_argument)
            {
                return static_cast<Object*>(const_cast<void*>(in_argument.get_ptr() ) );
            }

            Interception::Hooks::D3D9::IDirect3DDevice9* m_device_ptr;
            FailFunc                                     m_fail_func;
            D3D9DriverFunctions                          m_functions;
            Core::LogFunc                                m_log_func;
            ResolutionModeFinder                         m_mode_finder;
            uint32_t                                     m_n_frame;
            PicturePlacement                             m_placement;
            const Analysis::Recipe::Recipe               m_recipe;
            D3D9SceneDepthReader                         m_scene_depth_reader;
            Stereo::D3D9::D3D9EditedShaderTable          m_shader_table;
            D3D9SideBySideTarget                         m_side_by_side_target;
            EyeRendererStatistics                        m_statistics;

        private:
            /* Makes the surface for both eyes. The device is new, or was reset. */
            void make_picture_surface(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr);

            /* Decides how large the picture is made, for the back buffer that the device has. */
            void plan_placement();

            uint32_t m_target_height;
            uint32_t m_target_width;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_EYE_RENDERER_BASE_H */
