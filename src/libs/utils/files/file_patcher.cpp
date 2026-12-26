/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "utils/files/file_patcher.h"

#include <fstream>
#include "utils/files/sha256.h"
#include "utils/files/windows_path_encoding.h"

bool Utils::Files::FilePatcher::apply(const std::string&       in_path,
                                      const FilePatch&         in_patch,
                                      const std::atomic<bool>& in_is_cancelled,
                                      std::string*             out_error_ptr)
{
    std::fstream       file;
    std::string        hash_hex;
    bool               result    = false;
    const std::wstring wide_path = WindowsPathEncoding::to_wide(in_path);

    if (Sha256::hash_file(in_path,
                          in_is_cancelled,
                         &hash_hex,
                          out_error_ptr) == false)
    {
        goto end;
    }

    if (hash_hex == in_patch.patched_sha256_hex)
    {
        result = true;

        goto end;
    }

    if (hash_hex != in_patch.original_sha256_hex)
    {
        *out_error_ptr = in_path                                                     +
                         " is not the file which was expected, so it was not changed.";

        goto end;
    }

    file.open(wide_path,
              std::ios::binary | std::ios::in | std::ios::out);

    if (file.is_open() == false)
    {
        *out_error_ptr = "Cannot change " +
                         in_path;

        goto end;
    }

    for (const auto& edit : in_patch.edit_vec)
    {
        const bool has_expected_bytes = has_bytes(edit.n_first_byte,
                                                  edit.expected_u8_vec,
                                                 &file);

        if (has_expected_bytes == false)
        {
            *out_error_ptr = in_path                                         +
                             " does not have the expected bytes at "         +
                             std::to_string(edit.n_first_byte)               +
                             ", so it cannot be changed.";

            goto end;
        }

        file.seekp(static_cast<std::streamoff>(edit.n_first_byte) );
        file.write(reinterpret_cast<const char*>(edit.new_u8_vec.data() ),
                   static_cast<std::streamsize> (edit.new_u8_vec.size() ) );
    }

    file.close();

    if (file.fail() )
    {
        *out_error_ptr = "Cannot write to " +
                         in_path;

        goto end;
    }

    if (Sha256::hash_file(in_path,
                          in_is_cancelled,
                         &hash_hex,
                          out_error_ptr) == false)
    {
        goto end;
    }

    if (hash_hex != in_patch.patched_sha256_hex)
    {
        *out_error_ptr = in_path                                          +
                         " is not what it should be after the change.";

        goto end;
    }

    result = true;

end:
    return result;
}

bool Utils::Files::FilePatcher::has_bytes(const uint64_t&             in_n_first_byte,
                                          const std::vector<uint8_t>& in_expected_u8_vec,
                                          std::istream*               inout_file_ptr)
{
    const auto           n_bytes    = static_cast<std::streamsize>(in_expected_u8_vec.size() );
    std::vector<uint8_t> read_u8_vec(in_expected_u8_vec.size() );

    inout_file_ptr->seekg(static_cast<std::streamoff>(in_n_first_byte) );
    inout_file_ptr->read (reinterpret_cast<char*>(read_u8_vec.data() ),
                          n_bytes);

    return (inout_file_ptr->good() &&
            read_u8_vec == in_expected_u8_vec);
}

bool Utils::Files::FilePatcher::is_applied(const std::string& in_path,
                                           const FilePatch&   in_patch)
{
    const std::wstring wide_path = WindowsPathEncoding::to_wide(in_path);
    std::ifstream      file     (wide_path,
                                 std::ios::binary);
    const bool         has_edits = (in_patch.edit_vec.empty() == false);
    bool               result    = (has_edits == false ||
                                    file.is_open() );

    for (const auto& edit : in_patch.edit_vec)
    {
        if (result)
        {
            result = has_bytes(edit.n_first_byte,
                               edit.new_u8_vec,
                              &file);
        }
    }

    return result;
}
