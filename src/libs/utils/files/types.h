/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef UTILS_FILES_TYPES_H
#define UTILS_FILES_TYPES_H

#include <stdint.h>
#include <string>
#include <vector>

namespace Utils
{
    namespace Files
    {
        /* A file to take out of a cabinet (see CabinetExtractor). */
        struct CabinetFile
        {
            std::string name_in_cabinet;
            std::string output_path;
        };

        /* Bytes of a file that are replaced by as many others. */
        struct FileEdit
        {
            std::vector<uint8_t> expected_u8_vec;   /* what the file has there; as many as new_u8_vec */
            std::vector<uint8_t> new_u8_vec;
            uint64_t             n_first_byte = 0;  /* counted from the start of the file             */
        };

        /* A change to one known file (see FilePatcher). There is nothing to change if it has no edits. */
        struct FilePatch
        {
            std::vector<FileEdit> edit_vec;
            std::string           original_sha256_hex; /* of the file before the edits, as lower-case hex */
            std::string           patched_sha256_hex;  /* of the file after the edits                     */
        };
    }
}

#endif /* UTILS_FILES_TYPES_H */
