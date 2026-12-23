/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_EYE_RENDERER_H
#define STEREO_CONVERTERDLL_D3D9_EYE_RENDERER_H

#include "D3D9/d3d9_driver_functions.h"
#include "D3D9/d3d9_eye_texture_table.h"
#include "D3D9/d3d9_scene_depth_reader.h"
#include "D3D9/d3d9_side_by_side_target.h"
#include "analysis/recipe/types.h"
#include "common/api_function_argument.h"
#include "common/types.h"
#include "i_live_draw_analyzer.h"
#include "interception/hooks/D3D9/types.h"
#include "picture_placement.h"
#include "resolution_mode_finder.h"
#include "stereo/core/types.h"
#include "stereo/D3D9/d3d9_draw_shift_binder.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include <array>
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
         * twice, in the viewport of each eye, with the vertex shaders changed as the recipe says. The textures that the picture is copied to exist once for each eye. What the
         * application draws to other targets is drawn once.
         *
         * For a target size that is larger than what the application asks for, the picture is enlarged (see PicturePlacement), if the recipe says what is to become of the things that the
         * application gives in pixels (see ResolutionModeFinder). All of what is enlarged is the renderer's own, so the application finds everything at the size that it knows.
         *
         * What a draw is, it asks the analyzer (see ILiveDrawAnalyzer). It ends the application on what it cannot follow.
         * Not thread-safe: the caller serializes the calls.
         */
        class D3D9EyeRenderer
        {
        public:
            /* Ends the application, and says why. */
            typedef std::function<void(const std::string& in_message)> FailFunc;

            /* What there is to know about the last frame, for placing the eyes (see set_eye_placement()). */
            struct FrameReport
            {
                Stereo::Core::DepthRange depth_range;
                bool                     has_depth          = false;
                float                    projection_x_scale = 0.0f;  /* of the camera that the depth was measured with */
                uint64_t                 scene_key          = 0;     /* see ILiveDrawAnalyzer::get_scene_key()         */
            };

            struct Statistics
            {
                uint32_t n_eye_textures = 0; /* textures that exist once for each eye         */
                uint64_t n_failed_draws = 0; /* that the device refused                       */
                uint64_t n_scene_draws  = 0; /* made for each eye                             */
                uint64_t n_single_draws = 0; /* made once, to a target other than the picture */
            };

            D3D9EyeRenderer(const Analysis::Recipe::Recipe& in_recipe,
                            const FailFunc&                 in_fail_func,
                            const Core::LogFunc&            in_log_func);

            /* The frames that the depth of a report lags behind its scene. */
            static uint32_t get_depth_lag();

            /* nullptr until the application has made its device. */
            Interception::Hooks::D3D9::IDirect3DDevice9* get_device_ptr() const;

            /* Where the picture is in the image of an eye, and how much larger. Unchanged until the application has made its device. */
            const PicturePlacement& get_placement() const;

            /* The surface with the images of both eyes, side by side. It holds the finished frame when the call that presents it is made. The caller must not release it. nullptr if there
             * is no device.
             */
            Interception::Hooks::D3D9::IDirect3DSurface9* get_picture_surface_ptr() const;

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

            /* Places the eyes for the frame that begins: how far they are apart, and at which distance they converge, in the units of the application. To be called between two frames, because
             * all draws of a frame must be shifted alike: many of them have to meet the depth of an earlier one exactly.
             */
            void set_eye_placement(const float& in_eye_separation,
                                   const float& in_convergence_distance);

            /* The size of the images that the eyes are shown (0: the size that the application asks for). To be called before the application makes its device. */
            void set_target_eye_size(const uint32_t& in_width,
                                     const uint32_t& in_height);

            /* The report about the frame that ended last. To be called once for each frame, after on_pre() was given the call that presents it. */
            FrameReport take_frame_report();

        private:
            /* What the application has set, in the pixels of its own back buffer. */
            struct ApplicationState
            {
                Interception::Hooks::D3D9::IDirect3DSurface9* depth_surface_ptr = nullptr;
                RECT                                          scissor_rect      = {};
                Interception::Hooks::D3D9::D3DVIEWPORT9       viewport          = {};
            };

            /* The cameras of the frames, as their draws have them. */
            struct CameraState
            {
                std::vector<Analysis::APIDumpAnalysis::DrawProjection> draw_projection_vec;         /* of the frame being made               */
                float                                                  last_x_scale        = 0.0f; /* of the frame that ended last; 0: none */
                float                                                  second_last_x_scale = 0.0f; /* of the frame before that              */
            };

            /* What the image of the left eye has in place of the viewport and the scissor rectangle of the application. */
            struct PlacedState
            {
                Core::HalfPixelCorrection               half_pixel_correction;
                RECT                                    scissor_rect = {};
                Interception::Hooks::D3D9::D3DVIEWPORT9 viewport     = {};
            };

            /* Gives the device the depth buffer that goes with its render target. */
            void bind_depth_buffer();

            /* Gives the device the viewport, the scissor rectangle and the textures of the eye. */
            void bind_eye(const Analysis::Recipe::Eye& in_eye);

            /* Gives the device the surface of both eyes in place of the back buffer, and the viewport that the application expects to have after that. */
            void bind_picture();

            /* Gives the device the viewport and the scissor rectangle of the left eye for those that the application has set. */
            void bind_placed_state();

            void clear     (const APIInterceptor::APIFunctionArgument* in_arguments_ptr);
            void color_fill(const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            void create_shader(const APIInterceptor::APIFunction&         in_function,
                               const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            void draw(const APIInterceptor::APIFunction&         in_function,
                      const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            /* The application presents its frame. */
            void end_frame();

            /* The depth buffer of the application is about to be cleared or replaced, or the frame ends. */
            void end_pass();

            /* What the recipe says about a part of the picture. Ends the application if it says nothing. */
            Analysis::Recipe::ResolutionMode find_area_mode(const Core::PixelRect& in_area) const;

            /* How much larger the texture that the surface belongs to is made. Ends the application if the recipe does not say. */
            Core::ResolutionPolicy find_texture_policy(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr) const;

            /* The part of the image of an eye in the surface of both eyes. */
            RECT get_eye_rect(const RECT&                  in_rect,
                              const Analysis::Recipe::Eye& in_eye) const;

            /* The part of the picture that the viewport of the application is. */
            Core::PixelRect get_viewport_area() const;

            /* Makes the draw of the application with the state that the device has. */
            HRESULT make_draw(const APIInterceptor::APIFunction&         in_function,
                              const APIInterceptor::APIFunctionArgument* in_arguments_ptr) const;

            /* The device is new, or was reset. */
            void on_device_ready(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr);

            /* A rectangle that is copied from or to, in the picture or in what the eyes have in place of a texture (nullptr: neither is enlarged). */
            RECT place_copy_rect(const RECT&                             in_rect,
                                 const bool&                             in_is_picture,
                                 const D3D9EyeTextureTable::EyeSurfaces* in_eye_surfaces_ptr) const;

            /* A rectangle in an area of the picture. Its edges are placed, so that rectangles which touch still do. */
            RECT place_edges(const RECT&                             in_rect,
                             const Analysis::Recipe::ResolutionMode& in_mode) const;

            /* Decides how large the picture is made, for the back buffer that the device has. */
            void plan_placement();

            /* Finds out the camera of the draw that is about to be made. */
            void read_camera(const Analysis::Recipe::DrawClass& in_draw_class);

            void release_device_objects();

            void require(const bool&        in_is_ok,
                         const std::string& in_error) const;

            /* Ends the application if it does something that would show that its picture is enlarged, or that does not get larger with it. */
            void require_unaffected_by_change(const Analysis::APIDumpAnalysis::ResolutionHazard& in_hazard) const;

            void set_depth_stencil_surface(const APIInterceptor::APIFunctionArgument* in_arguments_ptr);
            void set_render_target        (const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            /* Returns false if the application's own call is to be made. */
            bool stretch_rect(const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            /* The filter for a copy that the application makes with in_filter: one that the converter stretches, but the application does not, is smoothed. */
            static Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE choose_copy_filter(const Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE& in_filter,
                                                                                      const RECT&                                           in_source_rect,
                                                                                      const RECT&                                           in_destination_rect,
                                                                                      const RECT&                                           in_placed_source_rect,
                                                                                      const RECT&                                           in_placed_destination_rect);

            /* The object that an argument holds. */
            template<typename Object>
            static Object* get_object_ptr(const APIInterceptor::APIFunctionArgument& in_argument);

            /* Conversions between the rectangle of the API and that of the converter. */
            static Core::PixelRect get_pixel_rect(const RECT&            in_rect);
            static RECT            get_rect      (const Core::PixelRect& in_rect);

            /* The rectangle that an argument holds, or the whole surface if there is none. */
            static RECT get_rect(const APIInterceptor::APIFunctionArgument&    in_argument,
                                 Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr);

            std::unique_ptr<ILiveDrawAnalyzer>           m_analyzer_ptr;    /* made with the device */
            ApplicationState                             m_application_state;
            Analysis::Recipe::Eye                        m_bound_eye;       /* whose viewport the device has */
            CameraState                                  m_camera_state;
            Interception::Hooks::D3D9::IDirect3DDevice9* m_device_ptr;
            std::array<Core::EyeShift, 2>                m_eye_shift_array; /* of the left and of the right eye, for the frame being made */
            D3D9EyeTextureTable                          m_eye_texture_table;
            FailFunc                                     m_fail_func;
            D3D9DriverFunctions                          m_functions;
            bool                                         m_is_picture_bound; /* the render target of the application is its back buffer */
            Core::LogFunc                                m_log_func;
            ResolutionModeFinder                         m_mode_finder;
            uint32_t                                     m_n_frame;
            PlacedState                                  m_placed_state;
            PicturePlacement                             m_placement;
            const Analysis::Recipe::Recipe               m_recipe;
            D3D9SceneDepthReader                         m_scene_depth_reader;
            Stereo::D3D9::D3D9EditedShaderTable          m_shader_table;
            D3D9SideBySideTarget                         m_side_by_side_target;
            Statistics                                   m_statistics;
            uint32_t                                     m_target_height;
            uint32_t                                     m_target_width;
            Stereo::D3D9::D3D9DrawShiftBinder            m_draw_shift_binder; /* declared after the table, which it reads */
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_EYE_RENDERER_H */
