/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef APPCATALOG_DEPENDENCY_FINDER_H
#define APPCATALOG_DEPENDENCY_FINDER_H

#include "capture/injection_launcher/launcher.h"
#include "vr_player/app_catalog/types.h"
#include <string>
#include <vector>

namespace VRPlayer
{
    namespace AppCatalog
    {
        /* Looks for the files that the recipe of an application lists as dependencies. */
        class DependencyFinder
        {
        public:
            /* Returns the packages that have to be got, with only the files that Windows would not find when it starts the application. This program can be of another
             * architecture than the application, so it cannot just load the DLLs to find out. It looks in the directories that Windows looks in, for a DLL of the
             * architecture of the application.
             */
            static std::vector<VRPlayer::AppInstaller::DependencyPackage> find_missing(const AppEntry& in_app);

        private:
            /* In the order of Windows: the directory of the executable, those of the system, the working directory and the PATH. */
            static std::vector<std::string> get_search_directories(const AppEntry&                                       in_app,
                                                                   const Capture::InjectionLauncher::TargetArchitecture& in_architecture);

            static bool is_found(const std::string&                                    in_file_name,
                                 const std::vector<std::string>&                       in_directory_vec,
                                 const Capture::InjectionLauncher::TargetArchitecture& in_architecture);
        };
    }
}

#endif /* APPCATALOG_DEPENDENCY_FINDER_H */
