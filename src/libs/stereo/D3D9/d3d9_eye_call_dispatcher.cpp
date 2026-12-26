/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_eye_call_dispatcher.h"

#include "analysis/recipe/shader_constant_table.h"

Stereo::D3D9::D3D9EyeCallDispatcher::D3D9EyeCallDispatcher(const D3D9EditedShaderTable& in_shader_table,
                                                           D3D9EyeCallRepeater*         in_repeater_ptr)
    :m_repeater_ptr(in_repeater_ptr),
     m_shader_table(in_shader_table)
{
    /* Stub */
}

bool Stereo::D3D9::D3D9EyeCallDispatcher::follow_call(const APIInterceptor::APIFunction& in_function,
                                                      const ID3D9CallArguments&          in_arguments,
                                                      const uint32_t&                    in_n_frame,
                                                      std::string*                       out_error_ptr)
{
    const void* data_ptr   = nullptr;
    void*       object_ptr = nullptr;
    bool        result     = true;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATERENDERTARGET:
        {
            /* CreateOffscreenPlainSurface(self, Width, Height, Format, Pool, ppSurface, pSharedHandle); the others have two arguments more before the surface. */
            constexpr size_t PLAIN_SURFACE_ARGUMENT  = 5;
            constexpr size_t TARGET_SURFACE_ARGUMENT = 7;

            const bool is_plain = (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE);

            result = in_arguments.get_created_object((is_plain) ? PLAIN_SURFACE_ARGUMENT
                                                                : TARGET_SURFACE_ARGUMENT,
                                                    &object_ptr,
                                                     out_error_ptr);

            if (object_ptr != nullptr)
            {
                m_repeater_ptr->on_surface_created(static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(object_ptr) );
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATETEXTURE:
        {
            /* CreateTexture(self, Width, Height, Levels, Usage, Format, Pool, ppTexture, pSharedHandle) */
            constexpr size_t TEXTURE_ARGUMENT = 7;

            result = in_arguments.get_created_object(TEXTURE_ARGUMENT,
                                                    &object_ptr,
                                                     out_error_ptr);

            if (object_ptr != nullptr)
            {
                m_repeater_ptr->on_texture_created(static_cast<Interception::Hooks::D3D9::IDirect3DTexture9*>(object_ptr) );
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE:
        {
            /* SetDepthStencilSurface(self, pNewZStencil) */
            result = in_arguments.get_object(1, /* in_n_argument */
                                            &object_ptr,
                                             out_error_ptr);

            if (result)
            {
                result = m_repeater_ptr->on_depth_buffer_set(static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(object_ptr),
                                                             out_error_ptr);
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADER:
        {
            /* SetPixelShader(self, pShader) */
            result = in_arguments.get_object(1, /* in_n_argument */
                                            &object_ptr,
                                             out_error_ptr);

            m_repeater_ptr->on_pixel_shader_set(object_ptr);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF:
        {
            result = follow_constants(in_function,
                                      in_arguments,
                                      in_n_frame,
                                      out_error_ptr);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERSTATE:
        {
            /* SetRenderState(self, State, Value) */
            const auto  state = static_cast<Interception::Hooks::D3D9::D3DRENDERSTATETYPE>(in_arguments.get_u32(1) );
            const DWORD value = in_arguments.get_u32(2);

            m_repeater_ptr->on_render_state_set(state,
                                                value);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERTARGET:
        {
            /* SetRenderTarget(self, RenderTargetIndex, pRenderTarget) */
            const uint32_t n_target = in_arguments.get_u32(1);

            result = in_arguments.get_object(2, /* in_n_argument */
                                            &object_ptr,
                                             out_error_ptr);

            if (result)
            {
                m_repeater_ptr->on_render_target_set(n_target,
                                                     static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(object_ptr) );
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT:
        {
            /* SetScissorRect(self, pRect) */
            result = in_arguments.get_data(1, /* in_n_argument */
                                           sizeof(RECT),
                                          &data_ptr,
                                           out_error_ptr);

            if (data_ptr != nullptr)
            {
                m_repeater_ptr->on_scissor_set(*static_cast<const RECT*>(data_ptr) );
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETTEXTURE:
        {
            /* SetTexture(self, Stage, pTexture) */
            const uint32_t sampler = in_arguments.get_u32(1);

            result = in_arguments.get_object(2, /* in_n_argument */
                                            &object_ptr,
                                             out_error_ptr);

            if (result)
            {
                m_repeater_ptr->on_texture_set(sampler,
                                               static_cast<Interception::Hooks::D3D9::IDirect3DBaseTexture9*>(object_ptr) );
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER:
        {
            /* SetVertexShader(self, pShader) */
            result = in_arguments.get_object(1, /* in_n_argument */
                                            &object_ptr,
                                             out_error_ptr);

            m_repeater_ptr->on_vertex_shader_set(object_ptr);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT:
        {
            /* SetViewport(self, pViewport) */
            result = in_arguments.get_data(1, /* in_n_argument */
                                           sizeof(Interception::Hooks::D3D9::D3DVIEWPORT9),
                                          &data_ptr,
                                           out_error_ptr);

            if (data_ptr != nullptr)
            {
                m_repeater_ptr->on_viewport_set(*static_cast<const Interception::Hooks::D3D9::D3DVIEWPORT9*>(data_ptr) );
            }

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallDispatcher::follow_constants(const APIInterceptor::APIFunction& in_function,
                                                           const ID3D9CallArguments&          in_arguments,
                                                           const uint32_t&                    in_n_frame,
                                                           std::string*                       out_error_ptr)
{
    /* SetPixelShaderConstantF(self, StartRegister, pConstantData, Vector4fCount), and SetVertexShaderConstantF() with the same arguments: the hook adds the data after them. */
    constexpr size_t COUNT_ARGUMENT          = 3;
    constexpr size_t DATA_ARGUMENT           = 4;
    constexpr size_t START_REGISTER_ARGUMENT = 1;

    const void*                     data_ptr           = nullptr;
    Analysis::Recipe::ShaderBinding first_binding;
    const bool                      is_of_pixel_shader = (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF);
    const uint32_t                  n_constants        = in_arguments.get_u32(COUNT_ARGUMENT);
    const size_t                    n_bytes            = n_constants * sizeof(Analysis::Recipe::ShaderConstantTable::Constant);
    bool                            result             = false;

    first_binding.index = in_arguments.get_u32(START_REGISTER_ARGUMENT);
    first_binding.kind  = (is_of_pixel_shader) ? Analysis::Recipe::ShaderBindingKind::PS_FLOAT_CONSTANT
                                               : Analysis::Recipe::ShaderBindingKind::VS_FLOAT_CONSTANT;

    if (is_of_pixel_shader)
    {
        result = m_shader_table.check_pixel_constant_write(first_binding.index,
                                                           n_constants,
                                                           in_n_frame,
                                                           out_error_ptr);
    }
    else
    {
        result = m_shader_table.check_constant_write(first_binding.index,
                                                     n_constants,
                                                     in_n_frame,
                                                     out_error_ptr);
    }

    if (result)
    {
        result = in_arguments.get_data(DATA_ARGUMENT,
                                       n_bytes,
                                      &data_ptr,
                                       out_error_ptr);
    }

    if (result              &&
        data_ptr == nullptr)
    {
        *out_error_ptr = "The constants that the application gives to a shader are not known.";
        result         = false;
    }

    if (result)
    {
        m_repeater_ptr->on_constants_set(first_binding,
                                         n_constants,
                                         static_cast<const float*>(data_ptr) );
    }

    return result;
}

Stereo::D3D9::EyeCallKind Stereo::D3D9::D3D9EyeCallDispatcher::get_kind(const APIInterceptor::APIFunction& in_function)
{
    EyeCallKind result = EyeCallKind::UNRELATED;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEOFFSCREENPLAINSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATERENDERTARGET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATETEXTURE:
        {
            result = EyeCallKind::CREATION;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_BEGINSTATEBLOCK:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_COLORFILL:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATESTATEBLOCK:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETPIXELSHADERCONSTANTF:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGETDATA:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETSCISSORRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETTEXTURE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVERTEXSHADERCONSTANTF:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVIEWPORT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATESURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATETEXTURE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSTATEBLOCK9_APPLY:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSTATEBLOCK9_CAPTURE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_GETDC:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_LOCKRECT:
        {
            result = EyeCallKind::PREPARED;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVEUP:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVEUP:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWRECTPATCH:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWTRIPATCH:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT:
        {
            result = EyeCallKind::REPEATED;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERSTATE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERTARGET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETTEXTURE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT:
        {
            result = EyeCallKind::SETTING;

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallDispatcher::prepare_call(const APIInterceptor::APIFunction& in_function,
                                                       const ID3D9CallArguments&          in_arguments,
                                                       std::string*                       out_error_ptr)
{
    bool result = true;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_BEGINSTATEBLOCK:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATESTATEBLOCK:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSTATEBLOCK9_APPLY:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSTATEBLOCK9_CAPTURE:
        {
            *out_error_ptr = "The application uses state blocks. Its draws cannot be made for both eyes then, as the list shader_edits.pixel_shaders of the recipe asks.";
            result         = false;

            break;
        }

        /* ColorFill(self, pSurface, pRect, color) */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_COLORFILL:
        /* UpdateSurface(self, pSourceSurface, pSourceRect, pDestinationSurface, pDestPoint) */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATESURFACE:
        /* UpdateTexture(self, pSourceTexture, pDestinationTexture) */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATETEXTURE:
        {
            constexpr size_t FILLED_ARGUMENT  = 1;
            constexpr size_t SURFACE_ARGUMENT = 3;
            constexpr size_t TEXTURE_ARGUMENT = 2;

            const size_t n_argument  = (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_COLORFILL)     ? FILLED_ARGUMENT
                                     : (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATESURFACE) ? SURFACE_ARGUMENT
                                                                                                                        : TEXTURE_ARGUMENT;
            void*        written_ptr = nullptr;

            result = in_arguments.get_object(n_argument,
                                            &written_ptr,
                                             out_error_ptr);

            if (result)
            {
                result = m_repeater_ptr->check_unrepeated_write(written_ptr,
                                                                out_error_ptr);
            }

            break;
        }

        /* The surface is the object that the method belongs to. What the application does with its memory is not known: it can write there. */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_GETDC:
        /* LockRect(self, pLockedRect, pRect, Flags) */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_LOCKRECT:
        {
            constexpr size_t FLAGS_ARGUMENT = 3;

            const bool  is_lock      = (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_LOCKRECT);
            const DWORD flags        = (is_lock) ? in_arguments.get_u32(FLAGS_ARGUMENT)
                                                 : 0;
            const bool  is_only_read = ((flags & Interception::Hooks::Common::D3DLOCK_READONLY) != 0);
            void*       surface_ptr  = nullptr;

            result = in_arguments.get_object(0, /* in_n_argument */
                                            &surface_ptr,
                                             out_error_ptr);

            if (result)
            {
                result = (is_only_read) ? m_repeater_ptr->check_unrepeated_read (surface_ptr,
                                                                                 out_error_ptr)
                                        : m_repeater_ptr->check_unrepeated_write(surface_ptr,
                                                                                 out_error_ptr);
            }

            break;
        }

        /* GetRenderTargetData(self, pRenderTarget, pDestSurface) */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGETDATA:
        {
            void* read_ptr = nullptr;

            result = in_arguments.get_object(1, /* in_n_argument */
                                            &read_ptr,
                                             out_error_ptr);

            if (result)
            {
                result = m_repeater_ptr->check_unrepeated_read(read_ptr,
                                                               out_error_ptr);
            }

            break;
        }

        /* The application gets what is bound or set. */
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETSCISSORRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETTEXTURE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVIEWPORT:
        {
            result = m_repeater_ptr->bind_application_objects(out_error_ptr);

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallDispatcher::repeat_call(const APIInterceptor::APIFunction&       in_function,
                                                      const ID3D9CallArguments&                in_arguments,
                                                      const D3D9EyeCallRepeater::CallFunction& in_call_func,
                                                      const uint32_t&                          in_n_frame,
                                                      std::string*                             out_error_ptr)
{
    bool result = false;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR:
        {
            /* Clear(self, Count, pRects, Flags, Color, Z, Stencil) */
            constexpr size_t COUNT_ARGUMENT = 1;
            constexpr size_t FLAGS_ARGUMENT = 3;

            const DWORD    flags        = in_arguments.get_u32(FLAGS_ARGUMENT);
            const uint32_t n_rectangles = in_arguments.get_u32(COUNT_ARGUMENT);

            result = m_repeater_ptr->make_clear(in_call_func,
                                                n_rectangles,
                                                flags,
                                                out_error_ptr);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT:
        {
            result = repeat_copy(in_arguments,
                                 in_call_func,
                                 in_n_frame,
                                 out_error_ptr);

            break;
        }

        default:
        {
            result = m_repeater_ptr->make_draw(in_call_func,
                                               in_n_frame,
                                               out_error_ptr);

            break;
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallDispatcher::repeat_copy(const ID3D9CallArguments&                in_arguments,
                                                      const D3D9EyeCallRepeater::CallFunction& in_call_func,
                                                      const uint32_t&                          in_n_frame,
                                                      std::string*                             out_error_ptr)
{
    /* StretchRect(self, pSourceSurface, pSourceRect, pDestSurface, pDestRect, Filter) */
    constexpr size_t DESTINATION_ARGUMENT           = 3;
    constexpr size_t DESTINATION_RECTANGLE_ARGUMENT = 4;
    constexpr size_t FILTER_ARGUMENT                = 5;
    constexpr size_t SOURCE_ARGUMENT                = 1;
    constexpr size_t SOURCE_RECTANGLE_ARGUMENT      = 2;

    void*       destination_ptr           = nullptr;
    const void* destination_rectangle_ptr = nullptr;
    const auto  filter                    = static_cast<Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE>(in_arguments.get_u32(FILTER_ARGUMENT) );
    bool        result                    = false;
    void*       source_ptr                = nullptr;
    const void* source_rectangle_ptr      = nullptr;

    if (in_arguments.get_object(DESTINATION_ARGUMENT,
                               &destination_ptr,
                                out_error_ptr) == false)
    {
        goto end;
    }

    if (in_arguments.get_object(SOURCE_ARGUMENT,
                               &source_ptr,
                                out_error_ptr) == false)
    {
        goto end;
    }

    if (in_arguments.get_data(DESTINATION_RECTANGLE_ARGUMENT,
                              sizeof(RECT),
                             &destination_rectangle_ptr,
                              out_error_ptr) == false)
    {
        goto end;
    }

    if (in_arguments.get_data(SOURCE_RECTANGLE_ARGUMENT,
                              sizeof(RECT),
                             &source_rectangle_ptr,
                              out_error_ptr) == false)
    {
        goto end;
    }

    result = m_repeater_ptr->make_copy(in_call_func,
                                       static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(source_ptr),
                                       static_cast<const RECT*>                                  (source_rectangle_ptr),
                                       static_cast<Interception::Hooks::D3D9::IDirect3DSurface9*>(destination_ptr),
                                       static_cast<const RECT*>                                  (destination_rectangle_ptr),
                                       filter,
                                       in_n_frame,
                                       out_error_ptr);

end:
    return result;
}
