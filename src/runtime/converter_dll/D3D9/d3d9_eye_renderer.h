/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_EYE_RENDERER_H
#define STEREO_CONVERTERDLL_D3D9_EYE_RENDERER_H

#include "D3D9/d3d9_driver_functions.h"
#include "D3D9/d3d9_side_by_side_target.h"
#include "D3D9/d3d9_texture_twin_table.h"
#include "analysis/recipe/types.h"
#include "common/api_function_argument.h"
#include "common/types.h"
#include "i_live_draw_analyzer.h"
#include "interception/hooks/D3D9/types.h"
#include "stereo/D3D9/d3d9_draw_shift_binder.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include <functional>
#include <memory>
#include <stdint.h>
#include <string>
#include <vector>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Draws both eyes of a Direct3D 9 application side by side into one surface (see D3D9SideBySideTarget), which stands in for the back buffer. Every draw to the back buffer is made
         * twice, in the viewport of each eye, with the vertex shaders changed as the recipe says. The textures that the picture is copied to have a twin for the right eye. What the
         * application draws to other targets is drawn once.
         *
         * What a draw is, it asks the analyzer (see ILiveDrawAnalyzer). It ends the application on what it cannot follow.
         * Not thread-safe: the caller serializes the calls.
         */
        class D3D9EyeRenderer
        {
        public:
            /* Ends the application, and says why. */
            typedef std::function<void(const std::string& in_message)> FailFunc;

            struct Statistics
            {
                uint64_t n_failed_draws = 0; /* that the device refused                       */
                uint64_t n_scene_draws  = 0; /* made for each eye                             */
                uint64_t n_single_draws = 0; /* made once, to a target other than the picture */
                uint32_t n_twins        = 0; /* textures with a twin for the right eye        */
            };

            D3D9EyeRenderer(const Analysis::Recipe::Recipe& in_recipe,
                            const FailFunc&                 in_fail_func);

            Statistics get_statistics() const;

            /* Whether the renderer, or the analyzer, is to be given the calls of the function. */
            bool is_followed(const APIInterceptor::APIFunction& in_function) const;

            /* Whether the renderer is to be given the calls of the function after they are made, too. */
            static bool is_followed_after_the_call(const APIInterceptor::APIFunction& in_function);

            /* The call has been made. */
            void on_post(const APIInterceptor::APIFunction&         in_function,
                         const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                         const HRESULT&                             in_hresult);

            /* The call is about to be made. Returns false if the renderer has made it, so that it must not be made again. */
            bool on_pre(const APIInterceptor::APIFunction&         in_function,
                        const uint32_t&                            in_n_arguments,
                        const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            /* Reads the images of both eyes, side by side (see D3D9SideBySideTarget::read_pixels()). */
            bool read_eyes(uint32_t*             out_width_ptr,
                           uint32_t*             out_height_ptr,
                           std::vector<uint8_t>* out_pixel_u8_vec_ptr) const;

        private:
            /* What the application has set, in the pixels of its own back buffer. */
            struct ApplicationState
            {
                Interception::Hooks::D3D9::IDirect3DSurface9* depth_surface_ptr = nullptr;
                RECT                                          scissor_rect      = {};
                Interception::Hooks::D3D9::D3DVIEWPORT9       viewport          = {};
            };

            /* Gives the device the depth buffer that goes with its render target. */
            void bind_depth_buffer();

            /* Gives the device the viewport, the scissor rectangle and the textures of the eye. */
            void bind_eye(const Analysis::Recipe::Eye& in_eye);

            /* Gives the device the surface of both eyes in place of the back buffer, and the viewport that the application expects to have after that. */
            void bind_picture();

            void clear        (const APIInterceptor::APIFunctionArgument* in_arguments_ptr);
            void color_fill   (const APIInterceptor::APIFunctionArgument* in_arguments_ptr);
            void create_shader(const APIInterceptor::APIFunction&         in_function,
                               const APIInterceptor::APIFunctionArgument* in_arguments_ptr);
            void draw         (const APIInterceptor::APIFunction&         in_function,
                               const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            /* The part of the picture, as one eye has it, in the surface of both eyes. */
            RECT get_eye_rect(const RECT&                  in_rect,
                              const Analysis::Recipe::Eye& in_eye) const;

            /* Makes the draw of the application with the state that the device has. */
            HRESULT make_draw(const APIInterceptor::APIFunction&         in_function,
                              const APIInterceptor::APIFunctionArgument* in_arguments_ptr) const;

            /* The device is new, or was reset. */
            void on_device_ready(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr);

            /* Asks the device for the viewport and the scissor rectangle that the application has set. */
            void read_application_rects();

            void release_device_objects();

            void require(const bool&        in_is_ok,
                         const std::string& in_error) const;

            void set_depth_stencil_surface(const APIInterceptor::APIFunctionArgument* in_arguments_ptr);
            void set_render_target        (const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            /* Returns false if the application's own call is to be made. */
            bool stretch_rect(const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            /* The object that an argument holds. */
            template<typename Object>
            static Object* get_object_ptr(const APIInterceptor::APIFunctionArgument& in_argument);

            /* The rectangle that an argument holds, or the whole surface if there is none. */
            static RECT get_rect(const APIInterceptor::APIFunctionArgument&    in_argument,
                                 Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr);

            std::unique_ptr<ILiveDrawAnalyzer>           m_analyzer_ptr;    /* made with the device */
            ApplicationState                             m_application_state;
            Analysis::Recipe::Eye                        m_bound_eye;       /* whose viewport the device has */
            Interception::Hooks::D3D9::IDirect3DDevice9* m_device_ptr;
            FailFunc                                     m_fail_func;
            D3D9DriverFunctions                          m_functions;
            bool                                         m_is_picture_bound; /* the render target of the application is its back buffer */
            uint32_t                                     m_n_frame;
            const Analysis::Recipe::Recipe               m_recipe;
            Stereo::D3D9::D3D9EditedShaderTable          m_shader_table;
            D3D9SideBySideTarget                         m_side_by_side_target;
            Statistics                                   m_statistics;
            D3D9TextureTwinTable                         m_texture_twin_table;
            Stereo::D3D9::D3D9DrawShiftBinder            m_draw_shift_binder; /* declared after the table, which it reads */
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_EYE_RENDERER_H */
