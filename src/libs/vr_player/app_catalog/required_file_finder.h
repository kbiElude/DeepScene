/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef APPCATALOG_REQUIRED_FILE_FINDER_H
#define APPCATALOG_REQUIRED_FILE_FINDER_H

#include "vr_player/app_catalog/types.h"
#include <string>
#include <vector>

namespace VRPlayer
{
    namespace AppCatalog
    {
        /* Looks for the files that an application needs and that the person has to get (see RequiredFiles). */
        class RequiredFileFinder
        {
        public:
            /* Returns the names of the files that are not there yet. A file is there if it is in the directory of the executable or in the system directory for
             * 32-bit programs, which are the places where Windows looks for the DLLs of an application of the catalog.
             */
            static std::vector<std::string> find_missing(const AppEntry& in_app);

        private:
            static std::string get_system_directory();
        };
    }
}

#endif /* APPCATALOG_REQUIRED_FILE_FINDER_H */
