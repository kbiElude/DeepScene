/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_RENDER_TARGET_EYE_RENDERER_H
#define STEREO_CONVERTERDLL_D3D9_RENDER_TARGET_EYE_RENDERER_H

#include "D3D9/d3d9_eye_renderer_base.h"
#include "stereo/D3D9/d3d9_eye_call_dispatcher.h"
#include "stereo/D3D9/d3d9_eye_call_repeater.h"
#include "stereo/D3D9/i_d3d9_call_arguments.h"

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Draws both eyes of a Direct3D 9 application that draws its scene into textures, and computes with pixel shaders in between. The recipe lists its pixel shaders, and says which of
         * them draw for each eye (see Analysis::Recipe::ShaderEditSet::pixel_shader_vec). The right eye gets render targets of its own (see D3D9EyeCallRepeater); the application keeps
         * drawing to those that it made, and its back buffer has the picture of the left eye. The two finished pictures are copied next to each other when the application presents.
         *
         * The replay makes the same of the calls: both use D3D9EyeCallDispatcher.
         */
        class D3D9RenderTargetEyeRenderer : public D3D9EyeRendererBase
        {
        public:
            D3D9RenderTargetEyeRenderer(const Analysis::Recipe::Recipe& in_recipe,
                                        const FailFunc&                 in_fail_func,
                                        const Core::LogFunc&            in_log_func);

            EyeRendererStatistics get_statistics() const override;

            bool is_followed               (const APIInterceptor::APIFunction& in_function) const override;
            bool is_followed_after_the_call(const APIInterceptor::APIFunction& in_function) const override;

            bool on_pre(const APIInterceptor::APIFunction&         in_function,
                        const uint32_t&                            in_n_arguments,
                        const APIInterceptor::APIFunctionArgument* in_arguments_ptr) override;

            void set_eye_placement(const float& in_eye_separation,
                                   const float& in_convergence_distance) override;

        private:
            /* The application presents its frame. */
            void end_frame();

            /* The depth buffer of the application is about to be cleared or replaced, or the frame ends. */
            void end_pass();

            /* Tells the repeater what the application sets or has created. */
            void follow_call(const APIInterceptor::APIFunction&      in_function,
                             const Stereo::D3D9::ID3D9CallArguments& in_arguments);

            uint64_t get_scene_key() const override;

            void on_call_made   (const APIInterceptor::APIFunction&         in_function,
                                 const APIInterceptor::APIFunctionArgument* in_arguments_ptr) override;
            void on_device_ready() override;

            void release_device_objects();

            /* Makes a clear, a copy or a draw, once or for each eye. */
            void repeat_call(const APIInterceptor::APIFunction&         in_function,
                             const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            /* Makes a call that sets something which the device can refuse. Returns false, and makes no call, if it sets something else. */
            bool set_what_can_be_refused(const APIInterceptor::APIFunction&         in_function,
                                         const APIInterceptor::APIFunctionArgument* in_arguments_ptr);

            Stereo::D3D9::D3D9EyeCallRepeater   m_eye_call_repeater;
            Stereo::D3D9::D3D9EyeCallDispatcher m_eye_call_dispatcher; /* declared after the repeater, which it uses */
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_RENDER_TARGET_EYE_RENDERER_H */
