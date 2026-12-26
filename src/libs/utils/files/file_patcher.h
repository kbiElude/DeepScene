/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef UTILS_FILES_FILE_PATCHER_H
#define UTILS_FILES_FILE_PATCHER_H

#include "utils/files/types.h"
#include <atomic>
#include <istream>
#include <string>

namespace Utils
{
    namespace Files
    {
        /* Changes a few bytes of a file that is known by its hash, for example a flag in the header of a program. */
        class FilePatcher
        {
        public:
            /* Makes the edits in the file itself. A file that has them already is left as it is. Returns false and sets the error if the file is not the one that
             * the patch is for, if the result is not the expected one, or if in_is_cancelled is set. The file can be half changed then, so patch a copy that
             * nothing uses yet.
             */
            static bool apply(const std::string&       in_path,
                              const FilePatch&         in_patch,
                              const std::atomic<bool>& in_is_cancelled,
                              std::string*             out_error_ptr);

            /* Whether the file has the new bytes of every edit. Reads only those bytes, so it is fast for a file of any size. */
            static bool is_applied(const std::string& in_path,
                                   const FilePatch&   in_patch);

        private:
            /* Reads as many bytes as in_expected_u8_vec has and compares them. */
            static bool has_bytes(const uint64_t&             in_n_first_byte,
                                  const std::vector<uint8_t>& in_expected_u8_vec,
                                  std::istream*               inout_file_ptr);
        };
    }
}

#endif /* UTILS_FILES_FILE_PATCHER_H */
