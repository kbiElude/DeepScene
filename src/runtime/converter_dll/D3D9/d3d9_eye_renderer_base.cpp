/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "D3D9/d3d9_eye_renderer_base.h"

#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_resolution_hazards.h"
#include "analysis/recipe/shader_recipe_checker.h"
#include "common/callbacks.h"
#include "common/vtable.h"
#include "D3D9/live_d3d9_call_arguments.h"
#include "resolution_hazard_gate.h"
#include <algorithm>
#include <string.h>

Stereo::ConverterDLL::D3D9EyeRendererBase::D3D9EyeRendererBase(const Analysis::Recipe::Recipe& in_recipe,
                                                               const FailFunc&                 in_fail_func,
                                                               const Core::LogFunc&            in_log_func)
    :m_device_ptr        (nullptr),
     m_fail_func         (in_fail_func),
     m_log_func          (in_log_func),
     m_mode_finder       (in_recipe.picture_resolution),
     m_n_frame           (0),
     m_recipe            (in_recipe),
     m_scene_depth_reader(in_recipe.comfort.measures_depth,
                          in_recipe.comfort.near_fraction),
     m_target_height     (0),
     m_target_width      (0)
{
    m_shader_table.set_edit_set(m_recipe.shader_edit_set);
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::check_new_device() const
{
    std::string error;

    require(m_device_ptr == nullptr,
            "The application makes a second Direct3D 9 device");

    const bool is_recipe_ok = Analysis::Recipe::ShaderRecipeChecker::check(m_recipe,
                                                                          &error);

    require(is_recipe_ok,
            error);
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::check_vertex_format(const uint32_t&                            in_n_arguments,
                                                                    const APIInterceptor::APIFunctionArgument* in_arguments_ptr) const
{
    Analysis::APIDumpAnalysis::ResolutionHazard hazard    = Analysis::APIDumpAnalysis::ResolutionHazard::SCREEN_SPACE_VERTICES;
    const bool                                  is_hazard = Analysis::APIDumpAnalysis::Frontends::D3D9ResolutionHazards::classify(APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETFVF,
                                                                                                                                  in_n_arguments,
                                                                                                                                  in_arguments_ptr,
                                                                                                                                 &hazard);

    if (is_hazard)
    {
        require_unaffected_by_change(hazard);
    }
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::count_draw(const bool& in_is_made_for_each_eye)
{
    if (in_is_made_for_each_eye)
    {
        m_statistics.n_scene_draws++;
    }
    else
    {
        m_statistics.n_single_draws++;
    }
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::create_shader(const APIInterceptor::APIFunction&         in_function,
                                                              const APIInterceptor::APIFunctionArgument* in_arguments_ptr)
{
    /* CreatePixelShader(self, pFunction, ppShader) and CreateVertexShader(self, pFunction, ppShader); the hook adds the code after the arguments. */
    constexpr size_t CODE_ARGUMENT   = 3;
    constexpr size_t SHADER_ARGUMENT = 2;

    const void*           code_ptr           = nullptr;
    std::vector<uint32_t> code_word_vec;
    std::vector<uint32_t> edited_word_vec;
    std::string           error;
    HRESULT               hresult            = 0;
    bool                  is_edited          = false;
    const bool            is_vertex_shader   = (in_function == APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER);
    uint32_t              n_code_bytes       = 0;
    void* const           out_shader_ptr_ptr = const_cast<void*>(in_arguments_ptr[SHADER_ARGUMENT].get_ptr() );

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

        is_edited = m_shader_table.edit_vertex_shader(code_word_vec,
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

        is_edited = m_shader_table.edit_pixel_shader(code_word_vec,
                                                    &edited_word_vec,
                                                    &error);

        require(is_edited,
                error);

        hresult = m_functions.create_pixel_shader_func_ptr(m_device_ptr,
                                                           reinterpret_cast<const DWORD*>(edited_word_vec.data() ),
                                                           pixel_shader_ptr_ptr);

        require(SUCCEEDED(hresult),
                "The device does not take a pixel shader");

        m_shader_table.add_pixel_shader(*pixel_shader_ptr_ptr,
                                        code_word_vec);
    }
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::end_measuring_frame()
{
    std::string error;
    const bool  is_depth_read = m_scene_depth_reader.end_frame(&error);

    require(is_depth_read,
            error);
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::end_measuring_pass(Interception::Hooks::D3D9::IDirect3DTexture9* in_depth_texture_ptr,
                                                                   const uint32_t&                               in_texture_width,
                                                                   const uint32_t&                               in_texture_height,
                                                                   const bool&                                   in_is_depth_unwritten)
{
    std::string error;
    const bool  is_ended = m_scene_depth_reader.end_pass(m_device_ptr,
                                                         in_depth_texture_ptr,
                                                         in_texture_width,
                                                         in_texture_height,
                                                         in_is_depth_unwritten,
                                                        &error);

    require(is_ended,
            error);
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::follow_scene_camera(const Analysis::APIDumpAnalysis::DrawProjection& in_projection,
                                                                    const Core::PixelRect&                           in_picture)
{
    const bool needs_projection = m_scene_depth_reader.needs_projection();

    if (needs_projection)
    {
        m_scene_depth_reader.on_scene_draw(in_projection,
                                           in_picture);
    }
}

Interception::Hooks::D3D9::IDirect3DDevice9* Stereo::ConverterDLL::D3D9EyeRendererBase::get_device_ptr() const
{
    return m_device_ptr;
}

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::ConverterDLL::D3D9EyeRendererBase::get_picture_surface_ptr() const
{
    return m_side_by_side_target.get_color_surface_ptr();
}

const Stereo::ConverterDLL::PicturePlacement& Stereo::ConverterDLL::D3D9EyeRendererBase::get_placement() const
{
    return m_placement;
}

Stereo::ConverterDLL::EyeRendererStatistics Stereo::ConverterDLL::D3D9EyeRendererBase::get_statistics() const
{
    return m_statistics;
}

HRESULT Stereo::ConverterDLL::D3D9EyeRendererBase::make_call(const APIInterceptor::APIFunction&         in_function,
                                                             const APIInterceptor::APIFunctionArgument* in_arguments_ptr) const
{
    HRESULT result = 0;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR:
        {
            /* Clear(self, Count, pRects, Flags, Color, Z, Stencil) */
            const auto* const rects_ptr = static_cast<const Interception::Hooks::D3D9::D3DRECT*>(in_arguments_ptr[2].get_ptr() );

            result = m_functions.clear_func_ptr(m_device_ptr,
                                                in_arguments_ptr[1].get_u32 (),
                                                rects_ptr,
                                                in_arguments_ptr[3].get_u32 (),
                                                in_arguments_ptr[4].get_u32 (),
                                                in_arguments_ptr[5].get_fp32(),
                                                in_arguments_ptr[6].get_u32 () );

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_DRAWINDEXEDPRIMITIVE:
        {
            const auto primitive_type = static_cast<Interception::Hooks::D3D9::D3DPRIMITIVETYPE>(in_arguments_ptr[1].get_u32() );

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
            const auto primitive_type = static_cast<Interception::Hooks::D3D9::D3DPRIMITIVETYPE>(in_arguments_ptr[1].get_u32() );

            result = m_functions.draw_primitive_func_ptr(m_device_ptr,
                                                         primitive_type,
                                                         in_arguments_ptr[2].get_u32(),   /* StartVertex    */
                                                         in_arguments_ptr[3].get_u32() ); /* PrimitiveCount */

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT:
        {
            /* StretchRect(self, pSourceSurface, pSourceRect, pDestSurface, pDestRect, Filter) */
            const LiveD3D9CallArguments arguments(in_arguments_ptr);
            const void*                 destination_rect_ptr = nullptr;
            std::string                 error;
            const void*                 source_rect_ptr      = nullptr;

            const bool is_source_known      = arguments.get_data(2, /* in_n_argument */
                                                                 sizeof(RECT),
                                                                &source_rect_ptr,
                                                                &error);
            const bool is_destination_known = arguments.get_data(4, /* in_n_argument */
                                                                 sizeof(RECT),
                                                                &destination_rect_ptr,
                                                                &error);

            require(is_destination_known &&
                    is_source_known,
                    error);

            const auto  filter          = static_cast<Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE>(in_arguments_ptr[5].get_u32() );
            auto* const destination_ptr = get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[3]);
            auto* const source_ptr      = get_object_ptr<Interception::Hooks::D3D9::IDirect3DSurface9>(in_arguments_ptr[1]);

            result = m_functions.stretch_rect_func_ptr(m_device_ptr,
                                                       source_ptr,
                                                       static_cast<const RECT*>(source_rect_ptr),
                                                       destination_ptr,
                                                       static_cast<const RECT*>(destination_rect_ptr),
                                                       filter);

            break;
        }

        default:
        {
            m_fail_func("The converter does not make this kind of call");

            break;
        }
    }

    return result;
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::make_picture_surface(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr)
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
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::on_post(const APIInterceptor::APIFunction&         in_function,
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

                make_picture_surface(get_object_ptr<Interception::Hooks::D3D9::IDirect3DDevice9>(in_arguments_ptr[DEVICE_ARGUMENT]) );
                on_device_ready     ();

                break;
            }

            case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_RESET:
            {
                make_picture_surface(m_device_ptr);
                on_device_ready     ();

                break;
            }

            default:
            {
                on_call_made(in_function,
                             in_arguments_ptr);

                break;
            }
        }
    }
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::plan_placement()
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

bool Stereo::ConverterDLL::D3D9EyeRendererBase::read_eyes(uint32_t*             out_width_ptr,
                                                          uint32_t*             out_height_ptr,
                                                          std::vector<uint8_t>* out_pixel_u8_vec_ptr) const
{
    *out_height_ptr = m_side_by_side_target.get_eye_height();
    *out_width_ptr  = m_side_by_side_target.get_eye_width() * 2;

    return m_side_by_side_target.read_pixels(out_pixel_u8_vec_ptr);
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::require(const bool&        in_is_ok,
                                                        const std::string& in_error) const
{
    if (in_is_ok == false)
    {
        m_fail_func(in_error);
    }
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::require_unaffected_by_change(const Analysis::APIDumpAnalysis::ResolutionHazard& in_hazard) const
{
    const bool is_changed = m_placement.is_changed();

    if (is_changed)
    {
        m_fail_func(ResolutionHazardGate::describe_refusal(in_hazard) );
    }
}

void Stereo::ConverterDLL::D3D9EyeRendererBase::set_target_eye_size(const uint32_t& in_width,
                                                                    const uint32_t& in_height)
{
    m_target_height = in_height;
    m_target_width  = in_width;
}

Stereo::ConverterDLL::EyeFrameReport Stereo::ConverterDLL::D3D9EyeRendererBase::take_frame_report()
{
    EyeFrameReport result;

    result.depth_lag = D3D9SceneDepthReader::DEPTH_LAG;
    result.has_depth = m_scene_depth_reader.take_frame_depth(&result.depth_range,
                                                             &result.projection_x_scale);
    result.scene_key = get_scene_key();

    return result;
}
