/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef UTILS_FILES_CABINET_EXTRACTOR_H
#define UTILS_FILES_CABINET_EXTRACTOR_H

#include "utils/files/types.h"
#include <atomic>
#include <stdint.h>
#include <string>
#include <vector>

namespace Utils
{
    namespace Files
    {
        /* Takes files out of cabinets (.cab), the archives of Microsoft's installers, with what Windows has for them. A name in a cabinet is only compared and
         * never used as a path, so a cabinet cannot write anywhere else than the caller says.
         */
        class CabinetExtractor
        {
        public:
            /* Copies the cabinet that is attached to a program (an installer which unpacks itself) to a file of its own. The program is read, not run. If there
             * are several cabinets, it is the first.
             */
            static bool copy_attached_cabinet(const std::string&       in_program_path,
                                              const std::string&       in_cabinet_path,
                                              const std::atomic<bool>& in_is_cancelled,
                                              std::string*             out_error_ptr);

            /* Returns false and sets the error if one of the files is not in the cabinet. Files already written are left in place. */
            static bool extract_files(const std::string&              in_cabinet_path,
                                      const std::vector<CabinetFile>& in_file_vec,
                                      const std::atomic<bool>&        in_is_cancelled,
                                      std::string*                    out_error_ptr);

        private:
            /* What on_cabinet_event() needs. Windows passes it on as a pointer to anything. */
            struct ExtractContext
            {
                std::string                     error;
                const std::vector<CabinetFile>* file_vec_ptr;
                const std::atomic<bool>*        is_cancelled_ptr;
                size_t                          n_files_extracted;
            };

            /* Finds the first cabinet in the file. Returns false if there is none. */
            static bool find_cabinet(const std::string&       in_path,
                                     const std::atomic<bool>& in_is_cancelled,
                                     uint64_t*                out_n_first_byte_ptr,
                                     uint64_t*                out_n_bytes_ptr);

            /* True if a cabinet of at most in_n_bytes_max bytes starts here. Sets its size. */
            static bool is_cabinet_header(const uint8_t*  in_header_ptr,
                                          const uint64_t& in_n_bytes_max,
                                          uint64_t*       out_n_bytes_ptr);

            /* Called by Windows for each file in a cabinet (a PSP_FILE_CALLBACK_W). */
            static unsigned int __stdcall on_cabinet_event(void*        in_context_ptr,
                                                           unsigned int in_event,
                                                           uintptr_t    in_parameter_1,
                                                           uintptr_t    in_parameter_2);
        };
    }
}

#endif /* UTILS_FILES_CABINET_EXTRACTOR_H */
