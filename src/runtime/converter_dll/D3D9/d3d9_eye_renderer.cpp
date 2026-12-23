/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_eye_renderer.h"

#include "analysis/api_dump_analysis/draw_measurer.h"
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_resolution_hazards.h"
#include "common/callbacks.h"
#include "common/vtable.h"
#include "D3D9/d3d9_shader_draw_analyzer.h"
#include "interception/core/D3D9Utils/methods.h"
#include "resolution_hazard_gate.h"
#include "stereo/core/eye_shift_planner.h"
#include <algorithm>
#include <string.h>

Stereo::ConverterDLL::D3D9EyeRenderer::D3D9EyeRenderer(const Analysis::Recipe::Recipe& in_recipe,
                                                       const FailFunc&                 in_fail_func,
                                                       const Core::LogFunc&            in_log_func)
    :m_bound_eye         (Analysis::Recipe::Eye::LEFT),
     m_device_ptr        (nullptr),
     m_fail_func         (in_fail_func),
     m_is_picture_bound  (false),
     m_log_func          (in_log_func),
     m_mode_finder       (in_recipe.picture_resolution),
     m_n_frame           (0),
     m_recipe            (in_recipe),
     m_scene_depth_reader(in_recipe.comfort.measures_depth,
                          in_recipe.comfort.near_fraction),
     m_target_height     (0),
     m_target_width      (0),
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
        const RECT                              scissor_rect = get_eye_rect(m_placed_state.scissor_rect,
                                                                            in_eye);
        Interception::Hooks::D3D9::D3DVIEWPORT9 viewport     = m_placed_state.viewport;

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

    m_eye_texture_table.bind_eye(m_functions,
                                 m_device_ptr,
                                 in_eye);
}

void Stereo::ConverterDLL::D3D9EyeRenderer::bind_picture()
{
    const uint32_t height = m_placement.get_asked_height();
    const uint32_t width  = m_placement.get_asked_width ();

    /* A new render target sets the viewport and the scissor rectangle to all of it: for the application, that is its back buffer. */
    m_application_state.scissor_rect    = {0,
                                           0,
                                           static_cast<LONG>(width),
                                           static_cast<LONG>(height)};
    m_application_state.viewport.Height = height;
    m_application_state.viewport.MaxZ   = 1.0f;
    m_application_state.viewport.MinZ   = 0.0f;
    m_application_state.viewport.Width  = width;
    m_application_state.viewport.X      = 0;
    m_application_state.viewport.Y      = 0;
    m_is_picture_bound                  = true;

    m_functions.set_render_target_func_ptr(m_device_ptr,
                                           0, /* RenderTargetIndex */
                                           m_side_by_side_target.get_color_surface_ptr() );

    bind_placed_state();
}

void Stereo::ConverterDLL::D3D9EyeRenderer::bind_placed_state()
{
    m_bound_eye                          = Analysis::Recipe::Eye::LEFT;
    m_placed_state.half_pixel_correction = Core::HalfPixelCorrection();
    m_placed_state.scissor_rect          = m_application_state.scissor_rect;
    m_placed_state.viewport              = m_application_state.viewport;

    if (m_is_picture_bound       &&
        m_placement.is_changed() )
    {
        const Core::PixelRect area        = get_viewport_area     ();
        const auto            mode        = find_area_mode        (area);
        const Core::PixelRect placed_area = m_placement.place_area(area,
                                                                   mode);

        m_placed_state.scissor_rect    = place_edges(m_application_state.scissor_rect,
                                                     mode);
        m_placed_state.viewport.Height = placed_area.height;
        m_placed_state.viewport.Width  = placed_area.width;
        m_placed_state.viewport.X      = placed_area.x;
        m_placed_state.viewport.Y      = placed_area.y;

        /* The application has offset its vertices and texture coordinates by half a pixel of the viewport that it knows. */
        m_placed_state.half_pixel_correction.x = 0.5f / static_cast<float>(placed_area.width)  - 0.5f / static_cast<float>(area.width);
        m_placed_state.half_pixel_correction.y = 0.5f / static_cast<float>(placed_area.height) - 0.5f / static_cast<float>(area.height);
    }

    m_functions.set_viewport_func_ptr    (m_device_ptr,
                                         &m_placed_state.viewport);
    m_functions.set_scissor_rect_func_ptr(m_device_ptr,
                                         &m_placed_state.scissor_rect);
}

Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE Stereo::ConverterDLL::D3D9EyeRenderer::choose_copy_filter(const Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE& in_filter,
                                                                                                               const RECT&                                           in_source_rect,
                                                                                                               const RECT&                                           in_destination_rect,
                                                                                                               const RECT&                                           in_placed_source_rect,
                                                                                                               const RECT&                                           in_placed_destination_rect)
{
    const Core::PixelRect destination        = get_pixel_rect(in_destination_rect);
    const Core::PixelRect placed_destination = get_pixel_rect(in_placed_destination_rect);
    const Core::PixelRect placed_source      = get_pixel_rect(in_placed_source_rect);
    const Core::PixelRect source             = get_pixel_rect(in_source_rect);
    const bool            is_stretched       = (destination.height        != source.height ||
                                                destination.width         != source.width);
    const bool            is_placed_smoothly = (placed_destination.height == placed_source.height &&
                                                placed_destination.width  == placed_source.width);

    return (is_stretched || is_placed_smoothly) ? in_filter
                                                : Interception::Hooks::D3D9::D3DTEXF_LINEAR;
}

void Stereo::ConverterDLL::D3D9EyeRenderer::clear(const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    /* Clear(self, Count, pRects, Flags, Color, Z, Stencil) */
    const uint32_t                                  color          = in_arguments_ptr[4].get_u32 ();
    const uint32_t                                  flags          = in_arguments_ptr[3].get_u32 ();
    const uint32_t                                  n_rects        = in_arguments_ptr[1].get_u32 ();
    const auto* const                               rects_ptr      = static_cast<const Interception::Hooks::D3D9::D3DRECT*>(in_arguments_ptr[2].get_ptr() );
    std::vector<Interception::Hooks::D3D9::D3DRECT> rect_vec;
    const uint32_t                                  stencil        = in_arguments_ptr[6].get_u32 ();
    const float                                     z              = in_arguments_ptr[5].get_fp32();

    if (rects_ptr != nullptr)
    {
        rect_vec.assign(rects_ptr,
                        rects_ptr + n_rects);

        if (m_placement.is_changed() )
        {
            /* They are in the area of the viewport. */
            const Core::PixelRect area = get_viewport_area();
            const auto            mode = find_area_mode   (area);

            for (auto& rect : rect_vec)
            {
                const RECT asked_rect  = {rect.x1, rect.y1, rect.x2, rect.y2};
                const RECT placed_rect = place_edges(asked_rect,
                                                     mode);

                rect = {placed_rect.left, placed_rect.top, placed_rect.right, placed_rect.bottom};
            }
        }
    }

    for (const auto& eye : {Analysis::Recipe::Eye::LEFT, Analysis::Recipe::Eye::RIGHT})
    {
        if (eye == Analysis::Recipe::Eye::RIGHT)
        {
            const LONG eye_width = static_cast<LONG>(m_side_by_side_target.get_eye_width() );

            for (auto& rect : rect_vec)
            {
                rect.x1 += eye_width;
                rect.x2 += eye_width;
            }
        }

        /* The viewport limits what is cleared. */
        bind_eye(eye);

        const auto* const eye_rects_ptr = (rects_ptr != nullptr) ? rect_vec.data()
                                                                 : nullptr;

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
        /* What is filled is filled for good, and is not copied from there: it always follows the picture. */
        const RECT placed_rect = place_edges(rect,
                                             Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);

        for (const auto& eye : {Analysis::Recipe::Eye::LEFT, Analysis::Recipe::Eye::RIGHT})
        {
            const RECT eye_rect = get_eye_rect(placed_rect,
                                               eye);

            m_functions.color_fill_func_ptr(m_device_ptr,
                                            m_side_by_side_target.get_color_surface_ptr(),
                                           &eye_rect,
                                            color);
        }
    }
    else
    {
        const auto* const eye_surfaces_ptr = m_eye_texture_table.find_surfaces_ptr(surface_ptr);

        if (eye_surfaces_ptr == nullptr)
        {
            m_functions.color_fill_func_ptr(m_device_ptr,
                                            surface_ptr,
                                           &rect,
                                            color);
        }
        else
        {
            const auto& policy      = eye_surfaces_ptr->policy;
            const RECT  scaled_rect = {static_cast<LONG>(policy.scale_extent(rect.left) ),
                                       static_cast<LONG>(policy.scale_extent(rect.top) ),
                                       static_cast<LONG>(policy.scale_extent(rect.right) ),
                                       static_cast<LONG>(policy.scale_extent(rect.bottom) )};

            for (auto* const eye_surface_ptr : eye_surfaces_ptr->surface_ptr_array)
            {
                m_functions.color_fill_func_ptr(m_device_ptr,
                                                eye_surface_ptr,
                                               &scaled_rect,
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

    /* DrawIndexedPrimitive(self, PrimitiveType, ...) and DrawPrimitive(self, PrimitiveType, ...). The size of points is in pixels. */
    if (in_arguments_ptr[1].get_u32() == Interception::Hooks::D3D9::D3DPT_POINTLIST)
    {
        require_unaffected_by_change(Analysis::APIDumpAnalysis::ResolutionHazard::POINT_SIZE_STATES);
    }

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
                                                                 m_placed_state.half_pixel_correction,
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

    m_side_by_side_target.copy_to_back_buffer(m_placement.get_picture() );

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

Analysis::Recipe::ResolutionMode Stereo::ConverterDLL::D3D9EyeRenderer::find_area_mode(const Core::PixelRect& in_area) const
{
    std::string                      error;
    Analysis::Recipe::ResolutionMode result   = Analysis::Recipe::ResolutionMode::FIXED;
    const bool                       is_found = m_mode_finder.find_area_mode(in_area,
                                                                            &result,
                                                                            &error);

    require(is_found,
            error);

    return result;
}

Stereo::Core::ResolutionPolicy Stereo::ConverterDLL::D3D9EyeRenderer::find_texture_policy(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr) const
{
    Core::ResolutionPolicy result = Core::ResolutionPolicy(Core::ResolutionPolicy::get_min_scale() );

    if (m_placement.is_changed() )
    {
        Interception::Hooks::D3D9::D3DSURFACE_DESC description = {};
        std::string                                error;
        Analysis::Recipe::ResolutionMode           mode        = Analysis::Recipe::ResolutionMode::FIXED;

        APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DSURFACE9_GETDESC>(in_surface_ptr,
                                                                                                 Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DSURFACE9_GETDESC)(in_surface_ptr,
                                                                                                                                                                   &description);

        const uint32_t format   = static_cast<uint32_t>(description.Format);
        const bool     is_found = m_mode_finder.find_texture_mode(format,
                                                                  description.Width,
                                                                  description.Height,
                                                                 &mode,
                                                                 &error);

        require(is_found,
                error);

        if (mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE)
        {
            result = m_placement.get_policy();
        }
    }

    return result;
}

uint32_t Stereo::ConverterDLL::D3D9EyeRenderer::get_depth_lag()
{
    return D3D9SceneDepthReader::DEPTH_LAG;
}

Interception::Hooks::D3D9::IDirect3DDevice9* Stereo::ConverterDLL::D3D9EyeRenderer::get_device_ptr() const
{
    return m_device_ptr;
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

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::ConverterDLL::D3D9EyeRenderer::get_picture_surface_ptr() const
{
    return m_side_by_side_target.get_color_surface_ptr();
}

Stereo::Core::PixelRect Stereo::ConverterDLL::D3D9EyeRenderer::get_pixel_rect(const RECT& in_rect)
{
    Core::PixelRect result;

    result.height = static_cast<uint32_t>(in_rect.bottom - in_rect.top);
    result.width  = static_cast<uint32_t>(in_rect.right  - in_rect.left);
    result.x      = static_cast<uint32_t>(in_rect.left);
    result.y      = static_cast<uint32_t>(in_rect.top);

    return result;
}

const Stereo::ConverterDLL::PicturePlacement& Stereo::ConverterDLL::D3D9EyeRenderer::get_placement() const
{
    return m_placement;
}

RECT Stereo::ConverterDLL::D3D9EyeRenderer::get_rect(const Core::PixelRect& in_rect)
{
    return {static_cast<LONG>(in_rect.x),
            static_cast<LONG>(in_rect.y),
            static_cast<LONG>(in_rect.x + in_rect.width),
            static_cast<LONG>(in_rect.y + in_rect.height)};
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

    result.n_eye_textures = m_eye_texture_table.get_n_textures();

    return result;
}

Stereo::Core::PixelRect Stereo::ConverterDLL::D3D9EyeRenderer::get_viewport_area() const
{
    Core::PixelRect result;

    result.height = m_application_state.viewport.Height;
    result.width  = m_application_state.viewport.Width;
    result.x      = m_application_state.viewport.X;
    result.y      = m_application_state.viewport.Y;

    return result;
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
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETFVF:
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
        const bool is_found = m_side_by_side_target.find_back_buffer(m_functions,
                                                                     m_device_ptr,
                                                                    &error);

        require(is_found,
                error);
    }

    plan_placement();

    {
        const uint32_t frame_height = m_placement.get_frame_height();
        const uint32_t frame_width  = m_placement.get_frame_width ();
        const bool     is_created   = m_side_by_side_target.create(frame_width,
                                                                   frame_height,
                                                                  &error);

        require(is_created,
                error);
    }

    if (m_placement.is_changed() )
    {
        constexpr uint32_t BLACK = 0xFF000000;

        /* The application never draws to the bars around its picture. */
        m_functions.color_fill_func_ptr(m_device_ptr,
                                        m_side_by_side_target.get_color_surface_ptr(),
                                        nullptr, /* pRect */
                                        BLACK);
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

            /* The device has what the application has set, and the converter's own for the other of the two. */
            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT:
            {
                m_functions.get_scissor_rect_func_ptr(m_device_ptr,
                                                     &m_application_state.scissor_rect);

                bind_placed_state();

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETVIEWPORT:
            {
                m_functions.get_viewport_func_ptr(m_device_ptr,
                                                 &m_application_state.viewport);

                bind_placed_state();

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
            const auto* const eye_surfaces_ptr = m_eye_texture_table.find_surfaces_ptr(surface_ptr);

            if (m_side_by_side_target.is_back_buffer(surface_ptr) )
            {
                require(is_read,
                        "The application writes to the memory of its back buffer");

                m_side_by_side_target.copy_to_back_buffer(m_placement.get_picture() );
            }

            if (eye_surfaces_ptr != nullptr)
            {
                /* The texture of the application is not kept up to date if the eyes have larger ones. */
                if (eye_surfaces_ptr->policy.is_identity() == false)
                {
                    require_unaffected_by_change(Analysis::APIDumpAnalysis::ResolutionHazard::PIXEL_READBACKS);
                }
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
        {
            /* GetScissorRect(self, pRect) */
            auto* const rect_ptr = get_object_ptr<RECT>(in_arguments_ptr[1]);

            if (rect_ptr != nullptr)
            {
                *rect_ptr = m_application_state.scissor_rect;

                is_call_made = true;
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETTEXTURE:
        {
            m_eye_texture_table.bind_application_textures(m_functions,
                                                          m_device_ptr);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVIEWPORT:
        {
            /* GetViewport(self, pViewport) */
            auto* const viewport_ptr = get_object_ptr<Interception::Hooks::D3D9::D3DVIEWPORT9>(in_arguments_ptr[1]);

            if (viewport_ptr != nullptr)
            {
                *viewport_ptr = m_application_state.viewport;

                is_call_made = true;
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETFVF:
        {
            Analysis::APIDumpAnalysis::ResolutionHazard hazard    = Analysis::APIDumpAnalysis::ResolutionHazard::SCREEN_SPACE_VERTICES;
            const bool                                  is_hazard = Analysis::APIDumpAnalysis::Frontends::D3D9ResolutionHazards::classify(in_function,
                                                                                                                                          in_n_arguments,
                                                                                                                                          in_arguments_ptr,
                                                                                                                                         &hazard);

            if (is_hazard)
            {
                require_unaffected_by_change(hazard);
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETTEXTURE:
        {
            /* SetTexture(self, Stage, pTexture) */
            const bool is_supported = m_eye_texture_table.on_texture_set(in_arguments_ptr[1].get_u32(),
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
            const void* const destination_ptr  = in_arguments_ptr[3].get_ptr();
            const auto* const eye_surfaces_ptr = m_eye_texture_table.find_surfaces_ptr(destination_ptr);
            const bool        is_back_buffer   = m_side_by_side_target.is_back_buffer(destination_ptr);

            require(eye_surfaces_ptr == nullptr &&
                    is_back_buffer   == false,
                    "The application writes from memory to its picture, or to a copy of it");

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATETEXTURE:
        {
            /* UpdateTexture(self, pSourceTexture, pDestinationTexture) */
            const bool has_eye_textures = m_eye_texture_table.has_eye_textures(in_arguments_ptr[2].get_ptr() );

            require(has_eye_textures == false,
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

RECT Stereo::ConverterDLL::D3D9EyeRenderer::place_copy_rect(const RECT&                             in_rect,
                                                            const bool&                             in_is_picture,
                                                            const D3D9EyeTextureTable::EyeSurfaces* in_eye_surfaces_ptr) const
{
    const Core::PixelRect rect   = get_pixel_rect(in_rect);
    RECT                  result = in_rect;

    if (in_is_picture            &&
        m_placement.is_changed() )
    {
        const auto            mode        = find_area_mode        (rect);
        const Core::PixelRect placed_rect = m_placement.place_area(rect,
                                                                   mode);

        result = get_rect(placed_rect);
    }

    if (in_eye_surfaces_ptr != nullptr)
    {
        const Core::PixelRect scaled_rect = in_eye_surfaces_ptr->policy.scale_rect(rect);

        result = get_rect(scaled_rect);
    }

    return result;
}

RECT Stereo::ConverterDLL::D3D9EyeRenderer::place_edges(const RECT&                             in_rect,
                                                        const Analysis::Recipe::ResolutionMode& in_mode) const
{
    RECT result = in_rect;

    if (in_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE)
    {
        result.bottom = static_cast<LONG>(m_placement.place_y(in_rect.bottom) );
        result.left   = static_cast<LONG>(m_placement.place_x(in_rect.left) );
        result.right  = static_cast<LONG>(m_placement.place_x(in_rect.right) );
        result.top    = static_cast<LONG>(m_placement.place_y(in_rect.top) );
    }
    else
    {
        const Core::PixelRect rect        = get_pixel_rect        (in_rect);
        const Core::PixelRect placed_rect = m_placement.place_area(rect,
                                                                   in_mode);

        result = get_rect(placed_rect);
    }

    return result;
}

void Stereo::ConverterDLL::D3D9EyeRenderer::plan_placement()
{
    Interception::Hooks::D3D9::D3DCAPS9 capabilities    = {};
    std::string                         error;
    const uint32_t                      height          = m_side_by_side_target.get_back_buffer_height();
    const bool                          is_target_known = (m_target_height != 0 &&
                                                           m_target_width  != 0);
    uint32_t                            max_extent      = 0;
    uint32_t                            target_height   = m_target_height;
    uint32_t                            target_width    = m_target_width;
    const uint32_t                      width           = m_side_by_side_target.get_back_buffer_width();

    if (is_target_known)
    {
        const HRESULT hresult = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETDEVICECAPS>(m_device_ptr,
                                                                                                                              Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETDEVICECAPS)(m_device_ptr,
                                                                                                                                                                                                     &capabilities);

        require(SUCCEEDED(hresult),
                "The device does not say how large its surfaces can be");

        /* The images of both eyes are next to each other in one surface. */
        const uint32_t max_eye_width = capabilities.MaxTextureWidth / 2;

        max_extent = (std::min)(max_eye_width,
                                static_cast<uint32_t>(capabilities.MaxTextureHeight) );

        if (m_mode_finder.is_enabled() == false)
        {
            m_log_func("The picture is not enlarged: the recipe has no resolution section, which Direct3D 9 applications need for that");

            target_height = 0;
            target_width  = 0;
        }
    }

    const bool is_new = m_placement.plan(width,
                                         height,
                                         target_width,
                                         target_height,
                                         max_extent);

    m_mode_finder.set_asked_size(width,
                                 height);

    if (is_new                   &&
        m_placement.is_changed() )
    {
        const bool can_be_passed_on = m_placement.check_can_be_passed_on(&error);

        require(can_be_passed_on,
                error);

        m_placement.log_sizes("picture",
                              m_log_func);
    }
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
            /* The depth is that of the left eye. */
            Core::PixelRect picture;

            picture.height = m_placed_state.viewport.Height;
            picture.width  = m_placed_state.viewport.Width;
            picture.x      = m_placed_state.viewport.X;
            picture.y      = m_placed_state.viewport.Y;

            m_scene_depth_reader.on_scene_draw(projection,
                                               picture);
        }
    }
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
    m_eye_texture_table.bind_application_textures(m_functions,
                                                  m_device_ptr);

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
    m_placed_state      = PlacedState     ();

    m_eye_texture_table.release  ();
    m_scene_depth_reader.release ();
    m_side_by_side_target.release();
}

void Stereo::ConverterDLL::D3D9EyeRenderer::require(const bool&        in_is_ok,
                                                    const std::string& in_error) const
{
    if (in_is_ok == false)
    {
        m_fail_func(in_error);
    }
}

void Stereo::ConverterDLL::D3D9EyeRenderer::require_unaffected_by_change(const Analysis::APIDumpAnalysis::ResolutionHazard& in_hazard) const
{
    const bool is_changed = m_placement.is_changed();

    if (is_changed)
    {
        m_fail_func(ResolutionHazardGate::describe_refusal(in_hazard) );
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
            const auto* const eye_surfaces_ptr = m_eye_texture_table.find_surfaces_ptr(surface_ptr);
            const bool        is_fixed         = find_texture_policy(surface_ptr).is_identity();

            require(eye_surfaces_ptr == nullptr &&
                    is_fixed,
                    "The application draws into a copy of its picture, or into a texture that is enlarged with the picture");

            bind_eye(Analysis::Recipe::Eye::LEFT);

            m_functions.set_render_target_func_ptr(m_device_ptr,
                                                   index,
                                                   surface_ptr);

            m_is_picture_bound = false;

            /* They are set to all of the new target. */
            m_functions.get_scissor_rect_func_ptr(m_device_ptr,
                                                 &m_application_state.scissor_rect);
            m_functions.get_viewport_func_ptr    (m_device_ptr,
                                                 &m_application_state.viewport);

            bind_placed_state();
        }

        bind_depth_buffer();
    }
    else
    {
        require(surface_ptr == nullptr,
                "The application draws to more than one target at a time");
    }
}

void Stereo::ConverterDLL::D3D9EyeRenderer::set_target_eye_size(const uint32_t& in_width,
                                                                const uint32_t& in_height)
{
    m_target_height = in_height;
    m_target_width  = in_width;
}

bool Stereo::ConverterDLL::D3D9EyeRenderer::stretch_rect(const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    /* StretchRect(self, pSourceSurface, pSourceRect, pDestSurface, pDestRect, Filter) */
    auto* const destination_ptr          = get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[3]);
    const RECT  destination_rect         = get_rect(in_arguments_ptr[4],
                                                    destination_ptr);
    const auto* destination_surfaces_ptr = m_eye_texture_table.find_surfaces_ptr(destination_ptr);
    std::string error;
    const auto  filter                   = static_cast<Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE>(in_arguments_ptr[5].get_u32() );
    const bool  is_destination_picture   = m_side_by_side_target.is_back_buffer(destination_ptr);
    auto* const source_ptr               = get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[1]);
    const RECT  source_rect              = get_rect(in_arguments_ptr[2],
                                                    source_ptr);
    const auto* source_surfaces_ptr      = m_eye_texture_table.find_surfaces_ptr(source_ptr);
    const bool  is_source_picture        = m_side_by_side_target.is_back_buffer(source_ptr);

    /* Whether the eyes have different content in what is read or in what is written. */
    const bool is_result = (destination_surfaces_ptr != nullptr ||
                            is_destination_picture              ||
                            is_source_picture                   ||
                            source_surfaces_ptr      != nullptr);

    if (is_result)
    {
        require(is_destination_picture == false ||
                is_source_picture      == false,
                "The application copies a part of its picture to another part of it");

        if (is_destination_picture   == false   &&
            destination_surfaces_ptr == nullptr)
        {
            const Core::ResolutionPolicy policy = find_texture_policy(destination_ptr);

            destination_surfaces_ptr = m_eye_texture_table.create_surfaces_ptr(m_functions,
                                                                               m_device_ptr,
                                                                               destination_ptr,
                                                                               policy,
                                                                              &error);

            require(destination_surfaces_ptr != nullptr,
                    error);
        }

        const RECT placed_destination_rect = place_copy_rect(destination_rect,
                                                             is_destination_picture,
                                                             destination_surfaces_ptr);
        const RECT placed_source_rect      = place_copy_rect(source_rect,
                                                             is_source_picture,
                                                             source_surfaces_ptr);
        const auto placed_filter           = choose_copy_filter(filter,
                                                                source_rect,
                                                                destination_rect,
                                                                placed_source_rect,
                                                                placed_destination_rect);

        for (const auto& eye : {Analysis::Recipe::Eye::LEFT, Analysis::Recipe::Eye::RIGHT})
        {
            auto*        eye_destination_ptr  = destination_ptr;
            RECT         eye_destination_rect = placed_destination_rect;
            auto*        eye_source_ptr       = source_ptr;
            RECT         eye_source_rect      = placed_source_rect;
            const size_t n_eye                = (eye == Analysis::Recipe::Eye::LEFT) ? 0
                                                                                     : 1;

            if (destination_surfaces_ptr != nullptr)
            {
                eye_destination_ptr = destination_surfaces_ptr->surface_ptr_array[n_eye];
            }

            if (is_destination_picture)
            {
                eye_destination_ptr  = m_side_by_side_target.get_color_surface_ptr();
                eye_destination_rect = get_eye_rect(placed_destination_rect,
                                                    eye);
            }

            if (is_source_picture)
            {
                eye_source_ptr  = m_side_by_side_target.get_color_surface_ptr();
                eye_source_rect = get_eye_rect(placed_source_rect,
                                               eye);
            }

            if (source_surfaces_ptr != nullptr)
            {
                eye_source_ptr = source_surfaces_ptr->surface_ptr_array[n_eye];
            }

            const HRESULT hresult = m_functions.stretch_rect_func_ptr(m_device_ptr,
                                                                      eye_source_ptr,
                                                                     &eye_source_rect,
                                                                      eye_destination_ptr,
                                                                     &eye_destination_rect,
                                                                      placed_filter);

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
