/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_eye_call_repeater.h"

#include "common/vtable.h"

Stereo::D3D9::D3D9EyeCallRepeater::D3D9EyeCallRepeater(const D3D9EditedShaderTable& in_shader_table)
    :m_device_ptr        (nullptr),
     m_has_scene_draw    (false),
     m_is_treatment_known(false),
     m_pixel_shader_ptr  (nullptr),
     m_scissor_rectangle (),
     m_shader_table      (in_shader_table),
     m_vertex_shader_ptr (nullptr),
     m_viewport          ()
{
    /* Stub */
}

Stereo::D3D9::D3D9EyeCallRepeater::~D3D9EyeCallRepeater()
{
    release();
}

void Stereo::D3D9::D3D9EyeCallRepeater::begin_frame(const float& in_eye_separation,
                                                    const float& in_convergence_distance)
{
    m_draw_planner.begin_frame(in_eye_separation,
                               in_convergence_distance);
}

bool Stereo::D3D9::D3D9EyeCallRepeater::bind_depth_buffer(const bool&  in_is_right_bound,
                                                          std::string* out_error_ptr)
{
    bool          is_right_wanted = false;
    bool          result          = true;
    Target* const target_ptr      = m_depth_slot.target_ptr;

    if (target_ptr != nullptr)
    {
        const Core::EyeContent content = m_tracker.get_content(target_ptr->left_surface_ptr);

        is_right_wanted = (in_is_right_bound                             &&
                           content != Core::EyeContent::LEFT_ONLY);
    }

    if (is_right_wanted != m_depth_slot.is_right_bound)
    {
        const auto set_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE>(m_device_ptr,
                                                                                                                                         Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE);

        if (is_right_wanted)
        {
            APIInterceptor::add_object_reference(target_ptr->left_surface_ptr);
        }

        const HRESULT hresult = set_func_ptr(m_device_ptr,
                                             (is_right_wanted) ? target_ptr->right_surface_ptr
                                                               : target_ptr->left_surface_ptr);

        if (is_right_wanted == false)
        {
            APIInterceptor::release_object(target_ptr->left_surface_ptr);
        }

        m_depth_slot.is_right_bound = is_right_wanted;
        result                      = (hresult >= 0);

        if (result == false)
        {
            *out_error_ptr = "The device does not take the depth buffer of an eye.";
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::bind_left_copies(std::string* out_error_ptr)
{
    bool result = true;

    if (m_device_ptr != nullptr)
    {
        result = bind_targets(false, /* in_is_right_bound */
                              out_error_ptr);

        if (result)
        {
            result = bind_textures(Analysis::Recipe::EyeDrawMode::ONCE,
                                   false, /* in_is_right_bound */
                                   out_error_ptr);
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::bind_render_targets(const bool&  in_is_right_bound,
                                                            std::string* out_error_ptr)
{
    bool is_first_changed = false;
    bool result           = true;

    for (uint32_t n_target = 0;
                  n_target < N_RENDER_TARGETS && result;
                ++n_target)
    {
        bool          is_right_wanted = false;
        TargetSlot&   slot            = m_render_target_slot_array.at(n_target);
        Target* const target_ptr      = slot.target_ptr;

        if (target_ptr != nullptr)
        {
            const Core::EyeContent content = m_tracker.get_content(target_ptr->left_surface_ptr);

            is_right_wanted = (in_is_right_bound                             &&
                               content != Core::EyeContent::LEFT_ONLY);
        }

        if (is_right_wanted != slot.is_right_bound)
        {
            const auto set_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETRENDERTARGET>(m_device_ptr,
                                                                                                                                      Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETRENDERTARGET);

            if (is_right_wanted)
            {
                APIInterceptor::add_object_reference(target_ptr->left_surface_ptr);
            }

            const HRESULT hresult = set_func_ptr(m_device_ptr,
                                                 n_target,
                                                 (is_right_wanted) ? target_ptr->right_surface_ptr
                                                                   : target_ptr->left_surface_ptr);

            if (is_right_wanted == false)
            {
                APIInterceptor::release_object(target_ptr->left_surface_ptr);
            }

            is_first_changed    |= (n_target == 0);
            slot.is_right_bound  = is_right_wanted;
            result               = (hresult >= 0);

            if (result == false)
            {
                *out_error_ptr = "The device does not take the render target of an eye.";
            }
        }
    }

    /* The device sets both to all of the target when the first one changes. */
    if (is_first_changed &&
        result)
    {
        const auto    set_scissor_func_ptr  = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETSCISSORRECT>(m_device_ptr,
                                                                                                                                             Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETSCISSORRECT);
        const auto    set_viewport_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVIEWPORT>   (m_device_ptr,
                                                                                                                                             Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVIEWPORT);
        const HRESULT scissor_hresult       = set_scissor_func_ptr (m_device_ptr,
                                                                   &m_scissor_rectangle);
        const HRESULT viewport_hresult      = set_viewport_func_ptr(m_device_ptr,
                                                                   &m_viewport);

        result = (scissor_hresult  >= 0 &&
                  viewport_hresult >= 0);

        if (result == false)
        {
            *out_error_ptr = "The device does not take the viewport of the application for the render target of an eye.";
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::bind_targets(const bool&  in_is_right_bound,
                                                     std::string* out_error_ptr)
{
    bool result = true;

    /* A call for the right eye has made its targets need a right copy. */
    if (in_is_right_bound)
    {
        for (uint32_t n_target = 0;
                      n_target < N_RENDER_TARGETS && result;
                    ++n_target)
        {
            Target* const target_ptr = m_render_target_slot_array.at(n_target).target_ptr;

            if (target_ptr != nullptr)
            {
                const Core::EyeContent content = m_tracker.get_content(target_ptr->left_surface_ptr);

                if (content != Core::EyeContent::LEFT_ONLY)
                {
                    result = m_right_copy_table.create_right_copy(m_device_ptr,
                                                                  target_ptr,
                                                                  out_error_ptr);
                }
            }
        }
    }

    if (result)
    {
        result = bind_render_targets(in_is_right_bound,
                                     out_error_ptr);
    }

    if (result)
    {
        result = bind_depth_buffer(in_is_right_bound,
                                   out_error_ptr);
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::bind_textures(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                                                      const bool&                          in_is_right_bound,
                                                      std::string*                         out_error_ptr)
{
    bool result = true;

    for (uint32_t n_slot = 0;
                  n_slot < N_SAMPLERS && result;
                ++n_slot)
    {
        bool          is_right_wanted = false;
        TextureSlot&  slot            = m_texture_slot_array.at(n_slot);
        Target* const target_ptr      = slot.target_ptr;

        if (in_is_right_bound      &&
            target_ptr != nullptr)
        {
            is_right_wanted = m_tracker.is_right_copy_read(in_draw_mode,
                                                           target_ptr->left_surface_ptr);
        }

        if (is_right_wanted != slot.is_right_bound)
        {
            const uint32_t sampler      = get_sampler_number(n_slot);
            const auto     set_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETTEXTURE>(m_device_ptr,
                                                                                                                                     Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETTEXTURE);

            if (is_right_wanted)
            {
                APIInterceptor::add_object_reference(slot.texture_ptr);
            }

            auto* const   right_texture_ptr = reinterpret_cast<Interception::Hooks::D3D9::IDirect3DBaseTexture9*>(target_ptr->right_texture_ptr);
            const HRESULT hresult           = set_func_ptr(m_device_ptr,
                                                           sampler,
                                                           (is_right_wanted) ? right_texture_ptr
                                                                             : slot.texture_ptr);

            if (is_right_wanted == false)
            {
                APIInterceptor::release_object(slot.texture_ptr);
            }

            slot.is_right_bound = is_right_wanted;
            result              = (hresult >= 0);

            if (result == false)
            {
                *out_error_ptr = "The device does not take the texture of an eye.";
            }
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::check_unrepeated_write(const void*  in_object_ptr,
                                                               std::string* out_error_ptr) const
{
    bool          result     = true;
    const Target* target_ptr = m_right_copy_table.find_target_ptr(in_object_ptr);

    if (target_ptr == nullptr)
    {
        target_ptr = m_right_copy_table.find_texture_target_ptr(in_object_ptr);
    }

    if (target_ptr != nullptr)
    {
        const Core::EyeContent content = m_tracker.get_content(target_ptr->left_surface_ptr);

        result = (content == Core::EyeContent::LEFT_ONLY);
    }

    if (result == false)
    {
        *out_error_ptr = "The application writes to a render target that has a picture for each eye, in a way that cannot be repeated for the right one.";
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::copy_to_right(const Core::EyeWritePlan& in_plan,
                                                      const uint32_t&           in_n_frame,
                                                      std::string*              out_error_ptr)
{
    bool result = true;

    for (const void* surface_ptr : in_plan.copied_target_vec)
    {
        HRESULT       hresult    = 0;
        Target* const target_ptr = m_right_copy_table.find_target_ptr(surface_ptr);

        /* Direct3D 9 copies depth only between whole surfaces of a kind that a driver may refuse, and outside a scene. */
        if (target_ptr->is_depth)
        {
            *out_error_ptr = "A draw of frame "                                                                                                +
                             std::to_string(in_n_frame)                                                                                        +
                             " is made for each eye with a depth buffer of "                                                                   +
                             std::to_string(target_ptr->description.Width)                                                                     +
                             " x "                                                                                                             +
                             std::to_string(target_ptr->description.Height)                                                                    +
                             " pixels that draws made once have written to since it was cleared. The depth of the left eye cannot be copied.";
            result         = false;

            break;
        }

        result = m_right_copy_table.create_right_copy(m_device_ptr,
                                                      target_ptr,
                                                      out_error_ptr);

        if (result == false)
        {
            break;
        }

        const auto copy_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_STRETCHRECT>(m_device_ptr,
                                                                                                                               Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_STRETCHRECT);

        hresult = copy_func_ptr(m_device_ptr,
                                target_ptr->left_surface_ptr,
                                nullptr, /* pSourceRect */
                                target_ptr->right_surface_ptr,
                                nullptr, /* pDestRect   */
                                Interception::Hooks::D3D9::D3DTEXF_NONE);

        if (hresult < 0)
        {
            *out_error_ptr = "The device cannot copy the picture of a render target for the right eye.";
            result         = false;

            break;
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::draw_for_eye(const CallFunction&      in_call_func,
                                                     const Core::EyeDrawPlan& in_plan,
                                                     const bool&              in_has_pixel_shift,
                                                     const bool&              in_is_right_eye,
                                                     std::string*             out_error_ptr)
{
    const size_t   n_eye               = (in_is_right_eye) ? 1
                                                           : 0;
    bool           result              = false;
    const auto     set_vertex_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF>(m_device_ptr,
                                                                                                                                                  Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF);
    const uint32_t shift_register      = m_shader_table.get_shift_register();

    if (bind_targets(in_is_right_eye,
                     out_error_ptr) == false)
    {
        goto end;
    }

    if (bind_textures(in_plan.draw_mode,
                      in_is_right_eye,
                      out_error_ptr) == false)
    {
        goto end;
    }

    if (m_vertex_constant_writer.write(set_vertex_func_ptr,
                                       m_device_ptr,
                                       shift_register,
                                       in_plan.vertex_shift_array.at(n_eye),
                                       Core::HalfPixelCorrection(),
                                       out_error_ptr) == false)
    {
        goto end;
    }

    if (in_has_pixel_shift)
    {
        const uint32_t pixel_shift_register = m_shader_table.get_pixel_shift_register();
        const auto     set_pixel_func_ptr   = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF>(m_device_ptr,
                                                                                                                                                      Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF);

        if (m_pixel_constant_writer.write(set_pixel_func_ptr,
                                          m_device_ptr,
                                          pixel_shift_register,
                                          in_plan.pixel_shift_array.at(n_eye),
                                          Core::HalfPixelCorrection(),
                                          out_error_ptr) == false)
        {
            goto end;
        }
    }

    result = in_call_func();

end:
    return result;
}

Interception::Hooks::D3D9::IDirect3DTexture9* Stereo::D3D9::D3D9EyeCallRepeater::find_depth_texture_ptr(Interception::Hooks::D3D9::D3DSURFACE_DESC* out_description_ptr) const
{
    Interception::Hooks::D3D9::IDirect3DTexture9* result_ptr = nullptr;

    if (m_depth_slot.target_ptr != nullptr)
    {
        *out_description_ptr = m_depth_slot.target_ptr->description;
        result_ptr           = m_depth_slot.target_ptr->left_texture_ptr;
    }

    return result_ptr;
}

void Stereo::D3D9::D3D9EyeCallRepeater::find_written_targets(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                                                             const bool&                          in_is_target_filled)
{
    m_written_target_vec.clear();

    for (uint32_t n_target = 0;
                  n_target < N_RENDER_TARGETS;
                ++n_target)
    {
        const Target* const target_ptr = m_render_target_slot_array.at(n_target).target_ptr;

        if (target_ptr                                  != nullptr &&
            m_write_state.color_mask_array.at(n_target) != 0)
        {
            const bool          is_read      = is_target_read   (*target_ptr);
            const bool          is_replacing = is_draw_replacing(n_target);
            Core::WrittenTarget written_target;

            /* An effect that changes a picture in place needs the old picture of each eye. */
            const bool is_old_picture_needed = (is_read                                                   &&
                                                in_draw_mode == Analysis::Recipe::EyeDrawMode::EACH_EYE);

            written_target.is_replaced = (in_is_target_filled            &&
                                          is_old_picture_needed == false &&
                                          is_replacing);
            written_target.target_ptr  = target_ptr->left_surface_ptr;

            m_written_target_vec.push_back(written_target);
        }
    }

    if (m_depth_slot.target_ptr != nullptr)
    {
        const bool is_depth_written = (m_write_state.is_depth_test_enabled  != FALSE &&
                                       m_write_state.is_depth_write_enabled != FALSE);

        if (is_depth_written                          ||
            m_write_state.is_stencil_enabled != FALSE)
        {
            Core::WrittenTarget written_target;

            written_target.target_ptr = m_depth_slot.target_ptr->left_surface_ptr;

            m_written_target_vec.push_back(written_target);
        }
    }
}

Analysis::Recipe::DrawTarget Stereo::D3D9::D3D9EyeCallRepeater::get_draw_target() const
{
    const Target* const          color_target_ptr = m_render_target_slot_array.at(0).target_ptr;
    Analysis::Recipe::DrawTarget result;

    if (m_depth_slot.target_ptr != nullptr)
    {
        result.depth_format = static_cast<uint32_t>(m_depth_slot.target_ptr->description.Format);
    }

    if (color_target_ptr != nullptr)
    {
        result.format = static_cast<uint32_t>(color_target_ptr->description.Format);
        result.height = color_target_ptr->description.Height;
        result.width  = color_target_ptr->description.Width;
    }

    return result;
}

Interception::Hooks::D3D9::IDirect3DSurface9* Stereo::D3D9::D3D9EyeCallRepeater::get_eye_surface_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr,
                                                                                                     const Analysis::Recipe::Eye&                  in_eye) const
{
    Interception::Hooks::D3D9::IDirect3DSurface9* result_ptr = in_surface_ptr;
    const Target* const                           target_ptr = m_right_copy_table.find_target_ptr(in_surface_ptr);

    if (target_ptr != nullptr                       &&
        in_eye     == Analysis::Recipe::Eye::RIGHT)
    {
        const Core::EyeContent content = m_tracker.get_content(in_surface_ptr);

        if (content != Core::EyeContent::LEFT_ONLY)
        {
            result_ptr = target_ptr->right_surface_ptr;
        }
    }

    return result_ptr;
}

uint32_t Stereo::D3D9::D3D9EyeCallRepeater::get_n_right_copies() const
{
    return m_right_copy_table.get_n_right_copies();
}

uint32_t Stereo::D3D9::D3D9EyeCallRepeater::get_sampler_index(const uint32_t& in_sampler)
{
    constexpr uint32_t FIRST_SPECIAL_SAMPLER = 256; /* D3DDMAPSAMPLER; the four of the vertex shader follow */
    constexpr uint32_t N_PIXEL_SAMPLERS      = 16;
    constexpr uint32_t N_SPECIAL_SAMPLERS    = N_SAMPLERS - N_PIXEL_SAMPLERS;

    uint32_t result = N_SAMPLERS;

    if (in_sampler < N_PIXEL_SAMPLERS)
    {
        result = in_sampler;
    }
    else
    if (in_sampler >= FIRST_SPECIAL_SAMPLER                      &&
        in_sampler <  FIRST_SPECIAL_SAMPLER + N_SPECIAL_SAMPLERS)
    {
        result = in_sampler - FIRST_SPECIAL_SAMPLER + N_PIXEL_SAMPLERS;
    }

    return result;
}

uint32_t Stereo::D3D9::D3D9EyeCallRepeater::get_sampler_number(const uint32_t& in_n_slot)
{
    constexpr uint32_t FIRST_SPECIAL_SAMPLER = 256;
    constexpr uint32_t N_PIXEL_SAMPLERS      = 16;

    return (in_n_slot < N_PIXEL_SAMPLERS) ? in_n_slot
                                          : in_n_slot - N_PIXEL_SAMPLERS + FIRST_SPECIAL_SAMPLER;
}

Stereo::D3D9::D3D9EyeCallRepeater::Target* Stereo::D3D9::D3D9EyeCallRepeater::get_target_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr)
{
    Target* result_ptr = m_right_copy_table.find_target_ptr(in_surface_ptr);

    if (result_ptr == nullptr)
    {
        result_ptr = m_right_copy_table.get_target_ptr(in_surface_ptr);

        /* The application can have bound the texture before it drew to it for the first time. */
        if (result_ptr->left_texture_ptr != nullptr)
        {
            for (auto& slot : m_texture_slot_array)
            {
                const void* const texture_ptr = slot.texture_ptr;

                if (texture_ptr == result_ptr->left_texture_ptr)
                {
                    slot.target_ptr = result_ptr;
                }
            }
        }
    }

    return result_ptr;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::is_draw_replacing(const uint32_t& in_n_target) const
{
    constexpr DWORD ALL_CHANNELS          = 0xF;
    constexpr DWORD DEPTH_FUNCTION_ALWAYS = 8; /* D3DCMP_ALWAYS */

    const bool    is_depth_passed = (m_write_state.is_depth_test_enabled == FALSE                 ||
                                     m_write_state.depth_function        == DEPTH_FUNCTION_ALWAYS);
    const Target& target          = *m_render_target_slot_array.at(in_n_target).target_ptr;
    const bool    is_reached      = is_target_reached(target);

    return (is_depth_passed                                                            &&
            is_reached                                                                 &&
            m_write_state.color_mask_array.at(in_n_target) == ALL_CHANNELS             &&
            m_write_state.is_alpha_blend_enabled           == FALSE                    &&
            m_write_state.is_alpha_test_enabled            == FALSE                    &&
            m_write_state.is_stencil_enabled               == FALSE);
}

bool Stereo::D3D9::D3D9EyeCallRepeater::is_target_reached(const Target& in_target) const
{
    const LONG height              = static_cast<LONG>(in_target.description.Height);
    const LONG width               = static_cast<LONG>(in_target.description.Width);
    const bool is_viewport_all     = (m_viewport.X      == 0                            &&
                                      m_viewport.Y      == 0                            &&
                                      m_viewport.Height >= in_target.description.Height &&
                                      m_viewport.Width  >= in_target.description.Width);
    const bool is_rectangle_all    = (m_scissor_rectangle.left   <= 0      &&
                                      m_scissor_rectangle.top    <= 0      &&
                                      m_scissor_rectangle.bottom >= height &&
                                      m_scissor_rectangle.right  >= width);
    const bool is_scissor_harmless = (m_write_state.is_scissor_test_enabled == FALSE ||
                                      is_rectangle_all);

    return (is_scissor_harmless &&
            is_viewport_all);
}

bool Stereo::D3D9::D3D9EyeCallRepeater::is_target_read(const Target& in_target) const
{
    bool result = false;

    for (const auto& slot : m_texture_slot_array)
    {
        if (slot.target_ptr == &in_target)
        {
            result = true;

            break;
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::make_clear(const CallFunction& in_call_func,
                                                   const uint32_t&     in_n_rectangles,
                                                   const DWORD&        in_flags,
                                                   std::string*        out_error_ptr)
{
    constexpr DWORD ALL_CHANNELS = 0xF;

    Core::EyeWritePlan plan;
    bool               result = false;

    m_written_target_vec.clear();

    if ((in_flags & Interception::Hooks::D3D9::D3DCLEAR_TARGET) != 0)
    {
        for (uint32_t n_target = 0;
                      n_target < N_RENDER_TARGETS;
                    ++n_target)
        {
            const Target* const target_ptr = m_render_target_slot_array.at(n_target).target_ptr;

            if (target_ptr != nullptr)
            {
                const bool          is_reached     = is_target_reached(*target_ptr);
                Core::WrittenTarget written_target;

                written_target.is_replaced = (is_reached                                                  &&
                                              in_n_rectangles                             == 0            &&
                                              m_write_state.color_mask_array.at(n_target) == ALL_CHANNELS);
                written_target.target_ptr  = target_ptr->left_surface_ptr;

                m_written_target_vec.push_back(written_target);
            }
        }
    }

    if ((in_flags & (Interception::Hooks::D3D9::D3DCLEAR_STENCIL | Interception::Hooks::D3D9::D3DCLEAR_ZBUFFER) ) != 0 &&
        m_depth_slot.target_ptr                                                                                   != nullptr)
    {
        const auto          depth_format       = m_depth_slot.target_ptr->description.Format;
        const bool          is_depth_cleared   = ( (in_flags & Interception::Hooks::D3D9::D3DCLEAR_ZBUFFER) != 0);
        const bool          is_reached         = is_target_reached(*m_depth_slot.target_ptr);
        const bool          is_without_stencil = (depth_format == Interception::Hooks::D3D9::D3DFMT_D16           ||
                                                  depth_format == Interception::Hooks::D3D9::D3DFMT_D16_LOCKABLE  ||
                                                  depth_format == Interception::Hooks::D3D9::D3DFMT_D24X8         ||
                                                  depth_format == Interception::Hooks::D3D9::D3DFMT_D32           ||
                                                  depth_format == Interception::Hooks::D3D9::D3DFMT_D32F_LOCKABLE);
        const bool          is_stencil_cleared = ( (in_flags & Interception::Hooks::D3D9::D3DCLEAR_STENCIL) != 0 ||
                                                   is_without_stencil);
        Core::WrittenTarget written_target;

        written_target.is_replaced = (is_depth_cleared     &&
                                      is_reached           &&
                                      is_stencil_cleared   &&
                                      in_n_rectangles == 0);
        written_target.target_ptr  = m_depth_slot.target_ptr->left_surface_ptr;

        m_written_target_vec.push_back(written_target);
    }

    plan = m_tracker.plan_clear(m_written_target_vec);

    if (plan.is_made_twice)
    {
        if (bind_targets(true, /* in_is_right_bound */
                         out_error_ptr) == false)
        {
            goto end;
        }

        if (in_call_func() == false)
        {
            goto end;
        }
    }

    if (bind_targets(false, /* in_is_right_bound */
                     out_error_ptr) == false)
    {
        goto end;
    }

    result = in_call_func();

end:
    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::make_copy(const CallFunction&                                    in_call_func,
                                                  Interception::Hooks::D3D9::IDirect3DSurface9*          in_source_ptr,
                                                  const RECT*                                            in_source_rectangle_ptr,
                                                  Interception::Hooks::D3D9::IDirect3DSurface9*          in_destination_ptr,
                                                  const RECT*                                            in_destination_rectangle_ptr,
                                                  const Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE& in_filter,
                                                  const uint32_t&                                        in_n_frame,
                                                  std::string*                                           out_error_ptr)
{
    Target* const       destination_ptr = get_target_ptr(in_destination_ptr);
    Core::WrittenTarget written_target;
    Core::EyeWritePlan  plan;
    bool                result          = false;
    Target* const       source_ptr      = get_target_ptr(in_source_ptr);

    written_target.is_replaced = (in_destination_rectangle_ptr == nullptr);
    written_target.target_ptr  = in_destination_ptr;

    if (in_destination_rectangle_ptr != nullptr)
    {
        const LONG height = static_cast<LONG>(destination_ptr->description.Height);
        const LONG width  = static_cast<LONG>(destination_ptr->description.Width);

        written_target.is_replaced = (in_destination_rectangle_ptr->left   <= 0      &&
                                      in_destination_rectangle_ptr->top    <= 0      &&
                                      in_destination_rectangle_ptr->bottom >= height &&
                                      in_destination_rectangle_ptr->right  >= width);
    }

    plan = m_tracker.plan_copy(in_source_ptr,
                               written_target);

    if (copy_to_right(plan,
                      in_n_frame,
                      out_error_ptr) == false)
    {
        goto end;
    }

    if (plan.is_made_twice)
    {
        const auto             copy_func_ptr  = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_STRETCHRECT>(m_device_ptr,
                                                                                                                                            Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_STRETCHRECT);
        const Core::EyeContent source_content = m_tracker.get_content(in_source_ptr);

        if (m_right_copy_table.create_right_copy(m_device_ptr,
                                                 destination_ptr,
                                                 out_error_ptr) == false)
        {
            goto end;
        }

        const HRESULT hresult = copy_func_ptr(m_device_ptr,
                                              (source_content == Core::EyeContent::OWN_PICTURES) ? source_ptr->right_surface_ptr
                                                                                                 : in_source_ptr,
                                              in_source_rectangle_ptr,
                                              destination_ptr->right_surface_ptr,
                                              in_destination_rectangle_ptr,
                                              in_filter);

        if (hresult < 0)
        {
            *out_error_ptr = "The device cannot repeat a copy of the application for the right eye.";

            goto end;
        }
    }

    result = in_call_func();

end:
    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::make_draw(const CallFunction& in_call_func,
                                                  const uint32_t&     in_n_frame,
                                                  std::string*        out_error_ptr)
{
    Core::EyeDrawPlanner::Draw                 draw;
    Core::EyeDrawPlan                          draw_plan;
    bool                                       has_pixel_shift  = false;
    bool                                       is_right_first   = false;
    const Analysis::Recipe::EditedPixelShader* pixel_shader_ptr = nullptr;
    bool                                       result           = false;
    Core::EyeWritePlan                         write_plan;

    if (m_shader_table.find_listed_pixel_shader(m_pixel_shader_ptr,
                                                in_n_frame,
                                               &pixel_shader_ptr,
                                                out_error_ptr) == false)
    {
        goto end;
    }

    if (m_is_treatment_known == false)
    {
        m_is_treatment_known = m_shader_table.decide_treatment(m_vertex_shader_ptr,
                                                               m_pixel_shader_ptr,
                                                               in_n_frame,
                                                              &m_draw_treatment,
                                                               out_error_ptr);

        if (m_is_treatment_known == false)
        {
            goto end;
        }
    }

    draw.is_shifted            = m_draw_treatment.is_shifted;
    draw.pixel_shader_ptr      = pixel_shader_ptr;
    draw.projection_matrix_ptr = m_shader_table.find_projection_matrix_ptr(m_vertex_shader_ptr);
    draw.target                = get_draw_target();

    if (m_draw_planner.plan(draw,
                           &draw_plan,
                            out_error_ptr) == false)
    {
        goto end;
    }

    if (draw_plan.has_projection)
    {
        m_has_scene_draw        = true;
        m_scene_draw_projection = draw_plan.projection;
    }

    has_pixel_shift = (pixel_shader_ptr->edit_vec.empty() == false);

    find_written_targets(draw_plan.draw_mode,
                         pixel_shader_ptr->is_target_filled);

    write_plan = m_tracker.plan_draw(draw_plan.draw_mode,
                                     m_written_target_vec);

    if (copy_to_right(write_plan,
                      in_n_frame,
                      out_error_ptr) == false)
    {
        goto end;
    }

    /* The eyes do not depend on each other, so the one whose targets are bound goes first. */
    is_right_first = (write_plan.is_made_twice                          &&
                      m_render_target_slot_array.at(0).is_right_bound);

    if (is_right_first)
    {
        if (draw_for_eye(in_call_func,
                         draw_plan,
                         has_pixel_shift,
                         true, /* in_is_right_eye */
                         out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (draw_for_eye(in_call_func,
                     draw_plan,
                     has_pixel_shift,
                     false, /* in_is_right_eye */
                     out_error_ptr) == false)
    {
        goto end;
    }

    if (write_plan.is_made_twice &&
        is_right_first == false)
    {
        if (draw_for_eye(in_call_func,
                         draw_plan,
                         has_pixel_shift,
                         true, /* in_is_right_eye */
                         out_error_ptr) == false)
        {
            goto end;
        }
    }

    result = true;

end:
    return result;
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_constants_set(const Analysis::Recipe::ShaderBinding& in_first_binding,
                                                         const uint32_t&                        in_n_constants,
                                                         const float*                           in_data_ptr)
{
    m_draw_planner.on_constants_set(in_first_binding,
                                    in_n_constants,
                                    in_data_ptr);
}

bool Stereo::D3D9::D3D9EyeCallRepeater::on_depth_buffer_set(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr,
                                                            std::string*                                  out_error_ptr)
{
    bool    result     = true;
    Target* target_ptr = nullptr;

    if (m_depth_slot.is_right_bound)
    {
        APIInterceptor::release_object(m_depth_slot.target_ptr->left_surface_ptr);
    }

    m_depth_slot = TargetSlot();

    if (in_surface_ptr != nullptr)
    {
        target_ptr = get_target_ptr(in_surface_ptr);

        /* Made before it is needed, so that clears go to both: depth cannot be copied later. */
        if (target_ptr->right_surface_ptr == nullptr)
        {
            result = m_right_copy_table.create_right_copy(m_device_ptr,
                                                          target_ptr,
                                                          out_error_ptr);

            if (result)
            {
                m_tracker.on_right_copy_made(in_surface_ptr);
            }
        }

        m_depth_slot.target_ptr = target_ptr;
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::on_device_reset(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                        std::string*                                 out_error_ptr)
{
    /* What a draw can write depends on these. */
    static constexpr std::array<Interception::Hooks::D3D9::D3DRENDERSTATETYPE, 11> FOLLOWED_STATES =
    {
        Interception::Hooks::D3D9::D3DRS_ALPHABLENDENABLE,
        Interception::Hooks::D3D9::D3DRS_ALPHATESTENABLE,
        Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE,
        Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE1,
        Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE2,
        Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE3,
        Interception::Hooks::D3D9::D3DRS_SCISSORTESTENABLE,
        Interception::Hooks::D3D9::D3DRS_STENCILENABLE,
        Interception::Hooks::D3D9::D3DRS_ZENABLE,
        Interception::Hooks::D3D9::D3DRS_ZFUNC,
        Interception::Hooks::D3D9::D3DRS_ZWRITEENABLE
    };

    const auto get_depth_buffer_func_ptr  = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE>(in_device_ptr,
                                                                                                                                                   Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETDEPTHSTENCILSURFACE);
    const auto get_render_state_func_ptr  = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETRENDERSTATE>        (in_device_ptr,
                                                                                                                                                   Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETRENDERSTATE);
    const auto get_render_target_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_GETRENDERTARGET>       (in_device_ptr,
                                                                                                                                                   Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_GETRENDERTARGET);

    Interception::Hooks::D3D9::IDirect3DSurface9* depth_buffer_ptr  = nullptr;
    HRESULT                                       hresult           = 0;
    Interception::Hooks::D3D9::IDirect3DSurface9* render_target_ptr = nullptr;
    bool                                          result            = false;

    release();

    m_device_ptr = in_device_ptr;

    for (const auto& state : FOLLOWED_STATES)
    {
        DWORD value = 0;

        get_render_state_func_ptr(in_device_ptr,
                                  state,
                                 &value);

        on_render_state_set(state,
                            value);
    }

    hresult = get_render_target_func_ptr(in_device_ptr,
                                         0, /* RenderTargetIndex */
                                        &render_target_ptr);

    if (hresult           <  0       ||
        render_target_ptr == nullptr)
    {
        *out_error_ptr = "A new device has no render target.";

        goto end;
    }

    /* This sets the viewport and the scissor rectangle, too. */
    on_render_target_set(0, /* in_n_target */
                         render_target_ptr);

    /* Fails if the application asked for a device without a depth buffer. */
    hresult = get_depth_buffer_func_ptr(in_device_ptr,
                                       &depth_buffer_ptr);

    if (hresult          <  0       ||
        depth_buffer_ptr == nullptr)
    {
        result = true;
    }
    else
    {
        result = on_depth_buffer_set(depth_buffer_ptr,
                                     out_error_ptr);
    }

end:
    if (depth_buffer_ptr != nullptr)
    {
        APIInterceptor::release_object(depth_buffer_ptr);
    }

    if (render_target_ptr != nullptr)
    {
        APIInterceptor::release_object(render_target_ptr);
    }

    return result;
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_pixel_shader_set(const void* in_shader_ptr)
{
    m_is_treatment_known = (m_is_treatment_known                &&
                            m_pixel_shader_ptr == in_shader_ptr);
    m_pixel_shader_ptr   = in_shader_ptr;
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_render_state_set(const Interception::Hooks::D3D9::D3DRENDERSTATETYPE& in_state,
                                                            const DWORD&                                         in_value)
{
    switch (in_state)
    {
        case Interception::Hooks::D3D9::D3DRS_ALPHABLENDENABLE:
        {
            m_write_state.is_alpha_blend_enabled = in_value;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_ALPHATESTENABLE:
        {
            m_write_state.is_alpha_test_enabled = in_value;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE:
        {
            m_write_state.color_mask_array.at(0) = in_value;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE1:
        {
            m_write_state.color_mask_array.at(1) = in_value;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE2:
        {
            m_write_state.color_mask_array.at(2) = in_value;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE3:
        {
            m_write_state.color_mask_array.at(3) = in_value;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_SCISSORTESTENABLE:
        {
            m_write_state.is_scissor_test_enabled = in_value;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_STENCILENABLE:
        {
            m_write_state.is_stencil_enabled = in_value;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_ZENABLE:
        {
            m_write_state.is_depth_test_enabled = in_value;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_ZFUNC:
        {
            m_write_state.depth_function = in_value;

            break;
        }

        case Interception::Hooks::D3D9::D3DRS_ZWRITEENABLE:
        {
            m_write_state.is_depth_write_enabled = in_value;

            break;
        }

        default:
        {
            /* Does not say what a draw writes. */
            break;
        }
    }
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_render_target_set(const uint32_t&                               in_n_target,
                                                             Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr)
{
    if (in_n_target < N_RENDER_TARGETS)
    {
        TargetSlot& slot = m_render_target_slot_array.at(in_n_target);

        if (slot.is_right_bound)
        {
            APIInterceptor::release_object(slot.target_ptr->left_surface_ptr);
        }

        slot = TargetSlot();

        if (in_surface_ptr != nullptr)
        {
            slot.target_ptr = get_target_ptr(in_surface_ptr);

            /* The device does this, too. */
            if (in_n_target == 0)
            {
                const auto& description = slot.target_ptr->description;

                m_scissor_rectangle = RECT();
                m_viewport          = Interception::Hooks::D3D9::D3DVIEWPORT9();

                m_scissor_rectangle.bottom = static_cast<LONG>(description.Height);
                m_scissor_rectangle.right  = static_cast<LONG>(description.Width);
                m_viewport.Height          = description.Height;
                m_viewport.MaxZ            = 1.0f;
                m_viewport.Width           = description.Width;
            }
        }
    }
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_scissor_set(const RECT& in_rectangle)
{
    m_scissor_rectangle = in_rectangle;
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_surface_created(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr)
{
    m_right_copy_table.forget(in_surface_ptr);
    m_tracker.forget         (in_surface_ptr);
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_texture_created(Interception::Hooks::D3D9::IDirect3DTexture9* in_texture_ptr)
{
    const auto                                    get_surface_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETSURFACELEVEL>(in_texture_ptr,
                                                                                                                                                                          Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL);
    const Target*                                 old_target_ptr       = m_right_copy_table.find_texture_target_ptr(in_texture_ptr);
    Interception::Hooks::D3D9::IDirect3DSurface9* surface_ptr          = nullptr;
    const HRESULT                                 hresult              = get_surface_func_ptr(in_texture_ptr,
                                                                                              0, /* Level */
                                                                                             &surface_ptr);

    if (old_target_ptr != nullptr)
    {
        on_surface_created(old_target_ptr->left_surface_ptr);
    }

    if (hresult     >= 0       &&
        surface_ptr != nullptr)
    {
        on_surface_created(surface_ptr);

        APIInterceptor::release_object(surface_ptr);
    }
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_texture_set(const uint32_t&                                   in_sampler,
                                                       Interception::Hooks::D3D9::IDirect3DBaseTexture9* in_texture_ptr)
{
    const uint32_t n_slot = get_sampler_index(in_sampler);

    if (n_slot < N_SAMPLERS)
    {
        TextureSlot& slot = m_texture_slot_array.at(n_slot);

        if (slot.is_right_bound)
        {
            APIInterceptor::release_object(slot.texture_ptr);
        }

        slot             = TextureSlot();
        slot.target_ptr  = m_right_copy_table.find_texture_target_ptr(in_texture_ptr);
        slot.texture_ptr = in_texture_ptr;
    }
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_vertex_shader_set(const void* in_shader_ptr)
{
    m_is_treatment_known = (m_is_treatment_known                 &&
                            m_vertex_shader_ptr == in_shader_ptr);
    m_vertex_shader_ptr  = in_shader_ptr;
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_viewport_set(const Interception::Hooks::D3D9::D3DVIEWPORT9& in_viewport)
{
    m_viewport = in_viewport;
}

void Stereo::D3D9::D3D9EyeCallRepeater::release()
{
    std::string error;

    /* A reset fails while a copy is bound. There is nobody to tell of an error: what comes next fails if this did. */
    bind_left_copies(&error);

    m_draw_planner.reset           ();
    m_pixel_constant_writer.forget ();
    m_right_copy_table.release     ();
    m_tracker.clear                ();
    m_vertex_constant_writer.forget();

    m_depth_slot         = TargetSlot();
    m_device_ptr         = nullptr;
    m_has_scene_draw     = false;
    m_is_treatment_known = false;
    m_pixel_shader_ptr   = nullptr;
    m_vertex_shader_ptr  = nullptr;
    m_write_state        = WriteState();

    m_render_target_slot_array.fill(TargetSlot() );
    m_texture_slot_array.fill      (TextureSlot() );
}

void Stereo::D3D9::D3D9EyeCallRepeater::set_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set)
{
    m_draw_planner.set_edit_set(in_edit_set);
}

bool Stereo::D3D9::D3D9EyeCallRepeater::take_scene_draw(Analysis::APIDumpAnalysis::DrawProjection* out_projection_ptr,
                                                        Core::PixelRect*                           out_picture_ptr)
{
    const bool result = m_has_scene_draw;

    if (result)
    {
        out_picture_ptr->height = m_viewport.Height;
        out_picture_ptr->width  = m_viewport.Width;
        out_picture_ptr->x      = m_viewport.X;
        out_picture_ptr->y      = m_viewport.Y;

        *out_projection_ptr = m_scene_draw_projection;
    }

    m_has_scene_draw = false;

    return result;
}
