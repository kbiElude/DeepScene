/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_eye_renderer.h"

#include "analysis/api_dump_analysis/draw_measurer.h"
#include "common/callbacks.h"
#include "common/vtable.h"
#include "D3D9/d3d9_shader_draw_analyzer.h"
#include "interception/core/D3D9Utils/methods.h"
#include "stereo/core/eye_shift_planner.h"
#include <string.h>

Stereo::ConverterDLL::D3D9EyeRenderer::D3D9EyeRenderer(const Analysis::Recipe::Recipe& in_recipe,
                                                       const FailFunc&                 in_fail_func)
    :m_bound_eye         (Analysis::Recipe::Eye::LEFT),
     m_device_ptr        (nullptr),
     m_fail_func         (in_fail_func),
     m_is_picture_bound  (false),
     m_n_frame           (0),
     m_recipe            (in_recipe),
     m_scene_depth_reader(in_recipe.comfort.measures_depth,
                          in_recipe.comfort.near_fraction),
     m_draw_shift_binder (m_shader_table)
{
    if (m_recipe.live_analysis_kind == Analysis::Recipe::LiveAnalysisKind::SHADERS)
    {
        const auto read_constants_func = [this](const uint32_t& in_first_constant, const uint32_t& in_n_constants, float* out_data_ptr)
        {
            const HRESULT hresult = m_functions.get_vertex_shader_constants_func_ptr(m_device_ptr,
                                                                                     in_first_constant,
                                                                                     out_data_ptr,
                                                                                     in_n_constants);

            require(SUCCEEDED(hresult),
                    "The device does not hand out the constants of its vertex shader, which have the camera of the application");
        };

        m_analyzer_ptr.reset(new D3D9ShaderDrawAnalyzer(m_shader_table,
                                                        read_constants_func) );
    }

    m_shader_table.set_edit_set(m_recipe.shader_edit_set);
}

void Stereo::ConverterDLL::D3D9EyeRenderer::bind_depth_buffer()
{
    Interception::Hooks::D3D9::IDirect3DSurface9* depth_surface_ptr = m_application_state.depth_surface_ptr;
    std::string                                   error;

    if (depth_surface_ptr != nullptr &&
        m_is_picture_bound)
    {
        depth_surface_ptr = m_side_by_side_target.get_depth_surface_ptr(depth_surface_ptr,
                                                                       &error);

        require(depth_surface_ptr != nullptr,
                error);
    }

    m_functions.set_depth_stencil_surface_func_ptr(m_device_ptr,
                                                   depth_surface_ptr);
}

void Stereo::ConverterDLL::D3D9EyeRenderer::bind_eye(const Analysis::Recipe::Eye& in_eye)
{
    if (in_eye != m_bound_eye)
    {
        const RECT                              scissor_rect = get_eye_rect(m_application_state.scissor_rect,
                                                                            in_eye);
        Interception::Hooks::D3D9::D3DVIEWPORT9 viewport     = m_application_state.viewport;

        if (in_eye == Analysis::Recipe::Eye::RIGHT)
        {
            viewport.X += m_side_by_side_target.get_eye_width();
        }

        m_functions.set_viewport_func_ptr    (m_device_ptr,
                                             &viewport);
        m_functions.set_scissor_rect_func_ptr(m_device_ptr,
                                             &scissor_rect);

        m_bound_eye = in_eye;
    }

    m_texture_twin_table.bind_eye(m_functions,
                                  m_device_ptr,
                                  in_eye);
}

void Stereo::ConverterDLL::D3D9EyeRenderer::bind_picture()
{
    const uint32_t eye_height = m_side_by_side_target.get_eye_height();
    const uint32_t eye_width  = m_side_by_side_target.get_eye_width ();

    /* A new render target sets the viewport and the scissor rectangle to all of it: for the application, that is its back buffer. */
    m_application_state.scissor_rect    = {0,
                                           0,
                                           static_cast<LONG>(eye_width),
                                           static_cast<LONG>(eye_height)};
    m_application_state.viewport.Height = eye_height;
    m_application_state.viewport.MaxZ   = 1.0f;
    m_application_state.viewport.MinZ   = 0.0f;
    m_application_state.viewport.Width  = eye_width;
    m_application_state.viewport.X      = 0;
    m_application_state.viewport.Y      = 0;
    m_bound_eye                         = Analysis::Recipe::Eye::LEFT;
    m_is_picture_bound                  = true;

    m_functions.set_render_target_func_ptr(m_device_ptr,
                                           0, /* RenderTargetIndex */
                                           m_side_by_side_target.get_color_surface_ptr() );
    m_functions.set_viewport_func_ptr     (m_device_ptr,
                                          &m_application_state.viewport);
    m_functions.set_scissor_rect_func_ptr (m_device_ptr,
                                          &m_application_state.scissor_rect);
}

void Stereo::ConverterDLL::D3D9EyeRenderer::clear(const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    /* Clear(self, Count, pRects, Flags, Color, Z, Stencil) */
    const uint32_t                                  color          = in_arguments_ptr[4].get_u32 ();
    const uint32_t                                  flags          = in_arguments_ptr[3].get_u32 ();
    const uint32_t                                  n_rects        = in_arguments_ptr[1].get_u32 ();
    const auto* const                               rects_ptr      = static_cast<const Interception::Hooks::D3D9::D3DRECT*>(in_arguments_ptr[2].get_ptr() );
    std::vector<Interception::Hooks::D3D9::D3DRECT> right_rect_vec;
    const uint32_t                                  stencil        = in_arguments_ptr[6].get_u32 ();
    const float                                     z              = in_arguments_ptr[5].get_fp32();

    if (rects_ptr != nullptr)
    {
        const LONG eye_width = static_cast<LONG>(m_side_by_side_target.get_eye_width() );

        right_rect_vec.assign(rects_ptr,
                              rects_ptr + n_rects);

        for (auto& rect : right_rect_vec)
        {
            rect.x1 += eye_width;
            rect.x2 += eye_width;
        }
    }

    for (const auto& eye : {Analysis::Recipe::Eye::LEFT, Analysis::Recipe::Eye::RIGHT})
    {
        const auto* const eye_rects_ptr = (rects_ptr == nullptr || eye == Analysis::Recipe::Eye::LEFT) ? rects_ptr
                                                                                                        : right_rect_vec.data();

        /* The viewport limits what is cleared. */
        bind_eye(eye);

        m_functions.clear_func_ptr(m_device_ptr,
                                   n_rects,
                                   eye_rects_ptr,
                                   flags,
                                   color,
                                   z,
                                   stencil);
    }
}

void Stereo::ConverterDLL::D3D9EyeRenderer::color_fill(const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    /* ColorFill(self, pSurface, pRect, color) */
    const uint32_t color       = in_arguments_ptr[3].get_u32();
    auto* const    surface_ptr = get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[1]);
    const RECT     rect        = get_rect(in_arguments_ptr[2],
                                          surface_ptr);

    if (m_side_by_side_target.is_back_buffer(surface_ptr) )
    {
        for (const auto& eye : {Analysis::Recipe::Eye::LEFT, Analysis::Recipe::Eye::RIGHT})
        {
            const RECT eye_rect = get_eye_rect(rect,
                                               eye);

            m_functions.color_fill_func_ptr(m_device_ptr,
                                            m_side_by_side_target.get_color_surface_ptr(),
                                           &eye_rect,
                                            color);
        }
    }
    else
    {
        auto* const twin_surface_ptr = m_texture_twin_table.find_twin_surface_ptr(surface_ptr);

        for (auto* const fill_surface_ptr : {surface_ptr, twin_surface_ptr})
        {
            if (fill_surface_ptr != nullptr)
            {
                m_functions.color_fill_func_ptr(m_device_ptr,
                                                fill_surface_ptr,
                                               &rect,
                                                color);
            }
        }
    }
}

void Stereo::ConverterDLL::D3D9EyeRenderer::create_shader(const APIInterceptor::APIFunction&         in_function,
                                                          const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    /* CreatePixelShader(self, pFunction, ppShader) and CreateVertexShader(self, pFunction, ppShader); the hook adds the code after the arguments. */
    constexpr size_t CODE_ARGUMENT   = 3;
    constexpr size_t SHADER_ARGUMENT = 2;

    const void*           code_ptr            = nullptr;
    std::vector<uint32_t> code_word_vec;
    std::vector<uint32_t> edited_word_vec;
    std::string           error;
    HRESULT               hresult             = 0;
    const bool            is_vertex_shader    = (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER);
    uint32_t              n_code_bytes        = 0;
    void* const           out_shader_ptr_ptr  = const_cast<void*>(in_arguments_ptr[SHADER_ARGUMENT].get_ptr() );

    if (in_arguments_ptr[CODE_ARGUMENT].type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
    {
        APIInterceptor::get_data_chunk(in_arguments_ptr[CODE_ARGUMENT].get_data_chunk_id(),
                                      &code_ptr,
                                      &n_code_bytes);
    }

    require(code_ptr           != nullptr &&
            out_shader_ptr_ptr != nullptr,
            "The application creates a shader without code");

    code_word_vec.resize(n_code_bytes / sizeof(uint32_t) );

    ::memcpy(code_word_vec.data(),
             code_ptr,
             code_word_vec.size() * sizeof(uint32_t) );

    if (is_vertex_shader)
    {
        auto** const vertex_shader_ptr_ptr = static_cast<Interception::Hooks::D3D9::IDirect3DVertexShader9**>(out_shader_ptr_ptr);
        const bool   is_edited             = m_shader_table.edit_vertex_shader(code_word_vec,
                                                                              &edited_word_vec,
                                                                              &error);

        require(is_edited,
                error);

        hresult = m_functions.create_vertex_shader_func_ptr(m_device_ptr,
                                                            reinterpret_cast<const DWORD*>(edited_word_vec.data() ),
                                                            vertex_shader_ptr_ptr);

        require(SUCCEEDED(hresult),
                "The device does not take a vertex shader");

        m_shader_table.add_vertex_shader(*vertex_shader_ptr_ptr,
                                         code_word_vec);
    }
    else
    {
        auto** const pixel_shader_ptr_ptr = static_cast<Interception::Hooks::D3D9::IDirect3DPixelShader9**>(out_shader_ptr_ptr);

        hresult = m_functions.create_pixel_shader_func_ptr(m_device_ptr,
                                                           reinterpret_cast<const DWORD*>(code_word_vec.data() ),
                                                           pixel_shader_ptr_ptr);

        require(SUCCEEDED(hresult),
                "The device does not take a pixel shader");

        m_shader_table.add_pixel_shader(*pixel_shader_ptr_ptr,
                                        code_word_vec);
    }
}

void Stereo::ConverterDLL::D3D9EyeRenderer::draw(const APIInterceptor::APIFunction&         in_function,
                                                 const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    Analysis::Recipe::DrawClass draw_class    = Analysis::Recipe::DrawClass::AFFECTED;
    std::string                 error;
    const bool                  is_classified = m_analyzer_ptr->classify_draw(&draw_class,
                                                                              &error);

    require(is_classified,
            error);

    read_camera(draw_class);

    if (draw_class != Analysis::Recipe::DrawClass::SKIPPED)
    {
        /* The eye that the device has the viewport of goes first, so the viewport is changed once for a draw and not twice. */
        const Analysis::Recipe::Eye                first_eye  = (m_is_picture_bound) ? m_bound_eye
                                                                                     : Analysis::Recipe::Eye::LEFT;
        const Analysis::Recipe::Eye                second_eye = (first_eye == Analysis::Recipe::Eye::LEFT) ? Analysis::Recipe::Eye::RIGHT
                                                                                                           : Analysis::Recipe::Eye::LEFT;
        const std::array<Analysis::Recipe::Eye, 2> eye_array  = {first_eye, second_eye};
        const uint32_t                             n_eyes     = (m_is_picture_bound) ? 2
                                                                                     : 1;

        for (uint32_t n_eye = 0;
                      n_eye < n_eyes;
                    ++n_eye)
        {
            Core::EyeShift eye_shift;
            const auto&    eye       = eye_array[n_eye];

            /* A draw to another target is the same for both eyes. */
            if (m_is_picture_bound                                      &&
                draw_class == Analysis::Recipe::DrawClass::AFFECTED)
            {
                eye_shift = m_eye_shift_array.at( (eye == Analysis::Recipe::Eye::LEFT) ? 0
                                                                                       : 1);
            }

            bind_eye(eye);

            const bool is_shift_bound = m_draw_shift_binder.bind(m_device_ptr,
                                                                 eye_shift,
                                                                 m_n_frame,
                                                                &error);

            require(is_shift_bound,
                    error);

            const HRESULT hresult = make_draw(in_function,
                                              in_arguments_ptr);

            if (FAILED(hresult) )
            {
                m_statistics.n_failed_draws++;
            }
        }

        if (m_is_picture_bound)
        {
            m_statistics.n_scene_draws++;
        }
        else
        {
            m_statistics.n_single_draws++;
        }
    }
}

void Stereo::ConverterDLL::D3D9EyeRenderer::end_frame()
{
    std::string error;
    const bool  is_shift_kept = m_draw_shift_binder.check_shift_is_kept(m_device_ptr,
                                                                        m_n_frame,
                                                                       &error);

    require(is_shift_kept,
            error);

    end_pass();

    const bool is_depth_read = m_scene_depth_reader.end_frame(&error);

    require(is_depth_read,
            error);

    m_camera_state.second_last_x_scale = m_camera_state.last_x_scale;
    m_camera_state.last_x_scale        = Analysis::APIDumpAnalysis::DrawMeasurer::get_median_x_scale(m_camera_state.draw_projection_vec);

    m_camera_state.draw_projection_vec.clear();

    m_side_by_side_target.copy_to_back_buffer();

    ++m_n_frame;
}

void Stereo::ConverterDLL::D3D9EyeRenderer::end_pass()
{
    std::string error;
    uint32_t    height            = 0;
    uint32_t    width             = 0;
    auto* const depth_texture_ptr = m_side_by_side_target.find_depth_texture_ptr(m_application_state.depth_surface_ptr,
                                                                                &width,
                                                                                &height);
    const bool  is_ended          = m_scene_depth_reader.end_pass(m_device_ptr,
                                                                  depth_texture_ptr,
                                                                  width,
                                                                  height,
                                                                 &error);

    require(is_ended,
            error);
}

uint32_t Stereo::ConverterDLL::D3D9EyeRenderer::get_depth_lag()
{
    return D3D9SceneDepthReader::DEPTH_LAG;
}

RECT Stereo::ConverterDLL::D3D9EyeRenderer::get_eye_rect(const RECT&                  in_rect,
                                                         const Analysis::Recipe::Eye& in_eye) const
{
    RECT result = in_rect;

    if (in_eye == Analysis::Recipe::Eye::RIGHT)
    {
        const LONG eye_width = static_cast<LONG>(m_side_by_side_target.get_eye_width() );

        result.left  += eye_width;
        result.right += eye_width;
    }

    return result;
}

template<typename Object>
Object* Stereo::ConverterDLL::D3D9EyeRenderer::get_object_ptr(const APIInterceptor::APIFunctionArgument& in_argument)
{
    return static_cast<Object*>(const_cast<void*>(in_argument.get_ptr() ) );
}

RECT Stereo::ConverterDLL::D3D9EyeRenderer::get_rect(const APIInterceptor::APIFunctionArgument&    in_argument,
                                                     Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr)
{
    const void* data_ptr = nullptr;
    uint32_t    n_bytes  = 0;
    RECT        result   = {};

    if (in_argument.type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
    {
        APIInterceptor::get_data_chunk(in_argument.get_data_chunk_id(),
                                      &data_ptr,
                                      &n_bytes);
    }

    if (data_ptr != nullptr        &&
        n_bytes  == sizeof(result) )
    {
        ::memcpy(&result,
                 data_ptr,
                 sizeof(result) );
    }
    else
    {
        Interception::Hooks::D3D9::D3DSURFACE_DESC description = {};

        APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETDESC>(in_surface_ptr,
                                                                                                 Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)(in_surface_ptr,
                                                                                                                                                                   &description);

        result.bottom = static_cast<LONG>(description.Height);
        result.right  = static_cast<LONG>(description.Width);
    }

    return result;
}

Stereo::ConverterDLL::D3D9EyeRenderer::Statistics Stereo::ConverterDLL::D3D9EyeRenderer::get_statistics() const
{
    Statistics result = m_statistics;

    result.n_twins = m_texture_twin_table.get_n_twins();

    return result;
}

Interception::Hooks::D3D9::IDirect3DDevice9* Stereo::ConverterDLL::D3D9EyeRenderer::get_device_ptr() const
{
    return m_device_ptr;
}

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::ConverterDLL::D3D9EyeRenderer::get_picture_surface_ptr() const
{
    return m_side_by_side_target.get_color_surface_ptr();
}

bool Stereo::ConverterDLL::D3D9EyeRenderer::is_followed(const APIInterceptor::APIFunction& in_function) const
{
    bool result = false;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_BEGINSTATEBLOCK:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_COLORFILL:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEADDITIONALSWAPCHAIN:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEPIXELSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATESTATEBLOCK:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVEUP:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVEUP:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWRECTPATCH:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWTRIPATCH:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGETDATA:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETSCISSORRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETTEXTURE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVIEWPORT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_PRESENT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERTARGET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETTEXTURE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATESURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATETEXTURE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_GETDC:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_LOCKRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSWAPCHAIN9_PRESENT:
        {
            result = true;

            break;
        }

        default:
        {
            result = (m_analyzer_ptr != nullptr                  &&
                      m_analyzer_ptr->is_followed(in_function) );

            break;
        }
    }

    return result;
}

bool Stereo::ConverterDLL::D3D9EyeRenderer::is_followed_after_the_call(const APIInterceptor::APIFunction& in_function)
{
    return (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE           ||
            in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_PRESENT          ||
            in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET            ||
            in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT   ||
            in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT);
}

HRESULT Stereo::ConverterDLL::D3D9EyeRenderer::make_draw(const APIInterceptor::APIFunction&         in_function,
                                                         const APIInterceptor::APIFunctionArgument* in_arguments_ptr) const
{
    const auto primitive_type = static_cast<Interception::Hooks::D3D9::D3DPRIMITIVETYPE>(in_arguments_ptr[1].get_u32() );
    HRESULT    result         = 0;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE:
        {
            result = m_functions.draw_indexed_primitive_func_ptr(m_device_ptr,
                                                                 primitive_type,
                                                                 in_arguments_ptr[2].get_i32(),   /* BaseVertexIndex */
                                                                 in_arguments_ptr[3].get_u32(),   /* MinVertexIndex  */
                                                                 in_arguments_ptr[4].get_u32(),   /* NumVertices     */
                                                                 in_arguments_ptr[5].get_u32(),   /* startIndex      */
                                                                 in_arguments_ptr[6].get_u32() ); /* primCount       */

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVE:
        {
            result = m_functions.draw_primitive_func_ptr(m_device_ptr,
                                                         primitive_type,
                                                         in_arguments_ptr[2].get_u32(),   /* StartVertex    */
                                                         in_arguments_ptr[3].get_u32() ); /* PrimitiveCount */

            break;
        }

        default:
        {
            m_fail_func("The converter does not make this kind of draw");

            break;
        }
    }

    return result;
}

void Stereo::ConverterDLL::D3D9EyeRenderer::on_device_ready(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr)
{
    std::string error;

    m_device_ptr = in_device_ptr;
    m_functions  = D3D9DriverFunctions::load(m_device_ptr);

    {
        const bool is_created = m_side_by_side_target.create(m_functions,
                                                             m_device_ptr,
                                                            &error);

        require(is_created,
                error);
    }

    /* A device can make a depth buffer of its own. It keeps it, so no reference is needed. */
    m_application_state.depth_surface_ptr = nullptr;

    m_functions.get_depth_stencil_surface_func_ptr(m_device_ptr,
                                                  &m_application_state.depth_surface_ptr);

    if (m_application_state.depth_surface_ptr != nullptr)
    {
        APIInterceptor::release_object(m_application_state.depth_surface_ptr);
    }

    m_draw_shift_binder.on_state_replaced();

    bind_picture     ();
    bind_depth_buffer();
}

void Stereo::ConverterDLL::D3D9EyeRenderer::on_post(const APIInterceptor::APIFunction&         in_function,
                                                    const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                    const HRESULT&                             in_hresult)
{
    if (SUCCEEDED(in_hresult) )
    {
        switch (in_function)
        {
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE:
            {
                /* CreateDevice(self, Adapter, DeviceType, hFocusWindow, BehaviorFlags, pPresentationParameters, ppReturnedDeviceInterface) */
                constexpr size_t DEVICE_ARGUMENT = 6;

                m_shader_table.clear();

                on_device_ready(get_object_ptr<Interception::Hooks::D3D9::IDirect3DDevice9>(in_arguments_ptr[DEVICE_ARGUMENT]) );

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
            {
                on_device_ready(m_device_ptr);

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT:
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT:
            {
                read_application_rects();

                break;
            }

            default:
            {
                break;
            }
        }
    }
}

bool Stereo::ConverterDLL::D3D9EyeRenderer::on_pre(const APIInterceptor::APIFunction&         in_function,
                                                   const uint32_t&                            in_n_arguments,
                                                   const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    bool is_call_made = false;

    if (m_analyzer_ptr != nullptr)
    {
        if (m_analyzer_ptr->is_followed(in_function) )
        {
            m_analyzer_ptr->on_call(in_function,
                                    in_n_arguments,
                                    in_arguments_ptr);
        }
    }

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D9_CREATEDEVICE:
        {
            std::string error;

            require(m_analyzer_ptr != nullptr,
                    "The recipe has the calls analyzed (live_analysis), which the converter does not do for Direct3D 9");
            require(m_device_ptr == nullptr,
                    "The application makes a second Direct3D 9 device");

            const bool is_recipe_ok = D3D9ShaderDrawAnalyzer::check_recipe(m_recipe,
                                                                          &error);

            require(is_recipe_ok,
                    error);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR:
        {
            if (m_is_picture_bound)
            {
                /* Clear(self, Count, pRects, Flags, Color, Z, Stencil) */
                const uint32_t flags = in_arguments_ptr[3].get_u32();

                if ( (flags & Interception::Hooks::D3D9::D3DCLEAR_ZBUFFER) != 0)
                {
                    end_pass();
                }

                clear(in_arguments_ptr);

                is_call_made = true;
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_COLORFILL:
        {
            color_fill(in_arguments_ptr);

            is_call_made = true;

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

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVE:
        {
            draw(in_function,
                 in_arguments_ptr);

            is_call_made = true;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGETDATA:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_GETDC:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_LOCKRECT:
        {
            /* The application can read its back buffer, but what it writes there would be lost: only the first of the calls is known to read. */
            const bool        is_read     = (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGETDATA);
            const void* const surface_ptr = in_arguments_ptr[(is_read) ? 1 : 0].get_ptr();

            if (m_side_by_side_target.is_back_buffer(surface_ptr) )
            {
                require(is_read,
                        "The application writes to the memory of its back buffer");

                m_side_by_side_target.copy_to_back_buffer();
            }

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

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE:
        {
            set_depth_stencil_surface(in_arguments_ptr);

            is_call_made = true;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETPIXELSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVERTEXSHADER:
        {
            m_draw_shift_binder.on_shaders_changed();

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERTARGET:
        {
            set_render_target(in_arguments_ptr);

            is_call_made = true;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETSCISSORRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETTEXTURE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVIEWPORT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT:
        {
            /* What the left eye has is what the application has set. A call that sets the viewport or the scissor rectangle leaves the other one, which must be that of the left eye. */
            bind_eye(Analysis::Recipe::Eye::LEFT);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETTEXTURE:
        {
            /* SetTexture(self, Stage, pTexture) */
            const bool is_supported = m_texture_twin_table.on_texture_set(in_arguments_ptr[1].get_u32(),
                                                                          const_cast<void*>(in_arguments_ptr[2].get_ptr() ) );

            require(is_supported,
                    "The application gives a copy of its picture to a vertex shader");

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT:
        {
            is_call_made = stretch_rect(in_arguments_ptr);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATESURFACE:
        {
            /* UpdateSurface(self, pSourceSurface, pSourceRect, pDestinationSurface, pDestPoint) */
            const void* const destination_ptr = in_arguments_ptr[3].get_ptr();
            const bool        is_back_buffer  = m_side_by_side_target.is_back_buffer(destination_ptr);
            const auto* const twin_ptr        = m_texture_twin_table.find_twin_surface_ptr(destination_ptr);

            require(is_back_buffer == false &&
                    twin_ptr       == nullptr,
                    "The application writes from memory to its picture, or to a copy of it");

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATETEXTURE:
        {
            /* UpdateTexture(self, pSourceTexture, pDestinationTexture) */
            const bool has_twin = m_texture_twin_table.has_twin(in_arguments_ptr[2].get_ptr() );

            require(has_twin == false,
                    "The application writes from memory to a copy of its picture");

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_BEGINSTATEBLOCK:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEADDITIONALSWAPCHAIN:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATESTATEBLOCK:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVEUP:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWPRIMITIVEUP:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWRECTPATCH:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWTRIPATCH:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGET:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSWAPCHAIN9_PRESENT:
        {
            m_fail_func(std::string("The converter does not support ")                    +
                        Interception::Core::D3D9Utils::get_function_name_ptr(in_function) );

            break;
        }

        default:
        {
            break;
        }
    }

    return (is_call_made == false);
}

void Stereo::ConverterDLL::D3D9EyeRenderer::read_camera(const Analysis::Recipe::DrawClass& in_draw_class)
{
    Analysis::APIDumpAnalysis::DrawProjection projection;
    const bool                                has_projection = m_analyzer_ptr->find_projection(&projection);

    if (has_projection)
    {
        const bool needs_projection = m_scene_depth_reader.needs_projection();

        m_camera_state.draw_projection_vec.push_back(projection);

        if (m_is_picture_bound                                               &&
            needs_projection                                                 &&
            in_draw_class      == Analysis::Recipe::DrawClass::AFFECTED)
        {
            /* The depth is that of the left eye, whose picture is where the application has it. */
            Core::PixelRect picture;

            picture.height = m_application_state.viewport.Height;
            picture.width  = m_application_state.viewport.Width;
            picture.x      = m_application_state.viewport.X;
            picture.y      = m_application_state.viewport.Y;

            m_scene_depth_reader.on_scene_draw(projection,
                                               picture);
        }
    }
}

void Stereo::ConverterDLL::D3D9EyeRenderer::read_application_rects()
{
    m_functions.get_scissor_rect_func_ptr(m_device_ptr,
                                         &m_application_state.scissor_rect);
    m_functions.get_viewport_func_ptr    (m_device_ptr,
                                         &m_application_state.viewport);
}

bool Stereo::ConverterDLL::D3D9EyeRenderer::read_eyes(uint32_t*             out_width_ptr,
                                                      uint32_t*             out_height_ptr,
                                                      std::vector<uint8_t>* out_pixel_u8_vec_ptr) const
{
    *out_height_ptr = m_side_by_side_target.get_eye_height();
    *out_width_ptr  = m_side_by_side_target.get_eye_width() * 2;

    return m_side_by_side_target.read_pixels(out_pixel_u8_vec_ptr);
}

void Stereo::ConverterDLL::D3D9EyeRenderer::release_device_objects()
{
    Interception::Hooks::D3D9::IDirect3DSurface9* back_buffer_ptr = nullptr;

    /* The device must not have them any more, or the reset fails. */
    bind_eye(Analysis::Recipe::Eye::LEFT);

    m_functions.get_back_buffer_func_ptr          (m_device_ptr,
                                                   0, /* iSwapChain  */
                                                   0, /* iBackBuffer */
                                                   Interception::Hooks::D3D9::D3DBACKBUFFER_TYPE_MONO,
                                                  &back_buffer_ptr);
    m_functions.set_depth_stencil_surface_func_ptr(m_device_ptr,
                                                   nullptr); /* pNewZStencil */
    m_functions.set_render_target_func_ptr        (m_device_ptr,
                                                   0, /* RenderTargetIndex */
                                                   back_buffer_ptr);

    if (back_buffer_ptr != nullptr)
    {
        APIInterceptor::release_object(back_buffer_ptr);
    }

    m_application_state = ApplicationState();

    m_scene_depth_reader.release ();
    m_side_by_side_target.release();
    m_texture_twin_table.release ();
}

void Stereo::ConverterDLL::D3D9EyeRenderer::require(const bool&        in_is_ok,
                                                    const std::string& in_error) const
{
    if (in_is_ok == false)
    {
        m_fail_func(in_error);
    }
}

void Stereo::ConverterDLL::D3D9EyeRenderer::set_depth_stencil_surface(const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    end_pass();

    /* SetDepthStencilSurface(self, pNewZStencil) */
    m_application_state.depth_surface_ptr = get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[1]);

    bind_depth_buffer();
}

void Stereo::ConverterDLL::D3D9EyeRenderer::set_eye_placement(const float& in_eye_separation,
                                                              const float& in_convergence_distance)
{
    /* The camera of the frame that begins is not known yet, so it is taken to be that of the frame before. */
    m_eye_shift_array.at(0) = Core::EyeShiftPlanner::plan(Analysis::Recipe::Eye::LEFT,
                                                          in_eye_separation,
                                                          in_convergence_distance,
                                                          m_camera_state.last_x_scale);
    m_eye_shift_array.at(1) = Core::EyeShiftPlanner::plan(Analysis::Recipe::Eye::RIGHT,
                                                          in_eye_separation,
                                                          in_convergence_distance,
                                                          m_camera_state.last_x_scale);
}

void Stereo::ConverterDLL::D3D9EyeRenderer::set_render_target(const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    /* SetRenderTarget(self, RenderTargetIndex, pRenderTarget) */
    const uint32_t index       = in_arguments_ptr[1].get_u32();
    auto* const    surface_ptr = get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[2]);

    if (index == 0)
    {
        if (m_side_by_side_target.is_back_buffer(surface_ptr) )
        {
            bind_picture();
        }
        else
        {
            const auto* const twin_ptr = m_texture_twin_table.find_twin_surface_ptr(surface_ptr);

            require(twin_ptr == nullptr,
                    "The application draws into a copy of its picture");

            bind_eye(Analysis::Recipe::Eye::LEFT);

            m_functions.set_render_target_func_ptr(m_device_ptr,
                                                   index,
                                                   surface_ptr);

            m_is_picture_bound = false;

            read_application_rects();
        }

        bind_depth_buffer();
    }
    else
    {
        require(surface_ptr == nullptr,
                "The application draws to more than one target at a time");
    }
}

bool Stereo::ConverterDLL::D3D9EyeRenderer::stretch_rect(const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    /* StretchRect(self, pSourceSurface, pSourceRect, pDestSurface, pDestRect, Filter) */
    auto* const destination_ptr        = get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[3]);
    const RECT  destination_rect       = get_rect(in_arguments_ptr[4],
                                                  destination_ptr);
    auto*       destination_twin_ptr   = m_texture_twin_table.find_twin_surface_ptr(destination_ptr);
    std::string error;
    const auto  filter                 = static_cast<Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE>(in_arguments_ptr[5].get_u32() );
    const bool  is_destination_picture = m_side_by_side_target.is_back_buffer(destination_ptr);
    auto* const source_ptr             = get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[1]);
    const RECT  source_rect            = get_rect(in_arguments_ptr[2],
                                                  source_ptr);
    auto* const source_twin_ptr        = m_texture_twin_table.find_twin_surface_ptr(source_ptr);
    const bool  is_source_picture      = m_side_by_side_target.is_back_buffer(source_ptr);

    /* Whether the eyes have different content in what is read or in what is written. */
    const bool is_result = (destination_twin_ptr   != nullptr ||
                            is_destination_picture            ||
                            is_source_picture                 ||
                            source_twin_ptr        != nullptr);

    if (is_result)
    {
        require(is_destination_picture == false ||
                is_source_picture      == false,
                "The application copies a part of its picture to another part of it");

        if (is_destination_picture == false   &&
            destination_twin_ptr   == nullptr)
        {
            destination_twin_ptr = m_texture_twin_table.create_twin_surface_ptr(m_functions,
                                                                                m_device_ptr,
                                                                                destination_ptr,
                                                                               &error);

            require(destination_twin_ptr != nullptr,
                    error);
        }

        for (const auto& eye : {Analysis::Recipe::Eye::LEFT, Analysis::Recipe::Eye::RIGHT})
        {
            const bool is_right_eye         = (eye == Analysis::Recipe::Eye::RIGHT);
            RECT       eye_destination_rect = destination_rect;
            auto*      eye_destination_ptr  = (is_right_eye) ? destination_twin_ptr
                                                             : destination_ptr;
            RECT       eye_source_rect      = source_rect;
            auto*      eye_source_ptr       = (is_right_eye && source_twin_ptr != nullptr) ? source_twin_ptr
                                                                                           : source_ptr;

            if (is_destination_picture)
            {
                eye_destination_ptr  = m_side_by_side_target.get_color_surface_ptr();
                eye_destination_rect = get_eye_rect(destination_rect,
                                                    eye);
            }

            if (is_source_picture)
            {
                eye_source_ptr  = m_side_by_side_target.get_color_surface_ptr();
                eye_source_rect = get_eye_rect(source_rect,
                                               eye);
            }

            const HRESULT hresult = m_functions.stretch_rect_func_ptr(m_device_ptr,
                                                                      eye_source_ptr,
                                                                     &eye_source_rect,
                                                                      eye_destination_ptr,
                                                                     &eye_destination_rect,
                                                                      filter);

            require(SUCCEEDED(hresult),
                    "The device does not copy the picture for each eye");
        }
    }

    return is_result;
}

Stereo::ConverterDLL::D3D9EyeRenderer::FrameReport Stereo::ConverterDLL::D3D9EyeRenderer::take_frame_report()
{
    FrameReport result;

    result.has_depth          = m_scene_depth_reader.take_frame_depth(&result.depth_range);
    result.projection_x_scale = m_camera_state.second_last_x_scale;
    result.scene_key          = m_analyzer_ptr->get_scene_key();

    return result;
}
