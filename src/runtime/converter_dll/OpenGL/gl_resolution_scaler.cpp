/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/OpenGL/gl_resolution_hazards.h"
#include "common/argument_reader.h"
#include "common/callbacks.h"
#include "gl_driver_functions.h"
#include "gl_resolution_scaler.h"
#include "gl_zero_filled_pixels.h"
#include "own_call_scope.h"
#include "render_scale_planner.h"
#include "resolution_hazard_gate.h"
#include "eye_image_limits.h"
#include <vector>

Stereo::ConverterDLL::GLResolutionScaler::GLResolutionScaler(const uint32_t&                    in_target_width,
                                                             const uint32_t&                    in_target_height,
                                                             Stereo::Core::RecipeStereoPlanner* in_core_ptr,
                                                             const Stereo::Core::LogFunc&       in_log_func)
    :m_asked_height(0),
     m_asked_width (0),
     m_core_ptr    (in_core_ptr),
     m_frame_height(0),
     m_frame_width (0),
     m_log_func    (in_log_func),
     m_max_extent  (0),
     m_picture     (),
     m_policy      (Stereo::Core::ResolutionPolicy::get_min_scale() ),
     m_real_height (0),
     m_real_width  (0),
     m_target_height(in_target_height),
     m_target_width (in_target_width)
{
    /* Stub */
}

void Stereo::ConverterDLL::GLResolutionScaler::forget_texture(const uint32_t& in_texture)
{
    m_scaled_texture_set.erase(in_texture);
    m_zero_storage_map.erase  (in_texture);
}

void Stereo::ConverterDLL::GLResolutionScaler::enlarge_zero_storage(const ZeroStorageLevelMap& in_level_map)
{
    constexpr GLenum UNPACK_ROW_LENGTH  = 0x0CF2;
    constexpr GLenum UNPACK_SKIP_PIXELS = 0x0CF4;
    constexpr GLenum UNPACK_SKIP_ROWS   = 0x0CF3;

    constexpr std::array<GLenum, 3> ORIGIN_MODE_ARRAY = {UNPACK_ROW_LENGTH,
                                                         UNPACK_SKIP_PIXELS,
                                                         UNPACK_SKIP_ROWS};

    const OwnCallScope   own_call_scope;
    std::array<GLint, 3> saved_array = {};

    /* The zeros are read from their start, whatever the application has set for its own uploads since. */
    for (size_t n_mode = 0;
                n_mode < ORIGIN_MODE_ARRAY.size();
              ++n_mode)
    {
        GLDriverFunctions::get().get_integerv_func_ptr(ORIGIN_MODE_ARRAY.at(n_mode),
                                                      &saved_array.at     (n_mode) );
        GLDriverFunctions::get().pixel_storei_func_ptr(ORIGIN_MODE_ARRAY.at(n_mode),
                                                       0);
    }

    for (const auto& level_pair : in_level_map)
    {
        const auto&    level  = level_pair.second;
        const uint32_t width  = m_policy.scale_extent(static_cast<uint32_t>(level.width) );
        const uint32_t height = m_policy.scale_extent(static_cast<uint32_t>(level.height) );

        require_texture_extents(width,
                                height);

        const std::vector<uint8_t> zero_pixel_u8_vec(GLZeroFilledPixels::get_n_scaled_bytes(level.n_bytes,
                                                                                            static_cast<uint64_t>(level.width) * static_cast<uint64_t>(level.height),
                                                                                            width,
                                                                                            height),
                                                     0);

        GLDriverFunctions::get().tex_image_2d_func_ptr(GL_TEXTURE_2D,
                                                       level_pair.first,
                                                       level.internal_format,
                                                       static_cast<GLsizei>(width),
                                                       static_cast<GLsizei>(height),
                                                       level.border,
                                                       static_cast<GLenum>(level.format),
                                                       static_cast<GLenum>(level.type),
                                                       zero_pixel_u8_vec.data() );
    }

    for (size_t n_mode = 0;
                n_mode < ORIGIN_MODE_ARRAY.size();
              ++n_mode)
    {
        GLDriverFunctions::get().pixel_storei_func_ptr(ORIGIN_MODE_ARRAY.at(n_mode),
                                                       saved_array.at      (n_mode) );
    }
}

uint32_t Stereo::ConverterDLL::GLResolutionScaler::get_asked_height() const
{
    return m_asked_height;
}

uint32_t Stereo::ConverterDLL::GLResolutionScaler::get_asked_width() const
{
    return m_asked_width;
}

const Stereo::Core::ResolutionPolicy& Stereo::ConverterDLL::GLResolutionScaler::get_policy() const
{
    return m_policy;
}

bool Stereo::ConverterDLL::GLResolutionScaler::has_default_unpack_origin() const
{
    constexpr GLenum UNPACK_ROW_LENGTH  = 0x0CF2;
    constexpr GLenum UNPACK_SKIP_PIXELS = 0x0CF4;
    constexpr GLenum UNPACK_SKIP_ROWS   = 0x0CF3;

    const OwnCallScope own_call_scope;
    GLint              row_length  = 0;
    GLint              skip_pixels = 0;
    GLint              skip_rows   = 0;

    GLDriverFunctions::get().get_integerv_func_ptr(UNPACK_ROW_LENGTH,
                                                   &row_length);
    GLDriverFunctions::get().get_integerv_func_ptr(UNPACK_SKIP_PIXELS,
                                                   &skip_pixels);
    GLDriverFunctions::get().get_integerv_func_ptr(UNPACK_SKIP_ROWS,
                                                   &skip_rows);

    return (row_length  == 0 &&
            skip_pixels == 0 &&
            skip_rows   == 0);
}

bool Stereo::ConverterDLL::GLResolutionScaler::is_identity() const
{
    return (m_policy.is_identity()           &&
            m_picture.x       == 0           &&
            m_picture.y       == 0           &&
            m_frame_height    == m_real_height &&
            m_frame_width     == m_real_width);
}

bool Stereo::ConverterDLL::GLResolutionScaler::is_null_pointer(const APIInterceptor::APIFunctionArgument& in_argument)
{
    bool result = false;

    if (in_argument.type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
    {
        const void* data_ptr = nullptr;
        uint32_t    n_bytes  = 0;

        /* A null pointer has no chunk, or a chunk of no bytes: an upload without data. Data that is present is a chunk with its bytes. */
        const bool has_chunk = APIInterceptor::get_data_chunk(in_argument.get_data_chunk_id(),
                                                             &data_ptr,
                                                             &n_bytes);

        result = (has_chunk == false ||
                  n_bytes   == 0);
    }
    else
    if (in_argument.type == APIInterceptor::ARGTYPE_VOID_PTR)
    {
        result = (in_argument.get_ptr() == nullptr);
    }

    return result;
}

bool Stereo::ConverterDLL::GLResolutionScaler::is_scaled_texture(const uint32_t& in_texture) const
{
    return (m_scaled_texture_set.find(in_texture) != m_scaled_texture_set.end() );
}

bool Stereo::ConverterDLL::GLResolutionScaler::is_zero_filled(const APIInterceptor::APIFunctionArgument& in_argument,
                                                              uint32_t*                                  out_n_bytes_ptr)
{
    const void* data_ptr = nullptr;
    uint32_t    n_bytes  = 0;
    bool        result   = false;

    if (in_argument.type != APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
    {
        goto end;
    }

    if (APIInterceptor::get_data_chunk(in_argument.get_data_chunk_id(),
                                      &data_ptr,
                                      &n_bytes) == false)
    {
        goto end;
    }

    result = GLZeroFilledPixels::is_zero_filled(data_ptr,
                                                n_bytes);

    if (result)
    {
        *out_n_bytes_ptr = n_bytes;
    }

end:
    return result;
}

bool Stereo::ConverterDLL::GLResolutionScaler::make_scaled_read(const uint32_t&                            in_n_arguments,
                                                                const APIInterceptor::APIFunctionArgument* in_arguments_ptr) const
{
    constexpr GLsizei READ_EXTENT = 1;

    SinglePixelRead read;
    const bool      is_identity = this->is_identity();
    const bool      is_read     = parse_single_pixel_read(in_n_arguments,
                                                          in_arguments_ptr,
                                                         &read);
    bool            result      = false;

    if (is_read                  &&
        is_identity    == false  &&
        m_asked_height != 0      &&
        m_asked_width  != 0      &&
        m_real_height  != 0      &&
        m_real_width   != 0)
    {
        /* The pixel under the center of the pixel the application names. If the application names a pixel outside the window, the nearest pixel inside it is used. */
        const uint32_t x_real = m_policy.scale_pixel_coordinate(read.x,
                                                                m_asked_width,
                                                                m_real_width);
        const uint32_t y_real = m_policy.scale_pixel_coordinate(read.y,
                                                                m_asked_height,
                                                                m_real_height);

        const uint32_t x_frame = m_picture.x + x_real;
        const uint32_t y_frame = m_picture.y + y_real;

        const OwnCallScope own_call_scope;

        /* The framebuffer that is read is the one the application renders to. The pixel is written into the application's own buffer, using the pixel packing the application set. */
        GLDriverFunctions::get().read_pixels_func_ptr(static_cast<GLint>(x_frame),
                                                      static_cast<GLint>(y_frame),
                                                      READ_EXTENT,
                                                      READ_EXTENT,
                                                      static_cast<GLenum>(read.format),
                                                      static_cast<GLenum>(read.type),
                                                      read.pixels_ptr);

        result = true;
    }

    return result;
}

bool Stereo::ConverterDLL::GLResolutionScaler::on_pre(const APIInterceptor::APIFunction&         in_function,
                                                      const uint32_t&                            in_n_arguments,
                                                      const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                      const uint32_t&                            in_bound_texture)
{
    constexpr GLenum TEXTURE_2D = 0x0DE1;

    Analysis::APIDumpAnalysis::ResolutionHazard hazard = Analysis::APIDumpAnalysis::ResolutionHazard::SIZE_QUERIES;
    bool                                        result = false;

    /* A read of bytes from the framebuffer is made here, from the larger framebuffer, and the application receives what it would have received. */
    if (in_function == APIInterceptor::APIFUNCTION_GL_GLREADPIXELS)
    {
        result = make_scaled_read(in_n_arguments,
                                  in_arguments_ptr);
    }

    /* A call that cannot be made to match ends the application. */
    if (result == false)
    {
        const bool is_hazard = Analysis::APIDumpAnalysis::Frontends::GLResolutionHazards::classify(in_function,
                                                                                                   in_n_arguments,
                                                                                                   in_arguments_ptr,
                                                                                                  &hazard);

        if (is_hazard)
        {
            ResolutionHazardGate::require_unaffected_by_change(m_core_ptr,
                                                              is_identity() == false,
                                                              hazard);
        }
    }

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_GL_GLLINEWIDTH:
        case APIInterceptor::APIFUNCTION_GL_GLPOINTSIZE:
        {
            float size = 0.0f;

            if (in_n_arguments > 0                                       &&
                APIInterceptor::read_number(in_arguments_ptr[0],
                                           &size) )
            {
                const OwnCallScope own_call_scope;
                const float        scaled_size = size * m_policy.get_scale();

                if (in_function == APIInterceptor::APIFUNCTION_GL_GLLINEWIDTH)
                {
                    GLDriverFunctions::get().line_width_func_ptr(scaled_size);
                }
                else
                {
                    GLDriverFunctions::get().point_size_func_ptr(scaled_size);
                }

                result = true;
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_GL_GLSCISSOR:
        case APIInterceptor::APIFUNCTION_GL_GLVIEWPORT:
        {
            std::array<int32_t, 4> value_array = {};
            bool                   is_read     = (in_n_arguments > 3);

            for (uint32_t n_argument = 0;
                          n_argument < 4 && is_read;
                        ++n_argument)
            {
                is_read = APIInterceptor::read_number(in_arguments_ptr[n_argument],
                                                     &value_array.at(n_argument) );
            }

            /* A box with a negative corner or size is left for the driver to reject. */
            if (is_read                    &&
                value_array.at(0) >= 0     &&
                value_array.at(1) >= 0     &&
                value_array.at(2) >= 0     &&
                value_array.at(3) >= 0)
            {
                const OwnCallScope      own_call_scope;
                Stereo::Core::PixelRect rect;

                rect.height = static_cast<uint32_t>(value_array.at(3) );
                rect.width  = static_cast<uint32_t>(value_array.at(2) );
                rect.x      = static_cast<uint32_t>(value_array.at(0) );
                rect.y      = static_cast<uint32_t>(value_array.at(1) );

                /* A viewport may be larger than the window. That is the application's choice, so it is scaled without limits. The scissor box is kept within the framebuffer. */
                rect = (in_function == APIInterceptor::APIFUNCTION_GL_GLSCISSOR) ? m_policy.scale_rect(rect,
                                                                                                       m_real_width,
                                                                                                       m_real_height)
                                                                                 : m_policy.scale_rect(rect);

                /* The picture sits inside the eye image. */
                rect.x += m_picture.x;
                rect.y += m_picture.y;

                if (in_function == APIInterceptor::APIFUNCTION_GL_GLSCISSOR)
                {
                    GLDriverFunctions::get().scissor_func_ptr(static_cast<GLint>(rect.x),
                                                              static_cast<GLint>(rect.y),
                                                              static_cast<GLsizei>(rect.width),
                                                              static_cast<GLsizei>(rect.height) );
                }
                else
                {
                    GLDriverFunctions::get().viewport_func_ptr(static_cast<GLint>(rect.x),
                                                               static_cast<GLint>(rect.y),
                                                               static_cast<GLsizei>(rect.width),
                                                               static_cast<GLsizei>(rect.height) );
                }

                result = true;
            }

            break;
        }

        case APIInterceptor::APIFUNCTION_GL_GLTEXIMAGE2D:
        case APIInterceptor::APIFUNCTION_GL_GLTEXSUBIMAGE2D:
        {
            constexpr uint32_t ARGUMENT_BORDER          = 5;
            constexpr uint32_t ARGUMENT_FORMAT          = 6;
            constexpr uint32_t ARGUMENT_HEIGHT          = 4;
            constexpr uint32_t ARGUMENT_INTERNAL_FORMAT = 2;
            constexpr uint32_t ARGUMENT_LEVEL           = 1;
            constexpr uint32_t ARGUMENT_TYPE            = 7;
            constexpr uint32_t ARGUMENT_WIDTH           = 3;
            constexpr uint32_t N_LOGGED_TEXTURES_MAX    = 12;
            constexpr uint32_t N_TEX_IMAGE_ARGUMENTS    = 9;
            constexpr uint32_t PIXELS_ARGUMENT          = 8;

            const bool is_scaled_destination = is_scaled_texture(in_bound_texture);

            /* Pixels given to a texture that has room for more pixels than the application knows about cannot be made to match. */
            if (in_function == APIInterceptor::APIFUNCTION_GL_GLTEXSUBIMAGE2D)
            {
                /* A texture that began as zeros and gets pixels is one that the application fills itself. */
                m_zero_storage_map.erase(in_bound_texture);

                if (is_scaled_destination)
                {
                    ResolutionHazardGate::require_unaffected_by_change(m_core_ptr,
                                                                      is_identity() == false,
                                                                      Analysis::APIDumpAnalysis::ResolutionHazard::TEXTURE_UPLOADS_TO_RENDER_TARGETS);
                }
            }
            else
            if (in_n_arguments == N_TEX_IMAGE_ARGUMENTS)
            {
                uint32_t target = 0;

                if (APIInterceptor::read_number(in_arguments_ptr[0],
                                               &target)              &&
                    target == TEXTURE_2D)
                {
                    const auto& pixels_argument = in_arguments_ptr[PIXELS_ARGUMENT];
                    const bool  is_null_storage = is_null_pointer(pixels_argument);
                    uint32_t    n_zero_bytes    = 0;
                    bool        is_zero_storage = false;

                    /* A buffer of zeros gives storage without pixels as well, if the unpacking reads it from its start: the program copies over it. */
                    if (is_null_storage == false)
                    {
                        is_zero_storage = is_zero_filled(pixels_argument,
                                                        &n_zero_bytes);
                    }

                    if (is_zero_storage)
                    {
                        is_zero_storage = has_default_unpack_origin();
                    }

                    std::array<int32_t, N_TEX_IMAGE_ARGUMENTS> value_array = {};
                    bool                                       is_read     = true;

                    for (uint32_t n_argument = 1;
                                  n_argument < PIXELS_ARGUMENT;
                                ++n_argument)
                    {
                        is_read &= APIInterceptor::read_number(in_arguments_ptr[n_argument],
                                                              &value_array.at(n_argument) );
                    }

                    const bool is_size_read = (is_read                                &&
                                               value_array.at(ARGUMENT_WIDTH)  >= 0   &&
                                               value_array.at(ARGUMENT_HEIGHT) >= 0);

                    if (is_zero_storage)
                    {
                        /* Zeros alone do not say that the application renders to the texture: it may fill it with pixels later. It is left as the
                         * application makes it, and is enlarged if a copy into it comes first (see scale_copy()).
                         */
                        if (is_size_read &&
                            in_bound_texture != 0)
                        {
                            auto& level = m_zero_storage_map[in_bound_texture][value_array.at(ARGUMENT_LEVEL)];

                            level.border          = value_array.at(ARGUMENT_BORDER);
                            level.format          = static_cast<uint32_t>(value_array.at(ARGUMENT_FORMAT) );
                            level.height          = value_array.at(ARGUMENT_HEIGHT);
                            level.internal_format = value_array.at(ARGUMENT_INTERNAL_FORMAT);
                            level.n_bytes         = n_zero_bytes;
                            level.type            = static_cast<uint32_t>(value_array.at(ARGUMENT_TYPE) );
                            level.width           = value_array.at(ARGUMENT_WIDTH);

                            m_scaled_texture_set.erase(in_bound_texture);
                        }
                    }
                    else
                    if (is_null_storage)
                    {
                        /* Reserves room for what the application will copy from the framebuffer: the texture grows by the same scale as the framebuffer. */
                        if (is_size_read)
                        {
                            const OwnCallScope own_call_scope;
                            const uint32_t     width  = m_policy.scale_extent(static_cast<uint32_t>(value_array.at(ARGUMENT_WIDTH) ) );
                            const uint32_t     height = m_policy.scale_extent(static_cast<uint32_t>(value_array.at(ARGUMENT_HEIGHT) ) );

                            require_texture_extents(width,
                                                    height);

                            GLDriverFunctions::get().tex_image_2d_func_ptr(target,
                                                                           value_array.at(ARGUMENT_LEVEL),
                                                                           value_array.at(ARGUMENT_INTERNAL_FORMAT),
                                                                           static_cast<GLsizei>(width),
                                                                           static_cast<GLsizei>(height),
                                                                           value_array.at(ARGUMENT_BORDER),
                                                                           static_cast<GLenum>(value_array.at(ARGUMENT_FORMAT) ),
                                                                           static_cast<GLenum>(value_array.at(ARGUMENT_TYPE) ),
                                                                           nullptr);

                            m_zero_storage_map.erase(in_bound_texture);

                            if (in_bound_texture != 0)
                            {
                                m_scaled_texture_set.insert(in_bound_texture);
                            }

                            if (m_scaled_texture_set.size() <= N_LOGGED_TEXTURES_MAX)
                            {
                                m_log_func("The texture "                                   +
                                           std::to_string(in_bound_texture)                 +
                                           " (storage without pixels) is made "             +
                                           std::to_string(width)                            +
                                           " x "                                            +
                                           std::to_string(height)                           +
                                           " instead of "                                   +
                                           std::to_string(value_array.at(ARGUMENT_WIDTH) )  +
                                           " x "                                            +
                                           std::to_string(value_array.at(ARGUMENT_HEIGHT) ) );
                            }

                            result = true;
                        }
                    }
                    else
                    {
                        m_zero_storage_map.erase(in_bound_texture);

                        if (is_scaled_destination)
                        {
                            ResolutionHazardGate::require_unaffected_by_change(m_core_ptr,
                                                                              is_identity() == false,
                                                                              Analysis::APIDumpAnalysis::ResolutionHazard::TEXTURE_UPLOADS_TO_RENDER_TARGETS);
                        }
                    }
                }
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

bool Stereo::ConverterDLL::GLResolutionScaler::parse_single_pixel_read(const uint32_t&                            in_n_arguments,
                                                                       const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                                       SinglePixelRead*                           out_read_ptr)
{
    constexpr size_t   ARGUMENT_FORMAT    = 4;
    constexpr size_t   ARGUMENT_HEIGHT    = 3;
    constexpr size_t   ARGUMENT_TYPE      = 5;
    constexpr size_t   ARGUMENT_WIDTH     = 2;
    constexpr size_t   ARGUMENT_X         = 0;
    constexpr size_t   ARGUMENT_Y         = 1;
    constexpr uint32_t FORMAT_RGB         = 0x1907;
    constexpr size_t   N_NUMBER_ARGUMENTS = 6; /* x, y, width, height, format, type */
    constexpr uint32_t N_READ_ARGUMENTS   = 7;
    constexpr uint32_t PIXELS_ARGUMENT    = 6;
    constexpr int64_t  READ_EXTENT        = 1;
    constexpr uint32_t TYPE_UNSIGNED_BYTE = 0x1401;

    bool                                    result      = false;
    std::array<int64_t, N_NUMBER_ARGUMENTS> value_array = {};

    if (in_n_arguments < N_READ_ARGUMENTS)
    {
        goto end;
    }

    /* The pixel buffer must be an application pointer: not an offset into a driver buffer, and not null. */
    if (in_arguments_ptr[PIXELS_ARGUMENT].type != APIInterceptor::ARGTYPE_VOID_PTR)
    {
        goto end;
    }

    if (is_null_pointer(in_arguments_ptr[PIXELS_ARGUMENT]) )
    {
        goto end;
    }

    for (uint32_t n_argument = 0;
                  n_argument < value_array.size();
                ++n_argument)
    {
        if (APIInterceptor::read_number(in_arguments_ptr[n_argument],
                                       &value_array.at(n_argument) ) == false)
        {
            goto end;
        }
    }

    {
        const uint32_t format = static_cast<uint32_t>(value_array.at(ARGUMENT_FORMAT) );
        const int64_t  height = value_array.at(ARGUMENT_HEIGHT);
        const uint32_t type   = static_cast<uint32_t>(value_array.at(ARGUMENT_TYPE) );
        const int64_t  width  = value_array.at(ARGUMENT_WIDTH);

        /* Only one kind of read is made here: one pixel of byte colors. Any other read cannot be made to match. */
        if (width  != READ_EXTENT        ||
            height != READ_EXTENT        ||
            format != FORMAT_RGB         ||
            type   != TYPE_UNSIGNED_BYTE)
        {
            goto end;
        }

        out_read_ptr->format     = format;
        out_read_ptr->pixels_ptr = const_cast<void*>(in_arguments_ptr[PIXELS_ARGUMENT].get_ptr() );
        out_read_ptr->type       = type;
        out_read_ptr->x          = value_array.at(ARGUMENT_X);
        out_read_ptr->y          = value_array.at(ARGUMENT_Y);

        result = true;
    }

end:
    return result;
}

void Stereo::ConverterDLL::GLResolutionScaler::plan(const uint32_t&          in_asked_width,
                                                    const uint32_t&          in_asked_height,
                                                    const uint32_t&          in_max_extent,
                                                    uint32_t*                out_frame_width_ptr,
                                                    uint32_t*                out_frame_height_ptr,
                                                    Stereo::Core::PixelRect* out_picture_ptr)
{
    const Stereo::Core::ResolutionPolicy policy(RenderScalePlanner::choose_scale(m_target_width,
                                                                                 m_target_height,
                                                                                 in_asked_width,
                                                                                 in_asked_height,
                                                                                 in_max_extent) );

    /* A window that changes size gets the scale for its new size. The application states its pixel values again for the new size, and those are scaled. */
    const bool is_new_size = (policy.get_scale() != m_policy.get_scale() ||
                              in_asked_height    != m_asked_height       ||
                              in_asked_width     != m_asked_width);

    if (is_new_size)
    {
        m_log_func(RenderScalePlanner::describe_resize("framebuffer",
                                                       in_asked_width,
                                                       in_asked_height,
                                                       policy.scale_extent(in_asked_width),
                                                       policy.scale_extent(in_asked_height),
                                                       policy.get_scale() ) );
    }

    m_asked_height = in_asked_height;
    m_asked_width  = in_asked_width;
    m_max_extent   = in_max_extent;
    m_policy      = policy;
    m_real_height = policy.scale_extent(in_asked_height);
    m_real_width  = policy.scale_extent(in_asked_width);

    {
        const EyeLayout layout = RenderScalePlanner::choose_layout(m_target_width,
                                                                   m_target_height,
                                                                   m_real_width,
                                                                   m_real_height,
                                                                   in_max_extent);

        m_frame_height = layout.frame_height;
        m_frame_width  = layout.frame_width;
        m_picture      = layout.picture;
    }

    if (is_new_size                      &&
        (m_frame_height != m_real_height ||
         m_frame_width  != m_real_width) )
    {
        m_log_func("The picture is placed in the eye image of " + std::to_string(m_frame_width) + " x " + std::to_string(m_frame_height) + ", at " + std::to_string(m_picture.x) + ", " + std::to_string(m_picture.y) );
    }

    m_core_ptr->require_supported(EyeImageLimits::fits(m_frame_width,
                                                       m_frame_height),
                                  RenderScalePlanner::describe_too_large(m_frame_width,
                                                                         m_frame_height,
                                                                         m_policy.get_scale() ) );

    *out_frame_height_ptr = m_frame_height;
    *out_frame_width_ptr  = m_frame_width;
    *out_picture_ptr      = m_picture;
}

void Stereo::ConverterDLL::GLResolutionScaler::require_texture_extents(const uint32_t& in_width,
                                                                       const uint32_t& in_height) const
{
    m_core_ptr->require_supported(m_max_extent == 0 ||
                                  (in_width  <= m_max_extent &&
                                   in_height <= m_max_extent),
                                  "A texture that the application renders to would be " + std::to_string(in_width) + " x " + std::to_string(in_height) +
                                  ", larger than the driver makes; lower the render scale");
}

void Stereo::ConverterDLL::GLResolutionScaler::scale_copy(const bool&             in_is_sub_image,
                                                          const uint32_t&         in_bound_texture,
                                                          std::array<int32_t, 8>* inout_value_array_ptr)
{
    /* The arguments are the target and the level, then: for a sub image, the offset in the texture (2, 3), the corner of the copied rectangle (4, 5)
     * and its size (6, 7); for glCopyTexImage2D, the format (2), the corner (3, 4), the size (5, 6) and the border (7).
     */
    const size_t corner_x_index = (in_is_sub_image) ? 4 : 3;
    const size_t size_width_index = corner_x_index + 2;

    auto& value_array = *inout_value_array_ptr;

    /* A copy into a texture that began as zeros shows that the application renders to it. A copy of a whole image replaces its storage. */
    const auto zero_storage_iterator = m_zero_storage_map.find(in_bound_texture);

    if (zero_storage_iterator != m_zero_storage_map.end() )
    {
        if (in_is_sub_image)
        {
            enlarge_zero_storage(zero_storage_iterator->second);

            m_scaled_texture_set.insert(in_bound_texture);

            m_log_func("The texture " + std::to_string(in_bound_texture) + ", which began as zeros, is copied into: it is made as many times larger as the framebuffer");
        }

        m_zero_storage_map.erase(zero_storage_iterator);
    }

    if (in_is_sub_image)
    {
        m_core_ptr->require_fast_path(is_scaled_texture(in_bound_texture),
                                      "The application copies part of the framebuffer to a texture (the number " + std::to_string(in_bound_texture) + ") that it gave pixels, which is not larger than it knows of (" + std::to_string(m_scaled_texture_set.size() ) + " textures are), while it is rendered larger than it asks");
    }
    else
    if (in_bound_texture != 0)
    {
        m_scaled_texture_set.insert(in_bound_texture);
    }

    if (value_array.at(corner_x_index)     >= 0 &&
        value_array.at(corner_x_index + 1) >= 0 &&
        value_array.at(size_width_index)   >= 0 &&
        value_array.at(size_width_index + 1) >= 0)
    {
        Stereo::Core::PixelRect rect;

        rect.height = static_cast<uint32_t>(value_array.at(size_width_index + 1) );
        rect.width  = static_cast<uint32_t>(value_array.at(size_width_index) );
        rect.x      = static_cast<uint32_t>(value_array.at(corner_x_index) );
        rect.y      = static_cast<uint32_t>(value_array.at(corner_x_index + 1) );

        if (in_is_sub_image)
        {
            rect = m_policy.scale_rect(rect,
                                       m_real_width,
                                       m_real_height);
        }
        else
        {
            /* A copy that makes the texture keeps its scaled size, also where the application copies more than its window holds (1024 x 1024 of an
             * 800 x 600 window): the texture coordinates it draws with are parts of that size. What lies outside the framebuffer is as undefined
             * as it is at the size the application asks for.
             */
            rect = m_policy.scale_rect(rect);

            require_texture_extents(rect.width,
                                    rect.height);
        }

        value_array.at(corner_x_index)       = static_cast<int32_t>(rect.x + m_picture.x);
        value_array.at(corner_x_index + 1)   = static_cast<int32_t>(rect.y + m_picture.y);
        value_array.at(size_width_index)     = static_cast<int32_t>(rect.width);
        value_array.at(size_width_index + 1) = static_cast<int32_t>(rect.height);

        if (in_is_sub_image)
        {
            value_array.at(2) = static_cast<int32_t>(m_policy.scale_extent(static_cast<uint32_t>(value_array.at(2) ) ) );
            value_array.at(3) = static_cast<int32_t>(m_policy.scale_extent(static_cast<uint32_t>(value_array.at(3) ) ) );
        }
    }
}
