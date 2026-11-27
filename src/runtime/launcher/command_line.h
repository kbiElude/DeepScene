/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_LAUNCHER_COMMAND_LINE_H
#define STEREO_LAUNCHER_COMMAND_LINE_H

#include "types.h"
#include <string>
#include <vector>

namespace Stereo
{
    namespace Launcher
    {
        class CommandLine
        {
        public:
            /* Returns false and sets the error if the arguments are invalid. The arguments do not include the program name. */
            static bool parse(const std::vector<std::string>& in_argument_vec,
                              Options*                        out_options_ptr,
                              std::string*                    out_error_ptr);

            static const char* get_usage_ptr();

        private:
            /* Reads a whole number of seconds, from 1 to 86400; false if the text is not one. */
            static bool parse_seconds(const std::string& in_text,
                                      uint32_t*          out_n_seconds_ptr);
        };
    }
}

#endif /* STEREO_LAUNCHER_COMMAND_LINE_H */
