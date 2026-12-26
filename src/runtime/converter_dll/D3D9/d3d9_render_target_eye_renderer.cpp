/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_render_target_eye_renderer.h"

#include "D3D9/live_d3d9_call_arguments.h"
#include "interception/core/D3D9Utils/methods.h"
#include "stereo/core/depth_replacement_detector.h"

Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::D3D9RenderTargetEyeRenderer(const Analysis::Recipe::Recipe& in_recipe,
                                                                               const FailFunc&                 in_fail_func,
                                                                               const Core::LogFunc&            in_log_func)
    :D3D9EyeRendererBase  (in_recipe,
                           in_fail_func,
                           in_log_func),
     m_eye_call_repeater  (m_shader_table),
     m_eye_call_dispatcher(m_shader_table,
                          &m_eye_call_repeater)
{
    m_eye_call_repeater.set_edit_set(m_recipe.shader_edit_set);
}

void Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::end_frame()
{
    auto* const back_buffer_ptr = m_side_by_side_target.get_back_buffer_ptr();
    std::string error;

    end_pass           ();
    end_measuring_frame();

    auto* const left_surface_ptr  = m_eye_call_repeater.get_eye_surface_ptr(back_buffer_ptr,
                                                                            Analysis::Recipe::Eye::LEFT);
    auto* const right_surface_ptr = m_eye_call_repeater.get_eye_surface_ptr(back_buffer_ptr,
                                                                            Analysis::Recipe::Eye::RIGHT);
    const auto  picture_mode      = m_eye_call_repeater.get_picture_mode(back_buffer_ptr);
    const bool  is_larger         = (picture_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    const bool  is_stretched      = (is_larger                              == false &&
                                     m_placement.get_policy().is_identity() == false);
    const bool  are_eyes_copied   = m_side_by_side_target.copy_eyes(left_surface_ptr,
                                                                    right_surface_ptr,
                                                                    m_placement.get_picture(),
                                                                    is_stretched,
                                                                   &error);

    require(are_eyes_copied,
            error);

    /* The window of the application shows its own back buffer, which has not got the picture then. */
    if (is_larger)
    {
        m_side_by_side_target.copy_to_back_buffer(m_placement.get_picture() );
    }

    ++m_n_frame;
}

void Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::end_pass()
{
    Interception::Hooks::D3D9::D3DSURFACE_DESC description       = {};
    auto* const                                depth_texture_ptr = m_eye_call_repeater.find_depth_texture_ptr(&description);
    const bool                                 is_unwritten      = m_eye_call_repeater.is_measured_depth_unwritten();

    end_measuring_pass(depth_texture_ptr,
                       description.Width,
                       description.Height,
                       is_unwritten);
}

void Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::follow_call(const APIInterceptor::APIFunction&      in_function,
                                                                    const Stereo::D3D9::ID3D9CallArguments& in_arguments)
{
    std::string error;
    const bool  is_followed = m_eye_call_dispatcher.follow_call(in_function,
                                                                in_arguments,
                                                                m_n_frame,
                                                               &error);

    require(is_followed,
            error);
}

uint64_t Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::get_scene_key() const
{
    /* All frames are of one scene, as in the replay. */
    return 0;
}

Stereo::ConverterDLL::EyeRendererStatistics Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::get_statistics() const
{
    EyeRendererStatistics result = m_statistics;

    result.n_eye_textures = m_eye_call_repeater.get_n_right_copies();

    return result;
}

bool Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::is_followed(const APIInterceptor::APIFunction& in_function) const
{
    bool result = false;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEADDITIONALSWAPCHAIN:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEPIXELSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_PRESENT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETFVF:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSWAPCHAIN9_PRESENT:
        {
            result = true;

            break;
        }

        default:
        {
            const auto kind = Stereo::D3D9::D3D9EyeCallDispatcher::get_kind(in_function);

            result = (kind != Stereo::D3D9::EyeCallKind::UNRELATED);

            break;
        }
    }

    return result;
}

bool Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::is_followed_after_the_call(const APIInterceptor::APIFunction& in_function) const
{
    const auto kind = Stereo::D3D9::D3D9EyeCallDispatcher::get_kind(in_function);

    return (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE  ||
            in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_PRESENT ||
            in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET   ||
            kind        == Stereo::D3D9::EyeCallKind::CREATION);
}

void Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::on_call_made(const APIInterceptor::APIFunction&         in_function,
                                                                     const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    const auto kind = Stereo::D3D9::D3D9EyeCallDispatcher::get_kind(in_function);

    if (kind == Stereo::D3D9::EyeCallKind::CREATION)
    {
        const LiveD3D9CallArguments arguments(in_arguments_ptr);

        follow_call(in_function,
                    arguments);
    }
}

void Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::on_device_ready()
{
    std::string error;

    m_eye_call_repeater.set_resolution_policy(m_placement.get_policy() );

    const bool is_followed = m_eye_call_repeater.on_device_reset(m_device_ptr,
                                                                &error);

    require(is_followed,
            error);
}

bool Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::on_pre(const APIInterceptor::APIFunction&         in_function,
                                                               const uint32_t&                            in_n_arguments,
                                                               const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    const LiveD3D9CallArguments arguments        (in_arguments_ptr);
    std::string                 error;
    bool                        is_call_made      = false;
    const bool                  is_depth_replaced = Core::DepthReplacementDetector::is_depth_replaced(in_function,
                                                                                                      in_n_arguments,
                                                                                                      in_arguments_ptr);

    /* What the pass drew stays in the depth buffer until then. */
    if (is_depth_replaced)
    {
        end_pass();
    }

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE:
        {
            check_new_device();

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEADDITIONALSWAPCHAIN:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSWAPCHAIN9_PRESENT:
        {
            m_fail_func(std::string("The converter does not support ")                    +
                        Interception::Core::D3D9Utils::get_function_name_ptr(in_function) );

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEPIXELSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER:
        {
            create_shader(in_function,
                          in_arguments_ptr);

            is_call_made = true;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_PRESENT:
        {
            end_frame();

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
        {
            release_device_objects();

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETFVF:
        {
            check_vertex_format(in_n_arguments,
                                in_arguments_ptr);

            break;
        }

        default:
        {
            const auto kind = Stereo::D3D9::D3D9EyeCallDispatcher::get_kind(in_function);

            if (kind == Stereo::D3D9::EyeCallKind::PREPARED)
            {
                const bool is_prepared = m_eye_call_dispatcher.prepare_call(in_function,
                                                                            arguments,
                                                                           &error);

                require(is_prepared,
                        error);
            }
            else
            if (kind == Stereo::D3D9::EyeCallKind::REPEATED)
            {
                repeat_call(in_function,
                            in_arguments_ptr);

                is_call_made = true;
            }
            else
            if (kind == Stereo::D3D9::EyeCallKind::SETTING)
            {
                is_call_made = set_what_can_be_refused(in_function,
                                                       in_arguments_ptr);

                if (is_call_made == false)
                {
                    follow_call(in_function,
                                arguments);
                }
            }

            break;
        }
    }

    return (is_call_made == false);
}

void Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::release_device_objects()
{
    m_eye_call_repeater.release  ();
    m_scene_depth_reader.release ();
    m_side_by_side_target.release();
}

void Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::repeat_call(const APIInterceptor::APIFunction&         in_function,
                                                                    const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    const LiveD3D9CallArguments               arguments  (in_arguments_ptr);
    std::string                               error       = "The device refuses a clear, or a copy from one render target to another";
    const bool                                is_draw     = (in_function != APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR       &&
                                                             in_function != APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT);
    uint32_t                                  n_calls     = 0;
    Core::PixelRect                           picture;
    Analysis::APIDumpAnalysis::DrawProjection projection;

    /* A draw that the device refuses is lost for the application without the converter, too. */
    const auto make_call_func = [&]()
    {
        const HRESULT hresult      = make_call(in_function,
                                               in_arguments_ptr);
        const bool    is_succeeded = SUCCEEDED(hresult);

        if (is_draw      == true  &&
            is_succeeded == false)
        {
            m_statistics.n_failed_draws++;
        }

        ++n_calls;

        return (is_draw || is_succeeded);
    };

    const bool is_repeated = m_eye_call_dispatcher.repeat_call(in_function,
                                                               arguments,
                                                               make_call_func,
                                                               m_n_frame,
                                                              &error);

    require(is_repeated,
            error);

    if (is_draw)
    {
        const bool is_of_scene = m_eye_call_repeater.take_scene_draw(&projection,
                                                                     &picture);

        if (is_of_scene)
        {
            follow_scene_camera(projection,
                                picture);
        }

        const bool is_made_for_each_eye = (n_calls > 1);

        count_draw(is_made_for_each_eye);
    }
}

void Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::set_eye_placement(const float& in_eye_separation,
                                                                          const float& in_convergence_distance)
{
    m_eye_call_repeater.begin_frame(in_eye_separation,
                                    in_convergence_distance);
}

bool Stereo::ConverterDLL::D3D9RenderTargetEyeRenderer::set_what_can_be_refused(const APIInterceptor::APIFunction&         in_function,
                                                                                const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    const LiveD3D9CallArguments arguments(in_arguments_ptr);
    const void*                 data_ptr = nullptr;
    std::string                 error;
    HRESULT                     hresult  = 0;
    bool                        is_known = true;
    bool                        result   = true;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE:
        {
            /* SetDepthStencilSurface(self, pNewZStencil) */
            hresult = m_functions.set_depth_stencil_surface_func_ptr(m_device_ptr,
                                                                     get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[1]) );

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERTARGET:
        {
            /* SetRenderTarget(self, RenderTargetIndex, pRenderTarget) */
            hresult = m_functions.set_render_target_func_ptr(m_device_ptr,
                                                             in_arguments_ptr[1].get_u32(),
                                                             get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[2]) );

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT:
        {
            /* SetScissorRect(self, pRect) */
            is_known = arguments.get_data(1, /* in_n_argument */
                                          sizeof(RECT),
                                         &data_ptr,
                                         &error);

            require(is_known,
                    error);

            hresult = m_functions.set_scissor_rect_func_ptr(m_device_ptr,
                                                            static_cast<const RECT*>(data_ptr) );

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT:
        {
            /* SetViewport(self, pViewport) */
            is_known = arguments.get_data(1, /* in_n_argument */
                                          sizeof(Interception::Hooks::D3D9::D3DVIEWPORT9),
                                         &data_ptr,
                                         &error);

            require(is_known,
                    error);

            hresult = m_functions.set_viewport_func_ptr(m_device_ptr,
                                                        static_cast<const Interception::Hooks::D3D9::D3DVIEWPORT9*>(data_ptr) );

            break;
        }

        default:
        {
            result = false;

            break;
        }
    }

    if (result             &&
        SUCCEEDED(hresult) )
    {
        follow_call(in_function,
                    arguments);
    }

    return result;
}
