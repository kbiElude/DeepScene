/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "vr_player/app_catalog/required_file_finder.h"

#include "utils/files/directory_operations.h"
#include "utils/files/windows_path_encoding.h"
#include <Windows.h>

std::vector<std::string> VRPlayer::AppCatalog::RequiredFileFinder::find_missing(const AppEntry& in_app)
{
    const std::string        executable_directory = Utils::Files::DirectoryOperations::get_parent_directory(in_app.executable_path);
    std::vector<std::string> result_vec;
    const std::string        system_directory     = get_system_directory();

    for (const auto& file_name : in_app.required_files.file_name_vec)
    {
        const std::string path_in_system_directory = system_directory +
                                                     "\\"             +
                                                     file_name;
        const std::string path_next_to_executable  = executable_directory +
                                                     "\\"                 +
                                                     file_name;
        const bool        is_in_system_directory   = Utils::Files::DirectoryOperations::is_file(path_in_system_directory);
        const bool        is_next_to_executable    = Utils::Files::DirectoryOperations::is_file(path_next_to_executable);

        if (is_in_system_directory == false &&
            is_next_to_executable  == false)
        {
            result_vec.push_back(file_name);
        }
    }

    return result_vec;
}

std::string VRPlayer::AppCatalog::RequiredFileFinder::get_system_directory()
{
    wchar_t path_i16vec260[MAX_PATH] = {};

    ::GetSystemWow64DirectoryW(path_i16vec260,
                               MAX_PATH);

    return Utils::Files::WindowsPathEncoding::to_utf8(path_i16vec260);
}
