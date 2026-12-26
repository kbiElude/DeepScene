/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "utils/files/cabinet_extractor.h"

#include "utils/files/windows_path_encoding.h"
#include <algorithm>
#include <cstring>
#include <fstream>
/* Needs the types of Windows.h. */
#include <Windows.h>
#include <SetupAPI.h>

static constexpr size_t N_CABINET_HEADER_BYTES = 36;      /* the fixed part of the header (CFHEADER)     */
static constexpr size_t N_CHUNK_BYTES          = 1 << 20; /* how much of a file is held in memory at once */

bool Utils::Files::CabinetExtractor::copy_attached_cabinet(const std::string&       in_program_path,
                                                           const std::string&       in_cabinet_path,
                                                           const std::atomic<bool>& in_is_cancelled,
                                                           std::string*             out_error_ptr)
{
    const std::wstring   wide_cabinet_path = WindowsPathEncoding::to_wide(in_cabinet_path);
    const std::wstring   wide_program_path = WindowsPathEncoding::to_wide(in_program_path);
    std::vector<uint8_t> chunk_u8_vec     (N_CHUNK_BYTES);
    uint64_t             n_bytes_left      = 0;
    uint64_t             n_first_byte      = 0;
    std::ofstream        cabinet_file;
    std::ifstream        program_file;
    bool                 result            = false;

    if (find_cabinet(in_program_path,
                     in_is_cancelled,
                    &n_first_byte,
                    &n_bytes_left) == false)
    {
        *out_error_ptr = (in_is_cancelled.load() ) ? std::string("Cancelled")
                                                   : "There is no cabinet in " +
                                                     in_program_path;

        goto end;
    }

    cabinet_file.open(wide_cabinet_path,
                      std::ios::binary);
    program_file.open(wide_program_path,
                      std::ios::binary);

    program_file.seekg(static_cast<std::streamoff>(n_first_byte) );

    while (n_bytes_left != 0     &&
           cabinet_file.good() &&
           program_file.good() )
    {
        const uint64_t        n_bytes_of_chunk  = std::min<uint64_t>          (n_bytes_left,
                                                                               N_CHUNK_BYTES);
        const std::streamsize n_bytes_to_stream = static_cast<std::streamsize>(n_bytes_of_chunk);

        if (in_is_cancelled.load() )
        {
            *out_error_ptr = "Cancelled";

            goto end;
        }

        program_file.read (reinterpret_cast<char*>(chunk_u8_vec.data() ),
                           n_bytes_to_stream);
        cabinet_file.write(reinterpret_cast<const char*>(chunk_u8_vec.data() ),
                           n_bytes_to_stream);

        n_bytes_left -= n_bytes_of_chunk;
    }

    cabinet_file.close();

    if (cabinet_file.fail() ||
        program_file.fail() )
    {
        *out_error_ptr = "Cannot write " +
                         in_cabinet_path;

        goto end;
    }

    result = true;

end:
    return result;
}

bool Utils::Files::CabinetExtractor::extract_files(const std::string&              in_cabinet_path,
                                                   const std::vector<CabinetFile>& in_file_vec,
                                                   const std::atomic<bool>&        in_is_cancelled,
                                                   std::string*                    out_error_ptr)
{
    ExtractContext     context;
    BOOL               is_read           = FALSE;
    bool               result            = false;
    const std::wstring wide_cabinet_path = WindowsPathEncoding::to_wide(in_cabinet_path);

    context.file_vec_ptr      = &in_file_vec;
    context.is_cancelled_ptr  = &in_is_cancelled;
    context.n_files_extracted = 0;

    is_read = ::SetupIterateCabinetW(wide_cabinet_path.c_str(),
                                     0, /* Reserved */
                                     on_cabinet_event,
                                    &context);

    if (is_read == FALSE)
    {
        const DWORD last_error = ::GetLastError();

        *out_error_ptr = "Cannot unpack "           +
                         in_cabinet_path            +
                         " (error "                 +
                         std::to_string(last_error) +
                         ")";
    }

    /* Windows can say that all went well although the callback stopped it. */
    if (context.error.empty() == false)
    {
        *out_error_ptr = context.error;

        goto end;
    }

    if (is_read == FALSE)
    {
        goto end;
    }

    if (context.n_files_extracted != in_file_vec.size() )
    {
        *out_error_ptr = in_cabinet_path                                    +
                         " does not have all the files that were expected.";

        goto end;
    }

    result = true;

end:
    return result;
}

bool Utils::Files::CabinetExtractor::find_cabinet(const std::string&       in_path,
                                                  const std::atomic<bool>& in_is_cancelled,
                                                  uint64_t*                out_n_first_byte_ptr,
                                                  uint64_t*                out_n_bytes_ptr)
{
    const std::wstring   wide_path          = WindowsPathEncoding::to_wide(in_path);
    std::vector<uint8_t> chunk_u8_vec      (N_CHUNK_BYTES);
    std::ifstream        file              (wide_path,
                                            std::ios::binary | std::ios::ate);
    const bool           is_open            = file.is_open();
    const uint64_t       n_file_bytes       = (is_open) ? static_cast<uint64_t>(file.tellg() )
                                                        : 0;
    uint64_t             n_first_chunk_byte = 0;
    bool                 result             = false;

    while (result                                      == false        &&
           in_is_cancelled.load()                      == false        &&
           n_first_chunk_byte + N_CABINET_HEADER_BYTES <= n_file_bytes)
    {
        const uint64_t n_bytes_of_chunk = std::min<uint64_t>(n_file_bytes - n_first_chunk_byte,
                                                             N_CHUNK_BYTES);
        const uint64_t n_positions      = n_bytes_of_chunk - N_CABINET_HEADER_BYTES + 1; /* where a whole header fits */

        file.seekg(static_cast<std::streamoff>(n_first_chunk_byte) );
        file.read (reinterpret_cast<char*>(chunk_u8_vec.data() ),
                   static_cast<std::streamsize>(n_bytes_of_chunk) );

        if (file.good() == false)
        {
            break;
        }

        for (uint64_t n_position = 0;
                      n_position < n_positions && result == false;
                    ++n_position)
        {
            const uint64_t n_first_byte = n_first_chunk_byte + n_position;

            if (is_cabinet_header(chunk_u8_vec.data() + n_position,
                                  n_file_bytes - n_first_byte,
                                  out_n_bytes_ptr) )
            {
                *out_n_first_byte_ptr = n_first_byte;
                result                = true;
            }
        }

        /* The chunks overlap by what a header needs, so one across their border is found. */
        n_first_chunk_byte += n_positions;
    }

    return result;
}

bool Utils::Files::CabinetExtractor::is_cabinet_header(const uint8_t*  in_header_ptr,
                                                       const uint64_t& in_n_bytes_max,
                                                       uint64_t*       out_n_bytes_ptr)
{
    /* Where the fields of a CFHEADER are. The reserved ones are 0, which tells a header from the four letters somewhere in a program. */
    constexpr size_t  N_FIRST_RESERVED_BYTE    = 4;
    constexpr size_t  N_MAJOR_VERSION_BYTE     = 25;
    constexpr size_t  N_MINOR_VERSION_BYTE     = 24;
    constexpr size_t  N_SECOND_RESERVED_BYTE   = 12;
    constexpr size_t  N_SIGNATURE_BYTES        = 4;
    constexpr char    SIGNATURE_I8VEC5[]       = "MSCF";
    constexpr size_t  N_SIZE_BYTE              = 8;

    uint32_t  first_reserved_field  = 0;
    uint32_t  n_cabinet_bytes       = 0;
    bool      result                = false;
    uint32_t  second_reserved_field = 0;
    const int signature_difference  = std::memcmp(in_header_ptr,
                                                  SIGNATURE_I8VEC5,
                                                  N_SIGNATURE_BYTES);

    if (signature_difference == 0)
    {
        std::memcpy(&first_reserved_field,
                    in_header_ptr + N_FIRST_RESERVED_BYTE,
                    sizeof(uint32_t) );
        std::memcpy(&n_cabinet_bytes,
                    in_header_ptr + N_SIZE_BYTE,
                    sizeof(uint32_t) );
        std::memcpy(&second_reserved_field,
                    in_header_ptr + N_SECOND_RESERVED_BYTE,
                    sizeof(uint32_t) );

        result = (first_reserved_field                == 0                      &&
                  second_reserved_field               == 0                      &&
                  in_header_ptr[N_MAJOR_VERSION_BYTE] == 1                      &&
                  in_header_ptr[N_MINOR_VERSION_BYTE] == 3                      &&
                  n_cabinet_bytes                     >= N_CABINET_HEADER_BYTES &&
                  n_cabinet_bytes                     <= in_n_bytes_max);
    }

    if (result)
    {
        *out_n_bytes_ptr = n_cabinet_bytes;
    }

    return result;
}

unsigned int __stdcall Utils::Files::CabinetExtractor::on_cabinet_event(void*        in_context_ptr,
                                                                        unsigned int in_event,
                                                                        uintptr_t    in_parameter_1,
                                                                        uintptr_t    in_parameter_2)
{
    auto*        context_ptr = static_cast<ExtractContext*>(in_context_ptr);
    unsigned int result      = NO_ERROR;

    switch (in_event)
    {
        case SPFILENOTIFY_CABINETINFO:
        {
            /* Says what the cabinet is. Nothing to do. */
            break;
        }

        case SPFILENOTIFY_FILEINCABINET:
        {
            auto*             file_info_ptr   = reinterpret_cast<FILE_IN_CABINET_INFO_W*>(in_parameter_1);
            const std::string name_in_cabinet = WindowsPathEncoding::to_utf8             (file_info_ptr->NameInCabinet);

            result = FILEOP_SKIP;

            if (context_ptr->is_cancelled_ptr->load() )
            {
                context_ptr->error = "Cancelled";
                result             = FILEOP_ABORT;

                break;
            }

            for (const auto& file : *context_ptr->file_vec_ptr)
            {
                if (file.name_in_cabinet == name_in_cabinet)
                {
                    const std::wstring wide_output_path = WindowsPathEncoding::to_wide(file.output_path);
                    const size_t       n_characters     = wide_output_path.size();

                    if (n_characters >= MAX_PATH)
                    {
                        context_ptr->error = "This path is too long: " +
                                             file.output_path;
                        result             = FILEOP_ABORT;
                    }
                    else
                    {
                        ::wcscpy_s(file_info_ptr->FullTargetName,
                                   MAX_PATH,
                                   wide_output_path.c_str() );

                        result = FILEOP_DOIT;
                    }
                }
            }

            break;
        }

        case SPFILENOTIFY_FILEEXTRACTED:
        {
            const auto* paths_ptr = reinterpret_cast<const FILEPATHS_W*>(in_parameter_1);

            result = paths_ptr->Win32Error;

            if (result == NO_ERROR)
            {
                ++context_ptr->n_files_extracted;
            }

            break;
        }

        default:
        {
            /* SPFILENOTIFY_NEEDNEWCABINET, or an event of a later Windows: a cabinet that goes on in another file is not read. */
            context_ptr->error = "The cabinet has more parts, which is not supported.";
            result             = ERROR_NOT_SUPPORTED;

            break;
        }
    }

    (void) in_parameter_2;

    return result;
}
