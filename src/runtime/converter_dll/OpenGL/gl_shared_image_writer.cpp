/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "gl_shared_image_writer.h"
#include "gl_driver_functions.h"
#include "own_call_scope.h"
#include <string.h>

const uint32_t Stereo::ConverterDLL::GLSharedImageWriter::N_EYES = 2;

Stereo::ConverterDLL::GLSharedImageWriter::GLSharedImageWriter(Stereo::Transport::FrameChannel* inout_channel_ptr,
                                                               const SessionLog&                in_log)
    :m_channel_ptr        (inout_channel_ptr),
     m_failed_generation  (0),
     m_fence_value        (0),
     m_has_functions      (false),
     m_height             (0),
     m_imported_generation(0),
     m_is_load_tried      (false),
     m_log                (in_log),
     m_semaphore          (0),
     m_slot_array         (),
     m_width              (0)
{
    /* Stub */
}

bool Stereo::ConverterDLL::GLSharedImageWriter::import_images(const Stereo::Transport::SharedImagesOffer& in_offer,
                                                              std::string*                                out_reason_ptr)
{
    constexpr GLenum COLOR_ATTACHMENT0              = 0x8CE0;
    constexpr GLenum DEDICATED_MEMORY_OBJECT        = 0x9581;
    constexpr GLenum DEVICE_LUID                    = 0x9599;
    constexpr GLenum DRAW_FRAMEBUFFER               = 0x8CA9;
    constexpr GLenum DRAW_FRAMEBUFFER_BINDING       = 0x8CA6;
    constexpr GLenum FRAMEBUFFER_COMPLETE           = 0x8CD5;
    constexpr GLenum HANDLE_TYPE_D3D12_FENCE        = 0x9594;
    constexpr GLenum HANDLE_TYPE_D3D12_RESOURCE     = 0x958A;
    constexpr GLenum RGBA8                          = 0x8058;
    constexpr GLenum TEXTURE_BINDING_2D             = 0x8069;

    uint64_t     device_luid       = 0;
    std::wstring fence_name;
    bool         result            = false;
    GLint        saved_framebuffer = 0;
    GLint        saved_texture     = 0;

    /* An import of memory of another graphics card fails in ways that are hard to see, so the card is checked first. */
    m_functions.get_unsigned_bytev_func_ptr(DEVICE_LUID,
                                            reinterpret_cast<GLubyte*>(&device_luid) );

    if (device_luid != in_offer.adapter_luid)
    {
        *out_reason_ptr = "the application draws on another graphics card than the program that shows the images";

        goto end;
    }

    GLDriverFunctions::get().get_integerv_func_ptr(DRAW_FRAMEBUFFER_BINDING,
                                                  &saved_framebuffer);
    GLDriverFunctions::get().get_integerv_func_ptr(TEXTURE_BINDING_2D,
                                                  &saved_texture);

    fence_name = m_channel_ptr->get_shared_fence_name(in_offer.generation);

    m_functions.gen_semaphores_func_ptr              (1,
                                                     &m_semaphore);
    m_functions.import_semaphore_win32_name_func_ptr (m_semaphore,
                                                      HANDLE_TYPE_D3D12_FENCE,
                                                      fence_name.c_str() );

    result = true;

    for (uint32_t n_slot = 0;
                  n_slot < Stereo::Transport::FrameChannel::N_SLOTS;
                ++n_slot)
    {
        if (result)
        {
            constexpr GLint IS_DEDICATED = GL_TRUE;

            const std::wstring texture_name = m_channel_ptr->get_shared_texture_name(in_offer.generation,
                                                                                     n_slot);
            GLSharedSlot&      slot         = m_slot_array.at(n_slot);

            m_functions.create_memory_objects_func_ptr     (1,
                                                           &slot.memory_object);
            m_functions.memory_object_parameteriv_func_ptr (slot.memory_object,
                                                            DEDICATED_MEMORY_OBJECT,
                                                           &IS_DEDICATED);
            m_functions.import_memory_win32_name_func_ptr  (slot.memory_object,
                                                            in_offer.n_texture_bytes,
                                                            HANDLE_TYPE_D3D12_RESOURCE,
                                                            texture_name.c_str() );

            GLDriverFunctions::get().gen_textures_func_ptr(1,
                                                          &slot.texture);
            GLDriverFunctions::get().bind_texture_func_ptr(GL_TEXTURE_2D,
                                                           slot.texture);

            m_functions.tex_storage_mem_2d_func_ptr(GL_TEXTURE_2D,
                                                    1, /* in_n_levels */
                                                    RGBA8,
                                                    static_cast<GLsizei>(m_width),
                                                    static_cast<GLsizei>(m_height),
                                                    slot.memory_object,
                                                    0); /* in_offset */

            m_functions.gen_framebuffers_func_ptr      (1,
                                                       &slot.framebuffer);
            m_functions.bind_framebuffer_func_ptr      (DRAW_FRAMEBUFFER,
                                                        slot.framebuffer);
            m_functions.framebuffer_texture_2d_func_ptr(DRAW_FRAMEBUFFER,
                                                        COLOR_ATTACHMENT0,
                                                        GL_TEXTURE_2D,
                                                        slot.texture,
                                                        0); /* in_level */

            /* A texture whose memory was not imported has no storage, which leaves the framebuffer incomplete. */
            const GLenum status = m_functions.check_framebuffer_status_func_ptr(DRAW_FRAMEBUFFER);

            result = (status == FRAMEBUFFER_COMPLETE);
        }
    }

    GLDriverFunctions::get().bind_texture_func_ptr(GL_TEXTURE_2D,
                                                   static_cast<GLuint>(saved_texture) );

    m_functions.bind_framebuffer_func_ptr(DRAW_FRAMEBUFFER,
                                          static_cast<GLuint>(saved_framebuffer) );

    if (result == false)
    {
        *out_reason_ptr = "a shared texture cannot be imported";
    }

end:
    return result;
}

bool Stereo::ConverterDLL::GLSharedImageWriter::prepare(const GLEyeTargets& in_targets)
{
    const uint32_t                         eye_width      = in_targets.get_width ();
    uint32_t                               generation     = 0;
    const uint32_t                         height         = in_targets.get_height();
    const bool                             is_ready       = in_targets.is_ready();
    const Stereo::Transport::TransportKind kind           = m_channel_ptr->get_negotiated_kind();
    const uint32_t                         max_height     = Stereo::Transport::FrameChannel::get_max_height();
    const uint32_t                         max_width      = Stereo::Transport::FrameChannel::get_max_width ();
    const OwnCallScope                     own_call_scope;
    bool                                   result         = false;

    if (kind               != Stereo::Transport::TransportKind::SHARED_TEXTURE ||
        is_ready           == false                                            ||
        eye_width * N_EYES >  max_width                                        ||
        height             >  max_height)
    {
        goto end;
    }

    if (m_is_load_tried == false)
    {
        m_is_load_tried = true;
        m_has_functions = m_functions.load();

        if (m_has_functions)
        {
            m_has_functions = m_functions.load_sharing();
        }

        if (m_has_functions == false)
        {
            m_log.write("The images cannot be shared on the graphics card: its driver lacks the OpenGL functions for it. They go through the memory of the processor");
        }
    }

    if (m_has_functions == false)
    {
        goto end;
    }

    generation = m_channel_ptr->request_shared_images(eye_width * N_EYES,
                                                      height);

    if (generation != m_imported_generation &&
        generation != m_failed_generation)
    {
        Stereo::Transport::SharedImagesOffer offer;

        const bool is_offered = m_channel_ptr->get_shared_images_offer(&offer);

        if (is_offered                     &&
            offer.generation == generation)
        {
            std::string reason;

            release_images();

            m_height = height;
            m_width  = eye_width * N_EYES;

            if (import_images(offer,
                             &reason) )
            {
                m_imported_generation = generation;

                m_log.write("The images are passed on through textures shared on the graphics card, " +
                            std::to_string(m_width)                                                  +
                            " x "                                                                    +
                            std::to_string(m_height) );
            }
            else
            {
                m_failed_generation = generation;

                release_images();

                m_log.write("The images cannot be shared on the graphics card: "  +
                            reason                                                +
                            ". They go through the memory of the processor");
            }
        }
    }

    result = (generation == m_imported_generation);

end:
    return result;
}

void Stereo::ConverterDLL::GLSharedImageWriter::release_images()
{
    for (GLSharedSlot& slot : m_slot_array)
    {
        if (slot.framebuffer != 0)
        {
            m_functions.delete_framebuffers_func_ptr(1,
                                                    &slot.framebuffer);
        }

        if (slot.texture != 0)
        {
            GLDriverFunctions::get().delete_textures_func_ptr(1,
                                                             &slot.texture);
        }

        if (slot.memory_object != 0)
        {
            m_functions.delete_memory_objects_func_ptr(1,
                                                      &slot.memory_object);
        }

        slot = GLSharedSlot();
    }

    if (m_semaphore != 0)
    {
        m_functions.delete_semaphores_func_ptr(1,
                                              &m_semaphore);

        m_semaphore = 0;
    }

    m_imported_generation = 0;
}

bool Stereo::ConverterDLL::GLSharedImageWriter::write(const GLEyeTargets&                 in_targets,
                                                      const Stereo::Transport::FrameInfo& in_info)
{
    constexpr GLenum COLOR_CLEAR_VALUE        = 0x0C22;
    constexpr GLenum COLOR_WRITEMASK          = 0x0C23;
    constexpr GLenum D3D12_FENCE_VALUE        = 0x9595;
    constexpr GLenum DRAW_FRAMEBUFFER         = 0x8CA9;
    constexpr GLenum DRAW_FRAMEBUFFER_BINDING = 0x8CA6;
    constexpr GLenum LAYOUT_GENERAL           = 0x958D;
    constexpr GLenum READ_FRAMEBUFFER         = 0x8CA8;
    constexpr GLenum READ_FRAMEBUFFER_BINDING = 0x8CAA;
    constexpr GLenum SCISSOR_TEST             = 0x0C11;

    const GLDriverFunctions&     driver         = GLDriverFunctions::get();
    Stereo::Transport::FrameInfo info           = in_info;
    uint32_t                     n_slot         = 0;
    const OwnCallScope           own_call_scope;
    bool                         result         = false;
    const uint32_t               targets_height = in_targets.get_height();
    const uint32_t               targets_width  = in_targets.get_width () * N_EYES;

    if (m_imported_generation == 0              ||
        m_width               != targets_width  ||
        m_height              != targets_height)
    {
        goto end;
    }

    info.height            = m_height;
    info.n_eyes            = N_EYES;
    info.shared_generation = m_imported_generation;
    info.shared_value      = m_fence_value + 1;
    info.width             = m_width;

    if (m_channel_ptr->begin_write_shared(info,
                                         &n_slot) == false)
    {
        goto end;
    }

    {
        const uint32_t                 eye_width                = in_targets.get_width  ();
        const Stereo::Core::PixelRect& picture                  = in_targets.get_picture();
        GLfloat                        saved_color_fp32vec4[4]  = {};
        GLint                          saved_draw_framebuffer   = 0;
        GLint                          saved_mask_i32vec4  [4]  = {};
        GLint                          saved_read_framebuffer   = 0;
        const GLSharedSlot&            slot                     = m_slot_array.at(n_slot);

        const bool is_scissor_on = (driver.is_enabled_func_ptr(SCISSOR_TEST) != GL_FALSE);

        driver.get_floatv_func_ptr  (COLOR_CLEAR_VALUE,
                                     saved_color_fp32vec4);
        driver.get_integerv_func_ptr(COLOR_WRITEMASK,
                                     saved_mask_i32vec4);
        driver.get_integerv_func_ptr(DRAW_FRAMEBUFFER_BINDING,
                                    &saved_draw_framebuffer);
        driver.get_integerv_func_ptr(READ_FRAMEBUFFER_BINDING,
                                    &saved_read_framebuffer);

        if (is_scissor_on)
        {
            driver.disable_func_ptr(SCISSOR_TEST);
        }

        m_functions.bind_framebuffer_func_ptr(DRAW_FRAMEBUFFER,
                                              slot.framebuffer);

        /* Black all over first, which leaves the bars around the picture black. */
        driver.color_mask_func_ptr (GL_TRUE,
                                    GL_TRUE,
                                    GL_TRUE,
                                    GL_TRUE);
        driver.clear_color_func_ptr(0.0f,
                                    0.0f,
                                    0.0f,
                                    1.0f);
        driver.clear_func_ptr      (GL_COLOR_BUFFER_BIT);

        /* OpenGL stores the bottom row first and the texture is to have the top row first, so the copy turns the picture over. */
        for (uint32_t n_eye = 0;
                      n_eye < N_EYES;
                    ++n_eye)
        {
            const GLint left   = static_cast<GLint>(picture.x);
            const GLint right  = static_cast<GLint>(picture.x + picture.width);
            const GLint bottom = static_cast<GLint>(picture.y);
            const GLint top    = static_cast<GLint>(picture.y + picture.height);
            const GLint offset = static_cast<GLint>(n_eye * eye_width);

            m_functions.bind_framebuffer_func_ptr(READ_FRAMEBUFFER,
                                                  in_targets.get_framebuffer( (n_eye == 0) ? Analysis::Recipe::Eye::LEFT
                                                                                           : Analysis::Recipe::Eye::RIGHT) );
            m_functions.blit_framebuffer_func_ptr(left,
                                                  bottom,
                                                  right,
                                                  top,
                                                  offset + left,
                                                  static_cast<GLint>(m_height) - bottom,
                                                  offset + right,
                                                  static_cast<GLint>(m_height) - top,
                                                  GL_COLOR_BUFFER_BIT,
                                                  GL_NEAREST);
        }

        /* What the application left in the alpha channel would make parts of the shown image see-through, so alpha alone is cleared to one. */
        driver.color_mask_func_ptr(GL_FALSE,
                                   GL_FALSE,
                                   GL_FALSE,
                                   GL_TRUE);
        driver.clear_func_ptr     (GL_COLOR_BUFFER_BIT);

        driver.color_mask_func_ptr (static_cast<GLboolean>(saved_mask_i32vec4[0]),
                                    static_cast<GLboolean>(saved_mask_i32vec4[1]),
                                    static_cast<GLboolean>(saved_mask_i32vec4[2]),
                                    static_cast<GLboolean>(saved_mask_i32vec4[3]) );
        driver.clear_color_func_ptr(saved_color_fp32vec4[0],
                                    saved_color_fp32vec4[1],
                                    saved_color_fp32vec4[2],
                                    saved_color_fp32vec4[3]);

        if (is_scissor_on)
        {
            driver.enable_func_ptr(SCISSOR_TEST);
        }

        m_functions.bind_framebuffer_func_ptr(DRAW_FRAMEBUFFER,
                                              static_cast<GLuint>(saved_draw_framebuffer) );
        m_functions.bind_framebuffer_func_ptr(READ_FRAMEBUFFER,
                                              static_cast<GLuint>(saved_read_framebuffer) );

        /* The fence reaches the value when the card has done the copy. The flush sends the work to the card, so that the reader does not wait
         * for the application's next one.
         */
        m_fence_value = info.shared_value;

        m_functions.semaphore_parameterui64v_func_ptr(m_semaphore,
                                                      D3D12_FENCE_VALUE,
                                                     &m_fence_value);
        m_functions.signal_semaphore_func_ptr        (m_semaphore,
                                                      0,       /* in_n_buffers   */
                                                      nullptr, /* in_buffer_ptr  */
                                                      1,       /* in_n_textures  */
                                                     &slot.texture,
                                                     &LAYOUT_GENERAL);
        driver.flush_func_ptr();
    }

    m_channel_ptr->end_write();

    result = true;

end:
    return result;
}
