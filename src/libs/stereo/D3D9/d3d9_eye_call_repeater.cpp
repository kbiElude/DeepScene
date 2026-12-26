/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_eye_call_repeater.h"

#include "common/vtable.h"
#include "stereo/D3D9/d3d9_rect_converter.h"

Stereo::D3D9::D3D9EyeCallRepeater::D3D9EyeCallRepeater(const D3D9EditedShaderTable& in_shader_table)
    :m_device_ptr        (nullptr),
     m_draw_area_mode    (Analysis::Recipe::ResolutionMode::FIXED),
     m_has_scene_depth   (false),
     m_has_scene_draw    (false),
     m_is_treatment_known(false),
     m_pixel_shader_ptr  (nullptr),
     m_scene_draw_mode   (Analysis::Recipe::ResolutionMode::FIXED),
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
    end_depth_pass();

    m_draw_planner.begin_frame(in_eye_separation,
                               in_convergence_distance);
}

bool Stereo::D3D9::D3D9EyeCallRepeater::bind_application_objects(std::string* out_error_ptr)
{
    bool result = true;

    if (m_device_ptr != nullptr)
    {
        result = bind_targets(TargetCopyId(),
                              out_error_ptr);

        if (result)
        {
            const auto set_texture_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETTEXTURE>(m_device_ptr,
                                                                                                                                         Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETTEXTURE);

            result = m_texture_binder.bind_application_textures(set_texture_func_ptr,
                                                                m_device_ptr,
                                                                out_error_ptr);
        }

        if (result)
        {
            const auto write_vec = m_draw_planner.take_application_constants();

            result = write_constants(write_vec,
                                     out_error_ptr);
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::bind_depth_buffer(const TargetCopyId& in_copy_id,
                                                          std::string*        out_error_ptr)
{
    bool                result     = true;
    const Target* const target_ptr = m_depth_slot.get_target_ptr();

    if (target_ptr != nullptr)
    {
        const TargetCopyId copy_id      = find_written_copy_id(*target_ptr,
                                                               in_copy_id);
        const auto         set_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE>(m_device_ptr,
                                                                                                                                                 Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETDEPTHSTENCILSURFACE);

        const auto set_depth_buffer_func = [&](const D3D9EyeTargetTable::CopyObjects& in_objects)
        {
            return set_func_ptr(m_device_ptr,
                                in_objects.surface_ptr);
        };

        result = m_depth_slot.bind(copy_id,
                                   set_depth_buffer_func);

        if (result == false)
        {
            *out_error_ptr = "The device does not take the depth buffer of an eye.";
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::bind_render_targets(const TargetCopyId& in_copy_id,
                                                            std::string*        out_error_ptr)
{
    bool       is_first_changed = false;
    bool       result           = true;
    const auto set_func_ptr     = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETRENDERTARGET>(m_device_ptr,
                                                                                                                                  Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETRENDERTARGET);

    for (uint32_t n_target = 0;
                  n_target < N_RENDER_TARGETS && result;
                ++n_target)
    {
        D3D9TargetCopySlot& slot       = m_render_target_slot_array.at(n_target);
        const Target* const target_ptr = slot.get_target_ptr();

        if (target_ptr != nullptr)
        {
            const TargetCopyId copy_id    = find_written_copy_id(*target_ptr,
                                                                 in_copy_id);
            const bool         is_changed = ((copy_id == slot.get_bound_copy_id() ) == false);

            const auto set_render_target_func = [&](const D3D9EyeTargetTable::CopyObjects& in_objects)
            {
                return set_func_ptr(m_device_ptr,
                                    n_target,
                                    in_objects.surface_ptr);
            };

            is_first_changed |= (is_changed     &&
                                 n_target == 0);

            result = slot.bind(copy_id,
                               set_render_target_func);

            if (result == false)
            {
                *out_error_ptr = "The device does not take the render target of an eye.";
            }
        }
    }

    /* The device sets the viewport and the scissor rectangle to all of the target when the first one changes. */
    if (result)
    {
        const bool is_other_size = (in_copy_id.resolution_mode != m_draw_area_mode);

        if (is_first_changed ||
            is_other_size)
        {
            result = set_draw_area(in_copy_id.resolution_mode,
                                   out_error_ptr);
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::bind_targets(const TargetCopyId& in_copy_id,
                                                     std::string*        out_error_ptr)
{
    bool result = true;

    if (in_copy_id.is_of_application() == false)
    {
        result = create_bound_copies(in_copy_id,
                                     out_error_ptr);
    }

    if (result)
    {
        result = bind_render_targets(in_copy_id,
                                     out_error_ptr);
    }

    if (result)
    {
        result = bind_depth_buffer(in_copy_id,
                                   out_error_ptr);
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::bind_textures(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                                                      const TargetCopyId&                  in_copy_id,
                                                      std::string*                         out_error_ptr)
{
    const bool is_enlarged          = is_picture_enlarged();
    const bool is_for_right_eye     = (in_copy_id.eye == Analysis::Recipe::Eye::RIGHT);
    const auto set_texture_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETTEXTURE>(m_device_ptr,
                                                                                                                                 Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETTEXTURE);

    const auto find_copy_func = [&](const Target& in_target)
    {
        TargetCopyId      copy_id;
        const void* const surface_ptr = in_target.get_application_surface_ptr();

        if (is_for_right_eye)
        {
            const bool is_right_copy_read = m_content_tracker.is_right_copy_read(in_draw_mode,
                                                                                 surface_ptr);

            copy_id.eye = (is_right_copy_read) ? Analysis::Recipe::Eye::RIGHT
                                               : Analysis::Recipe::Eye::LEFT;
        }

        if (is_enlarged)
        {
            copy_id.resolution_mode = m_size_tracker.find_read_version(in_copy_id.resolution_mode,
                                                                       surface_ptr);
        }

        return copy_id;
    };

    return m_texture_binder.bind(set_texture_func_ptr,
                                 m_device_ptr,
                                 find_copy_func,
                                 out_error_ptr);
}

bool Stereo::D3D9::D3D9EyeCallRepeater::check_unrepeated_read(const void*  in_object_ptr,
                                                              std::string* out_error_ptr) const
{
    bool                result     = true;
    const Target* const target_ptr = find_object_target_ptr(in_object_ptr);

    if (target_ptr != nullptr)
    {
        const auto version = m_size_tracker.find_read_version(Analysis::Recipe::ResolutionMode::FIXED,
                                                              target_ptr->get_application_surface_ptr() );

        result = (version == Analysis::Recipe::ResolutionMode::FIXED);
    }

    if (result == false)
    {
        *out_error_ptr = "The application reads the pixels of a render target whose picture is drawn larger than it asked for.";
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::check_unrepeated_write(const void*  in_object_ptr,
                                                               std::string* out_error_ptr) const
{
    bool                result     = true;
    const Target* const target_ptr = find_object_target_ptr(in_object_ptr);

    if (target_ptr != nullptr)
    {
        const void* const      surface_ptr = target_ptr->get_application_surface_ptr();
        const Core::EyeContent content     = m_content_tracker.get_content(surface_ptr);
        const auto             version     = m_size_tracker.find_read_version(Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE,
                                                                              surface_ptr);

        result = (content == Core::EyeContent::LEFT_ONLY                &&
                  version == Analysis::Recipe::ResolutionMode::FIXED);
    }

    if (result == false)
    {
        *out_error_ptr = "The application writes to a render target that has a picture for each eye or a larger one, in a way that cannot be repeated for them.";
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::clear_for_eyes(const CallFunction&                     in_call_func,
                                                       const bool&                             in_is_made_twice,
                                                       const Analysis::Recipe::ResolutionMode& in_mode,
                                                       std::string*                            out_error_ptr)
{
    TargetCopyId copy_id;
    bool         result  = true;

    copy_id.resolution_mode = in_mode;

    if (in_is_made_twice)
    {
        copy_id.eye = Analysis::Recipe::Eye::RIGHT;
        result      = bind_targets(copy_id,
                                   out_error_ptr);

        if (result)
        {
            result = in_call_func();
        }
    }

    if (result)
    {
        copy_id.eye = Analysis::Recipe::Eye::LEFT;
        result      = bind_targets(copy_id,
                                   out_error_ptr);
    }

    if (result)
    {
        result = in_call_func();
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::convert_targets(const Core::SizeWritePlan&              in_plan,
                                                        const Analysis::Recipe::ResolutionMode& in_mode,
                                                        const uint32_t&                         in_n_frame,
                                                        std::string*                            out_error_ptr)
{
    const bool is_larger = (in_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    bool       result    = true;

    for (const void* surface_ptr : in_plan.converted_target_vec)
    {
        const Core::EyeContent content        = m_content_tracker.get_content(surface_ptr);
        TargetCopyId           destination_id;
        const uint32_t         n_eyes         = (content == Core::EyeContent::LEFT_ONLY) ? 1
                                                                                         : 2;
        TargetCopyId           source_id;
        Target* const          target_ptr     = m_target_table.find_target_ptr(surface_ptr);

        destination_id.resolution_mode = in_mode;
        source_id.resolution_mode      = (is_larger) ? Analysis::Recipe::ResolutionMode::FIXED
                                                     : Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;

        /* Direct3D 9 does not stretch depth. */
        if (target_ptr->is_depth)
        {
            *out_error_ptr = "A draw of frame "                                                                                                                       +
                             std::to_string(in_n_frame)                                                                                                               +
                             " needs the depth buffer of "                                                                                                            +
                             std::to_string(target_ptr->description.Width)                                                                                            +
                             " x "                                                                                                                                    +
                             std::to_string(target_ptr->description.Height)                                                                                           +
                             " pixels at another size than the draws that have written to it since it was cleared. Their target_size in the recipe must be the same.";
            result         = false;
        }

        for (uint32_t n_eye = 0;
                      n_eye < n_eyes && result;
                    ++n_eye)
        {
            destination_id.eye = (n_eye == 0) ? Analysis::Recipe::Eye::LEFT
                                              : Analysis::Recipe::Eye::RIGHT;
            source_id.eye      = destination_id.eye;

            result = m_target_table.create_copy(m_device_ptr,
                                                destination_id,
                                                target_ptr,
                                                out_error_ptr);

            if (result)
            {
                result = D3D9EyeTargetTable::copy_picture(m_device_ptr,
                                                          *target_ptr,
                                                          source_id,
                                                          destination_id,
                                                          out_error_ptr);
            }
        }

        if (result == false)
        {
            break;
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::copy_for_eye(Target*                                                in_source_ptr,
                                                     const RECT*                                            in_source_rectangle_ptr,
                                                     Target*                                                in_destination_ptr,
                                                     const RECT*                                            in_destination_rectangle_ptr,
                                                     const Interception::Hooks::D3D9::D3DTEXTUREFILTERTYPE& in_filter,
                                                     const TargetCopyId&                                    in_copy_id,
                                                     std::string*                                           out_error_ptr)
{
    const auto             copy_func_ptr             = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_STRETCHRECT>(m_device_ptr,
                                                                                                                                                   Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_STRETCHRECT);
    RECT                   destination_rectangle     = {};
    const RECT*            destination_rectangle_ptr = in_destination_rectangle_ptr;
    HRESULT                hresult                   = 0;
    const bool             is_larger                 = (in_copy_id.resolution_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    const auto&            policy                    = m_target_table.get_resolution_policy();
    bool                   result                    = m_target_table.create_copy(m_device_ptr,
                                                                                  in_copy_id,
                                                                                  in_destination_ptr,
                                                                                  out_error_ptr);
    const Core::EyeContent source_content            = m_content_tracker.get_content(in_source_ptr->get_application_surface_ptr() );
    TargetCopyId           source_id                 = in_copy_id;
    RECT                   source_rectangle          = {};
    const RECT*            source_rectangle_ptr      = in_source_rectangle_ptr;

    if (source_content != Core::EyeContent::OWN_PICTURES)
    {
        source_id.eye = Analysis::Recipe::Eye::LEFT;
    }

    if (is_larger                               &&
        in_destination_rectangle_ptr != nullptr)
    {
        destination_rectangle     = D3D9RectConverter::scale_edges(*in_destination_rectangle_ptr,
                                                                   policy);
        destination_rectangle_ptr = &destination_rectangle;
    }

    if (is_larger                          &&
        in_source_rectangle_ptr != nullptr)
    {
        source_rectangle     = D3D9RectConverter::scale_edges(*in_source_rectangle_ptr,
                                                              policy);
        source_rectangle_ptr = &source_rectangle;
    }

    if (result)
    {
        hresult = copy_func_ptr(m_device_ptr,
                                in_source_ptr->get_objects(source_id).surface_ptr,
                                source_rectangle_ptr,
                                in_destination_ptr->get_objects(in_copy_id).surface_ptr,
                                destination_rectangle_ptr,
                                in_filter);
        result  = (hresult >= 0);

        if (result == false)
        {
            *out_error_ptr = "The device cannot repeat a copy of the application for an eye.";
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::copy_to_right(const Core::EyeWritePlan&               in_plan,
                                                      const Analysis::Recipe::ResolutionMode& in_mode,
                                                      const uint32_t&                         in_n_frame,
                                                      std::string*                            out_error_ptr)
{
    TargetCopyId left_id;
    bool         result   = true;
    TargetCopyId right_id;

    left_id.resolution_mode  = in_mode;
    right_id.eye             = Analysis::Recipe::Eye::RIGHT;
    right_id.resolution_mode = in_mode;

    for (const void* surface_ptr : in_plan.copied_target_vec)
    {
        Target* const target_ptr = m_target_table.find_target_ptr(surface_ptr);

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

        result = m_target_table.create_copy(m_device_ptr,
                                            right_id,
                                            target_ptr,
                                            out_error_ptr);

        if (result)
        {
            result = D3D9EyeTargetTable::copy_picture(m_device_ptr,
                                                      *target_ptr,
                                                      left_id,
                                                      right_id,
                                                      out_error_ptr);
        }

        if (result == false)
        {
            break;
        }
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::create_bound_copies(const TargetCopyId& in_copy_id,
                                                            std::string*        out_error_ptr)
{
    Target* const depth_target_ptr = m_depth_slot.get_target_ptr();
    bool          result           = true;

    const auto create_copy_func = [&](Target* in_target_ptr)
    {
        const TargetCopyId copy_id = find_written_copy_id(*in_target_ptr,
                                                          in_copy_id);

        return m_target_table.create_copy(m_device_ptr,
                                          copy_id,
                                          in_target_ptr,
                                          out_error_ptr);
    };

    for (const auto& slot : m_render_target_slot_array)
    {
        Target* const target_ptr = slot.get_target_ptr();

        if (result                &&
            target_ptr != nullptr)
        {
            result = create_copy_func(target_ptr);
        }
    }

    if (result                      &&
        depth_target_ptr != nullptr)
    {
        result = create_copy_func(depth_target_ptr);
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::draw_for_eye(const CallFunction&      in_call_func,
                                                     const Core::EyeDrawPlan& in_plan,
                                                     const bool&              in_has_pixel_shift,
                                                     const TargetCopyId&      in_copy_id,
                                                     std::string*             out_error_ptr)
{
    const bool                      is_corrected          = (m_draw_treatment.is_pixel_aligned                                               &&
                                                             in_copy_id.resolution_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    const Core::HalfPixelCorrection half_pixel_correction = (is_corrected) ? m_half_pixel_correction
                                                                           : Core::HalfPixelCorrection();
    const size_t                    n_eye                 = (in_copy_id.eye == Analysis::Recipe::Eye::RIGHT) ? 1
                                                                                                             : 0;
    bool                            result                = false;
    const auto                      set_vertex_func_ptr   = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF>(m_device_ptr,
                                                                                                                                                                     Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF);
    const uint32_t                  shift_register        = m_shader_table.get_shift_register();

    if (bind_targets(in_copy_id,
                     out_error_ptr) == false)
    {
        goto end;
    }

    if (bind_textures(in_plan.draw_mode,
                      in_copy_id,
                      out_error_ptr) == false)
    {
        goto end;
    }

    if (m_vertex_constant_writer.write(set_vertex_func_ptr,
                                       m_device_ptr,
                                       shift_register,
                                       in_plan.vertex_shift_array.at(n_eye),
                                       half_pixel_correction,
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

    if (result                                                    &&
        in_plan.measures_unwritten_depth                          &&
        m_has_scene_depth                 == false                &&
        in_copy_id.eye                    == Analysis::Recipe::Eye::LEFT)
    {
        result = measure_unwritten_depth(in_call_func,
                                         in_copy_id,
                                         out_error_ptr);
    }

end:
    return result;
}

void Stereo::D3D9::D3D9EyeCallRepeater::end_depth_pass()
{
    m_has_scene_depth = false;

    m_unwritten_depth_buffer.end_pass();
}

Interception::Hooks::D3D9::IDirect3DTexture9* Stereo::D3D9::D3D9EyeCallRepeater::find_depth_texture_ptr(Interception::Hooks::D3D9::D3DSURFACE_DESC* out_description_ptr) const
{
    Interception::Hooks::D3D9::IDirect3DTexture9* result_ptr = nullptr;
    const Target* const                           target_ptr = m_depth_slot.get_target_ptr();

    if (is_measured_depth_unwritten() )
    {
        result_ptr = m_unwritten_depth_buffer.get_texture_ptr(&out_description_ptr->Width,
                                                              &out_description_ptr->Height);
    }
    else
    if (target_ptr != nullptr)
    {
        const Core::PixelRect extent  = get_target_extent(*target_ptr,
                                                          m_scene_draw_mode);
        TargetCopyId          copy_id;

        copy_id.resolution_mode = m_scene_draw_mode;

        *out_description_ptr        = target_ptr->description;
        out_description_ptr->Height = extent.height;
        out_description_ptr->Width  = extent.width;
        result_ptr                  = target_ptr->get_objects(copy_id).texture_ptr;
    }

    return result_ptr;
}

const Stereo::D3D9::D3D9EyeCallRepeater::Target* Stereo::D3D9::D3D9EyeCallRepeater::find_object_target_ptr(const void* in_object_ptr) const
{
    const Target* result_ptr = m_target_table.find_target_ptr(in_object_ptr);

    if (result_ptr == nullptr)
    {
        result_ptr = m_target_table.find_texture_target_ptr(in_object_ptr);
    }

    return result_ptr;
}

Stereo::D3D9::TargetCopyId Stereo::D3D9::D3D9EyeCallRepeater::find_written_copy_id(const Target&       in_target,
                                                                                   const TargetCopyId& in_copy_id) const
{
    TargetCopyId result = in_copy_id;

    if (in_copy_id.eye == Analysis::Recipe::Eye::RIGHT)
    {
        const Core::EyeContent content = m_content_tracker.get_content(in_target.get_application_surface_ptr() );

        if (content == Core::EyeContent::LEFT_ONLY)
        {
            result.eye = Analysis::Recipe::Eye::LEFT;
        }
    }

    return result;
}

void Stereo::D3D9::D3D9EyeCallRepeater::find_written_targets(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                                                             const bool&                          in_is_target_filled)
{
    const Target* const depth_target_ptr = m_depth_slot.get_target_ptr();

    m_sized_target_vec.clear    ();
    m_unwritten_target_vec.clear();
    m_written_target_vec.clear  ();

    for (uint32_t n_target = 0;
                  n_target < N_RENDER_TARGETS;
                ++n_target)
    {
        const Target* const target_ptr = m_render_target_slot_array.at(n_target).get_target_ptr();

        if (target_ptr                                  != nullptr &&
            m_write_state.color_mask_array.at(n_target) != 0)
        {
            const bool          is_read        = m_texture_binder.is_read(*target_ptr);
            const bool          is_replacing   = is_draw_replacing       (n_target);
            Core::WrittenTarget sized_target;
            Core::WrittenTarget written_target;

            /* An effect that changes a picture in place needs the old picture of each eye. */
            const bool is_old_picture_needed = (is_read                                                   &&
                                                in_draw_mode == Analysis::Recipe::EyeDrawMode::EACH_EYE);

            written_target.is_replaced = (in_is_target_filled            &&
                                          is_old_picture_needed == false &&
                                          is_replacing);
            written_target.target_ptr  = target_ptr->get_application_surface_ptr();

            /* It needs that at the size of the draw, also if it is made once. */
            sized_target.is_replaced = (written_target.is_replaced &&
                                        is_read == false);
            sized_target.target_ptr  = written_target.target_ptr;

            m_sized_target_vec.push_back  (sized_target);
            m_written_target_vec.push_back(written_target);
        }
    }

    if (depth_target_ptr != nullptr)
    {
        const bool          is_depth_tested   = (m_write_state.is_depth_test_enabled != FALSE);
        const bool          is_depth_written  = (is_depth_tested                               &&
                                                 m_write_state.is_depth_write_enabled != FALSE);
        const bool          is_buffer_written = (is_depth_written                          ||
                                                 m_write_state.is_stencil_enabled != FALSE);
        Core::WrittenTarget written_target;

        written_target.target_ptr = depth_target_ptr->get_application_surface_ptr();

        if (is_buffer_written)
        {
            m_sized_target_vec.push_back  (written_target);
            m_written_target_vec.push_back(written_target);
        }
        else
        if (is_depth_tested)
        {
            m_unwritten_target_vec.push_back(written_target.target_ptr);
        }
    }
}

Analysis::Recipe::DrawTarget Stereo::D3D9::D3D9EyeCallRepeater::get_draw_target() const
{
    const Target* const          color_target_ptr = m_render_target_slot_array.at(0).get_target_ptr();
    const Target* const          depth_target_ptr = m_depth_slot.get_target_ptr();
    Analysis::Recipe::DrawTarget result;

    if (depth_target_ptr != nullptr)
    {
        result.depth_format = static_cast<uint32_t>(depth_target_ptr->description.Format);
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
    const Target* const                           target_ptr = m_target_table.find_target_ptr(in_surface_ptr);

    if (target_ptr != nullptr)
    {
        TargetCopyId wanted_id;

        wanted_id.eye             = in_eye;
        wanted_id.resolution_mode = get_picture_mode(in_surface_ptr);

        const TargetCopyId copy_id = find_written_copy_id(*target_ptr,
                                                          wanted_id);

        result_ptr = target_ptr->get_objects(copy_id).surface_ptr;
    }

    return result_ptr;
}

uint32_t Stereo::D3D9::D3D9EyeCallRepeater::get_n_right_copies() const
{
    return m_target_table.get_n_right_copies();
}

Analysis::Recipe::ResolutionMode Stereo::D3D9::D3D9EyeCallRepeater::get_picture_mode(const void* in_surface_ptr) const
{
    return m_size_tracker.find_read_version(Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE,
                                            in_surface_ptr);
}

Stereo::Core::PixelRect Stereo::D3D9::D3D9EyeCallRepeater::get_target_extent(const Target&                           in_target,
                                                                             const Analysis::Recipe::ResolutionMode& in_mode) const
{
    Core::PixelRect result;

    result.height = in_target.description.Height;
    result.width  = in_target.description.Width;

    if (in_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE)
    {
        const auto& policy = m_target_table.get_resolution_policy();

        result.height = policy.scale_extent(result.height);
        result.width  = policy.scale_extent(result.width);
    }

    return result;
}

Stereo::D3D9::D3D9EyeCallRepeater::Target* Stereo::D3D9::D3D9EyeCallRepeater::get_target_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr)
{
    Target* result_ptr = m_target_table.find_target_ptr(in_surface_ptr);

    if (result_ptr == nullptr)
    {
        result_ptr = m_target_table.get_target_ptr(in_surface_ptr);

        m_texture_binder.on_target_found(result_ptr);
    }

    return result_ptr;
}

Interception::Hooks::D3D9::D3DVIEWPORT9 Stereo::D3D9::D3D9EyeCallRepeater::get_viewport(const Analysis::Recipe::ResolutionMode& in_mode) const
{
    Interception::Hooks::D3D9::D3DVIEWPORT9 result     = m_viewport;
    const Target* const                     target_ptr = m_render_target_slot_array.at(0).get_target_ptr();

    if (in_mode    == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE &&
        target_ptr != nullptr)
    {
        const Core::PixelRect extent = get_target_extent(*target_ptr,
                                                         in_mode);
        const auto&           policy = m_target_table.get_resolution_policy();
        Core::PixelRect       rect;

        rect.height = m_viewport.Height;
        rect.width  = m_viewport.Width;
        rect.x      = m_viewport.X;
        rect.y      = m_viewport.Y;

        rect = policy.scale_rect(rect,
                                 extent.width,
                                 extent.height);

        result.Height = rect.height;
        result.Width  = rect.width;
        result.X      = rect.x;
        result.Y      = rect.y;
    }

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::is_draw_replacing(const uint32_t& in_n_target) const
{
    constexpr DWORD ALL_CHANNELS          = 0xF;
    constexpr DWORD DEPTH_FUNCTION_ALWAYS = 8; /* D3DCMP_ALWAYS */

    const bool    is_depth_passed = (m_write_state.is_depth_test_enabled == FALSE                 ||
                                     m_write_state.depth_function        == DEPTH_FUNCTION_ALWAYS);
    const Target& target          = *m_render_target_slot_array.at(in_n_target).get_target_ptr();
    const bool    is_reached      = is_target_reached(target);

    return (is_depth_passed                                                            &&
            is_reached                                                                 &&
            m_write_state.color_mask_array.at(in_n_target) == ALL_CHANNELS             &&
            m_write_state.is_alpha_blend_enabled           == FALSE                    &&
            m_write_state.is_alpha_test_enabled            == FALSE                    &&
            m_write_state.is_stencil_enabled               == FALSE);
}

bool Stereo::D3D9::D3D9EyeCallRepeater::is_measured_depth_unwritten() const
{
    uint32_t          height      = 0;
    uint32_t          width       = 0;
    const auto* const texture_ptr = m_unwritten_depth_buffer.get_texture_ptr(&width,
                                                                             &height);

    return (m_has_scene_depth == false   &&
            texture_ptr       != nullptr);
}

bool Stereo::D3D9::D3D9EyeCallRepeater::is_picture_enlarged() const
{
    return (m_target_table.get_resolution_policy().is_identity() == false);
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

bool Stereo::D3D9::D3D9EyeCallRepeater::make_clear(const CallFunction& in_call_func,
                                                   const uint32_t&     in_n_rectangles,
                                                   const DWORD&        in_flags,
                                                   std::string*        out_error_ptr)
{
    constexpr DWORD ALL_CHANNELS = 0xF;

    const Target* const depth_target_ptr = m_depth_slot.get_target_ptr();
    Core::EyeWritePlan  eye_plan;
    bool                result           = false;
    Core::SizeWritePlan size_plan;

    m_written_target_vec.clear();

    if ((in_flags & Interception::Hooks::D3D9::D3DCLEAR_TARGET) != 0)
    {
        for (uint32_t n_target = 0;
                      n_target < N_RENDER_TARGETS;
                    ++n_target)
        {
            const Target* const target_ptr = m_render_target_slot_array.at(n_target).get_target_ptr();

            if (target_ptr != nullptr)
            {
                const bool          is_reached     = is_target_reached(*target_ptr);
                Core::WrittenTarget written_target;

                written_target.is_replaced = (is_reached                                                  &&
                                              in_n_rectangles                             == 0            &&
                                              m_write_state.color_mask_array.at(n_target) == ALL_CHANNELS);
                written_target.target_ptr  = target_ptr->get_application_surface_ptr();

                m_written_target_vec.push_back(written_target);
            }
        }
    }

    if ((in_flags & (Interception::Hooks::D3D9::D3DCLEAR_STENCIL | Interception::Hooks::D3D9::D3DCLEAR_ZBUFFER) ) != 0 &&
        depth_target_ptr                                                                                          != nullptr)
    {
        const auto          depth_format       = depth_target_ptr->description.Format;
        const bool          is_depth_cleared   = ( (in_flags & Interception::Hooks::D3D9::D3DCLEAR_ZBUFFER) != 0);
        const bool          is_reached         = is_target_reached(*depth_target_ptr);
        const bool          is_without_stencil = (depth_format == Interception::Hooks::D3D9::D3DFMT_D16           ||
                                                  depth_format == Interception::Hooks::D3D9::D3DFMT_D16_LOCKABLE  ||
                                                  depth_format == Interception::Hooks::D3D9::D3DFMT_D24X8         ||
                                                  depth_format == Interception::Hooks::D3D9::D3DFMT_D32           ||
                                                  depth_format == Interception::Hooks::D3D9::D3DFMT_D32F_LOCKABLE);
        const bool          is_stencil_cleared = ( (in_flags & Interception::Hooks::D3D9::D3DCLEAR_STENCIL) != 0 ||
                                                   is_without_stencil);
        Core::WrittenTarget written_target;

        if (is_depth_cleared)
        {
            end_depth_pass();
        }

        written_target.is_replaced = (is_depth_cleared     &&
                                      is_reached           &&
                                      is_stencil_cleared   &&
                                      in_n_rectangles == 0);
        written_target.target_ptr  = depth_target_ptr->get_application_surface_ptr();

        m_written_target_vec.push_back(written_target);
    }

    size_plan.is_fixed_version_written = true;

    if (is_picture_enlarged() )
    {
        size_plan = m_size_tracker.plan_clear(m_written_target_vec);
    }

    eye_plan = m_content_tracker.plan_clear(m_written_target_vec);

    /* The rectangles belong to the application's call, which is made as it is. */
    if (size_plan.is_larger_version_written &&
        in_n_rectangles != 0)
    {
        *out_error_ptr = "The application clears rectangles of a render target whose picture is drawn larger than it asked for.";

        goto end;
    }

    if (size_plan.is_fixed_version_written)
    {
        if (clear_for_eyes(in_call_func,
                           eye_plan.is_made_twice,
                           Analysis::Recipe::ResolutionMode::FIXED,
                           out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (size_plan.is_larger_version_written)
    {
        if (clear_for_eyes(in_call_func,
                           eye_plan.is_made_twice,
                           Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE,
                           out_error_ptr) == false)
        {
            goto end;
        }
    }

    result = true;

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
    TargetCopyId        copy_id;
    Target* const       destination_ptr = get_target_ptr(in_destination_ptr);
    Core::EyeWritePlan  eye_plan;
    bool                result          = false;
    Core::SizeWritePlan size_plan;
    Target* const       source_ptr      = get_target_ptr(in_source_ptr);
    Core::WrittenTarget written_target;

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

    if (is_picture_enlarged() )
    {
        size_plan = m_size_tracker.plan_copy(in_source_ptr,
                                             written_target);

        if (size_plan.is_larger_version_written)
        {
            copy_id.resolution_mode = Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;
        }

        if (convert_targets(size_plan,
                            copy_id.resolution_mode,
                            in_n_frame,
                            out_error_ptr) == false)
        {
            goto end;
        }
    }

    eye_plan = m_content_tracker.plan_copy(in_source_ptr,
                                           written_target);

    if (copy_to_right(eye_plan,
                      copy_id.resolution_mode,
                      in_n_frame,
                      out_error_ptr) == false)
    {
        goto end;
    }

    if (eye_plan.is_made_twice)
    {
        copy_id.eye = Analysis::Recipe::Eye::RIGHT;

        if (copy_for_eye(source_ptr,
                         in_source_rectangle_ptr,
                         destination_ptr,
                         in_destination_rectangle_ptr,
                         in_filter,
                         copy_id,
                         out_error_ptr) == false)
        {
            goto end;
        }

        copy_id.eye = Analysis::Recipe::Eye::LEFT;
    }

    /* The call of the application names its own surfaces. */
    result = (copy_id.is_of_application() ) ? in_call_func()
                                            : copy_for_eye(source_ptr,
                                                           in_source_rectangle_ptr,
                                                           destination_ptr,
                                                           in_destination_rectangle_ptr,
                                                           in_filter,
                                                           copy_id,
                                                           out_error_ptr);

end:
    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::make_draw(const CallFunction& in_call_func,
                                                  const uint32_t&     in_n_frame,
                                                  std::string*        out_error_ptr)
{
    const Analysis::Recipe::Eye                bound_eye        = m_render_target_slot_array.at(0).get_bound_copy_id().eye;
    Core::EyeDrawPlanner::Draw                 draw;
    Core::EyeDrawPlan                          draw_plan;
    Core::EyeWritePlan                         eye_plan;
    bool                                       has_pixel_shift  = false;
    bool                                       is_right_first   = false;
    TargetCopyId                               left_id;
    const Analysis::Recipe::EditedPixelShader* pixel_shader_ptr = nullptr;
    bool                                       result           = false;
    TargetCopyId                               right_id;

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
    draw.vertex_shader_ptr     = m_shader_table.find_edited_vertex_shader_ptr(m_vertex_shader_ptr);

    if (m_draw_planner.plan(draw,
                           &draw_plan,
                            out_error_ptr) == false)
    {
        goto end;
    }

    if (write_constants(draw_plan.constant_write_vec,
                        out_error_ptr) == false)
    {
        goto end;
    }

    if (is_picture_enlarged() )
    {
        left_id.resolution_mode = draw_plan.resolution_mode;
    }

    right_id.eye             = Analysis::Recipe::Eye::RIGHT;
    right_id.resolution_mode = left_id.resolution_mode;

    if (draw_plan.has_projection)
    {
        m_has_scene_depth      |= (m_write_state.is_depth_test_enabled  != FALSE &&
                                   m_write_state.is_depth_write_enabled != FALSE);
        m_has_scene_draw        = true;
        m_scene_draw_mode       = left_id.resolution_mode;
        m_scene_draw_projection = draw_plan.projection;
        m_scene_draw_viewport   = get_viewport(left_id.resolution_mode);
    }

    has_pixel_shift = (pixel_shader_ptr->edit_vec.empty() == false);

    find_written_targets(draw_plan.draw_mode,
                         pixel_shader_ptr->is_target_filled);

    if (is_picture_enlarged() )
    {
        const Core::SizeWritePlan size_plan = m_size_tracker.plan_draw(left_id.resolution_mode,
                                                                       m_sized_target_vec,
                                                                       m_unwritten_target_vec);

        if (convert_targets(size_plan,
                            left_id.resolution_mode,
                            in_n_frame,
                            out_error_ptr) == false)
        {
            goto end;
        }
    }

    eye_plan = m_content_tracker.plan_draw(draw_plan.draw_mode,
                                           m_written_target_vec);

    if (copy_to_right(eye_plan,
                      left_id.resolution_mode,
                      in_n_frame,
                      out_error_ptr) == false)
    {
        goto end;
    }

    /* The eyes do not depend on each other, so the one whose targets are bound goes first. */
    is_right_first = (eye_plan.is_made_twice                    &&
                      bound_eye == Analysis::Recipe::Eye::RIGHT);

    if (is_right_first)
    {
        if (draw_for_eye(in_call_func,
                         draw_plan,
                         has_pixel_shift,
                         right_id,
                         out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (draw_for_eye(in_call_func,
                     draw_plan,
                     has_pixel_shift,
                     left_id,
                     out_error_ptr) == false)
    {
        goto end;
    }

    if (eye_plan.is_made_twice  &&
        is_right_first == false)
    {
        if (draw_for_eye(in_call_func,
                         draw_plan,
                         has_pixel_shift,
                         right_id,
                         out_error_ptr) == false)
        {
            goto end;
        }
    }

    result = true;

end:
    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::measure_unwritten_depth(const CallFunction& in_call_func,
                                                                const TargetCopyId& in_copy_id,
                                                                std::string*        out_error_ptr)
{
    const Target* const                   color_target_ptr = m_render_target_slot_array.at(0).get_target_ptr();
    const Target* const                   depth_target_ptr = m_depth_slot.get_target_ptr();
    D3D9UnwrittenDepthBuffer::DeviceState device_state;
    bool                                  result           = (color_target_ptr                              != nullptr                                 &&
                                                              color_target_ptr->description.MultiSampleType == Interception::Hooks::D3D9::D3DMULTISAMPLE_NONE);

    if (result)
    {
        const Core::PixelRect extent = get_target_extent(*color_target_ptr,
                                                         in_copy_id.resolution_mode);

        if (depth_target_ptr != nullptr)
        {
            device_state.depth_surface_ptr = depth_target_ptr->get_objects(m_depth_slot.get_bound_copy_id() ).surface_ptr;
        }

        device_state.render_state_vec = {{Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE,  m_write_state.color_mask_array.at(0)},
                                         {Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE1, m_write_state.color_mask_array.at(1)},
                                         {Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE2, m_write_state.color_mask_array.at(2)},
                                         {Interception::Hooks::D3D9::D3DRS_COLORWRITEENABLE3, m_write_state.color_mask_array.at(3)},
                                         {Interception::Hooks::D3D9::D3DRS_STENCILENABLE,     m_write_state.is_stencil_enabled},
                                         {Interception::Hooks::D3D9::D3DRS_ZENABLE,           m_write_state.is_depth_test_enabled},
                                         {Interception::Hooks::D3D9::D3DRS_ZFUNC,             m_write_state.depth_function},
                                         {Interception::Hooks::D3D9::D3DRS_ZWRITEENABLE,      m_write_state.is_depth_write_enabled}};

        result = m_unwritten_depth_buffer.draw(m_device_ptr,
                                               extent.width,
                                               extent.height,
                                               device_state,
                                               in_call_func,
                                               out_error_ptr);
    }
    else
    {
        *out_error_ptr = "A draw whose depth is to be measured (measure_unwritten_depth) has no render target, or a multisampled one.";
    }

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

    if (in_surface_ptr != nullptr)
    {
        TargetCopyId left_id;
        TargetCopyId right_id;

        left_id.resolution_mode = Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;
        right_id.eye            = Analysis::Recipe::Eye::RIGHT;
        target_ptr              = get_target_ptr(in_surface_ptr);

        /* All are made before they are needed, so that clears go to them: depth cannot be copied later. */
        if (target_ptr->has_copy(right_id) == false)
        {
            result = m_target_table.create_copy(m_device_ptr,
                                                right_id,
                                                target_ptr,
                                                out_error_ptr);

            if (result)
            {
                m_content_tracker.on_right_copy_made(in_surface_ptr);
            }
        }

        if (is_picture_enlarged() )
        {
            right_id.resolution_mode = Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;

            if (result                                  &&
                target_ptr->has_copy(left_id) == false)
            {
                result = m_target_table.create_copy(m_device_ptr,
                                                    left_id,
                                                    target_ptr,
                                                    out_error_ptr);

                if (result)
                {
                    m_size_tracker.on_larger_version_made(in_surface_ptr);
                }
            }

            if (result)
            {
                result = m_target_table.create_copy(m_device_ptr,
                                                    right_id,
                                                    target_ptr,
                                                    out_error_ptr);
            }
        }
    }

    end_depth_pass();

    m_depth_slot.on_object_bound(in_surface_ptr,
                                 target_ptr);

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
    Core::PixelRect                               picture;
    const Core::ResolutionPolicy                  policy            = m_target_table.get_resolution_policy();
    Interception::Hooks::D3D9::IDirect3DSurface9* render_target_ptr = nullptr;
    bool                                          result            = false;
    Core::PixelRect                               scaled_picture;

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

    /* A program offsets by half a pixel of its picture, also where it draws to a target of another size. */
    picture.height          = m_viewport.Height;
    picture.width           = m_viewport.Width;
    scaled_picture          = policy.scale_rect                                (picture);
    m_half_pixel_correction = Core::ResolutionPolicy::get_half_pixel_correction(picture,
                                                                                scaled_picture);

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
        Target* const target_ptr = (in_surface_ptr != nullptr) ? get_target_ptr(in_surface_ptr)
                                                               : nullptr;

        m_render_target_slot_array.at(in_n_target).on_object_bound(in_surface_ptr,
                                                                   target_ptr);

        /* The device does this, too. */
        if (in_n_target == 0       &&
            target_ptr  != nullptr)
        {
            const auto& description = target_ptr->description;

            m_draw_area_mode    = Analysis::Recipe::ResolutionMode::FIXED;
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

void Stereo::D3D9::D3D9EyeCallRepeater::on_scissor_set(const RECT& in_rectangle)
{
    m_draw_area_mode    = Analysis::Recipe::ResolutionMode::FIXED;
    m_scissor_rectangle = in_rectangle;
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_surface_created(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr)
{
    m_content_tracker.forget(in_surface_ptr);
    m_size_tracker.forget   (in_surface_ptr);
    m_target_table.forget   (in_surface_ptr);
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_texture_created(Interception::Hooks::D3D9::IDirect3DTexture9* in_texture_ptr)
{
    const auto                                    get_surface_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DTEXTURE9_GETSURFACELEVEL>(in_texture_ptr,
                                                                                                                                                                          Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DTEXTURE9_GETSURFACELEVEL);
    const Target*                                 old_target_ptr       = m_target_table.find_texture_target_ptr(in_texture_ptr);
    Interception::Hooks::D3D9::IDirect3DSurface9* surface_ptr          = nullptr;
    const HRESULT                                 hresult              = get_surface_func_ptr(in_texture_ptr,
                                                                                              0, /* Level */
                                                                                             &surface_ptr);

    if (old_target_ptr != nullptr)
    {
        on_surface_created(old_target_ptr->get_application_surface_ptr() );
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
    Target* const target_ptr = m_target_table.find_texture_target_ptr(in_texture_ptr);

    m_texture_binder.on_texture_set(in_sampler,
                                    in_texture_ptr,
                                    target_ptr);
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_vertex_shader_set(const void* in_shader_ptr)
{
    m_is_treatment_known = (m_is_treatment_known                 &&
                            m_vertex_shader_ptr == in_shader_ptr);
    m_vertex_shader_ptr  = in_shader_ptr;
}

void Stereo::D3D9::D3D9EyeCallRepeater::on_viewport_set(const Interception::Hooks::D3D9::D3DVIEWPORT9& in_viewport)
{
    m_draw_area_mode = Analysis::Recipe::ResolutionMode::FIXED;
    m_viewport       = in_viewport;
}

void Stereo::D3D9::D3D9EyeCallRepeater::release()
{
    std::string error;

    /* A reset fails while a copy is bound. There is nobody to tell of an error: what comes next fails if this did. */
    bind_application_objects(&error);

    m_content_tracker.clear         ();
    m_draw_planner.reset            ();
    m_pixel_constant_writer.forget  ();
    m_size_tracker.clear            ();
    m_target_table.release          ();
    m_texture_binder.reset          ();
    m_unwritten_depth_buffer.release();
    m_vertex_constant_writer.forget ();

    m_depth_slot         = D3D9TargetCopySlot();
    m_device_ptr         = nullptr;
    m_draw_area_mode     = Analysis::Recipe::ResolutionMode::FIXED;
    m_has_scene_depth    = false;
    m_has_scene_draw     = false;
    m_is_treatment_known = false;
    m_pixel_shader_ptr   = nullptr;
    m_scene_draw_mode    = Analysis::Recipe::ResolutionMode::FIXED;
    m_vertex_shader_ptr  = nullptr;
    m_write_state        = WriteState();

    m_render_target_slot_array.fill(D3D9TargetCopySlot() );
}

bool Stereo::D3D9::D3D9EyeCallRepeater::set_draw_area(const Analysis::Recipe::ResolutionMode& in_mode,
                                                      std::string*                            out_error_ptr)
{
    const bool is_larger             = (in_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    RECT       scissor_rectangle     = m_scissor_rectangle;
    const auto set_scissor_func_ptr  = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETSCISSORRECT>(m_device_ptr,
                                                                                                                                      Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETSCISSORRECT);
    const auto set_viewport_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVIEWPORT>   (m_device_ptr,
                                                                                                                                      Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVIEWPORT);
    const auto viewport              = get_viewport(in_mode);

    if (is_larger)
    {
        const auto& policy = m_target_table.get_resolution_policy();

        scissor_rectangle = D3D9RectConverter::scale_edges(m_scissor_rectangle,
                                                           policy);
    }

    const HRESULT scissor_hresult  = set_scissor_func_ptr (m_device_ptr,
                                                          &scissor_rectangle);
    const HRESULT viewport_hresult = set_viewport_func_ptr(m_device_ptr,
                                                          &viewport);
    const bool    result           = (scissor_hresult  >= 0 &&
                                      viewport_hresult >= 0);

    if (result)
    {
        m_draw_area_mode = in_mode;
    }
    else
    {
        *out_error_ptr = "The device does not take the viewport of the application for the render target of an eye.";
    }

    return result;
}

void Stereo::D3D9::D3D9EyeCallRepeater::set_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set)
{
    m_draw_planner.set_edit_set(in_edit_set);
}

void Stereo::D3D9::D3D9EyeCallRepeater::set_resolution_policy(const Core::ResolutionPolicy& in_policy)
{
    const float scale = in_policy.get_scale();

    m_draw_planner.set_picture_scale    (scale);
    m_target_table.set_resolution_policy(in_policy);
}

bool Stereo::D3D9::D3D9EyeCallRepeater::take_scene_draw(Analysis::APIDumpAnalysis::DrawProjection* out_projection_ptr,
                                                        Core::PixelRect*                           out_picture_ptr)
{
    const bool result = m_has_scene_draw;

    if (result)
    {
        out_picture_ptr->height = m_scene_draw_viewport.Height;
        out_picture_ptr->width  = m_scene_draw_viewport.Width;
        out_picture_ptr->x      = m_scene_draw_viewport.X;
        out_picture_ptr->y      = m_scene_draw_viewport.Y;

        *out_projection_ptr = m_scene_draw_projection;
    }

    m_has_scene_draw = false;

    return result;
}

bool Stereo::D3D9::D3D9EyeCallRepeater::write_constants(const std::vector<Core::ShaderConstantWrite>& in_write_vec,
                                                        std::string*                                  out_error_ptr)
{
    constexpr UINT N_REGISTERS = 1;

    bool       result              = true;
    const auto set_pixel_func_ptr  = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF> (m_device_ptr,
                                                                                                                                              Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETPIXELSHADERCONSTANTF);
    const auto set_vertex_func_ptr = APIInterceptor::get_method_ptr<Interception::Hooks::D3D9::PFN_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF>(m_device_ptr,
                                                                                                                                              Interception::Hooks::D3D9::VTABLE_INDEX_IDIRECT3DDEVICE9_SETVERTEXSHADERCONSTANTF);

    for (const auto& write : in_write_vec)
    {
        const bool    is_of_pixel_shader = (write.binding.kind == Analysis::Recipe::ShaderBindingKind::PS_FLOAT_CONSTANT);
        const HRESULT hresult            = (is_of_pixel_shader) ? set_pixel_func_ptr (m_device_ptr,
                                                                                      write.binding.index,
                                                                                      write.constant.data(),
                                                                                      N_REGISTERS)
                                                                : set_vertex_func_ptr(m_device_ptr,
                                                                                      write.binding.index,
                                                                                      write.constant.data(),
                                                                                      N_REGISTERS);

        if (hresult < 0)
        {
            *out_error_ptr = "The device does not take a shader constant that the recipe has a draw made with.";
            result         = false;

            break;
        }
    }

    return result;
}
