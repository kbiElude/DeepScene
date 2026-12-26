/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "vr_player/app_catalog/dependency_finder.h"

#include "utils/files/directory_operations.h"
#include "utils/files/windows_path_encoding.h"
#include <Windows.h>

std::vector<VRPlayer::AppInstaller::DependencyPackage> VRPlayer::AppCatalog::DependencyFinder::find_missing(const AppEntry& in_app)
{
    Capture::InjectionLauncher::TargetArchitecture         architecture  = Capture::InjectionLauncher::TargetArchitecture::UNKNOWN;
    std::vector<std::string>                               directory_vec;
    std::string                                            error;
    std::vector<VRPlayer::AppInstaller::DependencyPackage> result_vec;

    if (in_app.dependency_package_vec.empty() )
    {
        goto end;
    }

    if (Capture::InjectionLauncher::Launcher::get_target_architecture(in_app.executable_path,
                                                                     &architecture,
                                                                     &error) == false)
    {
        /* The application is not downloaded yet, for example. Those that need old files are 32-bit. */
        architecture = Capture::InjectionLauncher::TargetArchitecture::X86;
    }

    directory_vec = get_search_directories(in_app,
                                           architecture);

    for (const auto& package : in_app.dependency_package_vec)
    {
        VRPlayer::AppInstaller::DependencyPackage missing_package = package;

        missing_package.file_vec.clear();

        for (const auto& file : package.file_vec)
        {
            const bool is_there = is_found(file.file_name,
                                           directory_vec,
                                           architecture);

            if (is_there == false)
            {
                missing_package.file_vec.push_back(file);
            }
        }

        if (missing_package.file_vec.empty() == false)
        {
            result_vec.push_back(missing_package);
        }
    }

end:
    return result_vec;
}

std::vector<std::string> VRPlayer::AppCatalog::DependencyFinder::get_search_directories(const AppEntry&                                       in_app,
                                                                                        const Capture::InjectionLauncher::TargetArchitecture& in_architecture)
{
    const std::string        executable_directory                  = Utils::Files::DirectoryOperations::get_parent_directory(in_app.executable_path);
    size_t                   n_path_character                      = 0;
    std::string              path_text;
    std::vector<std::string> result_vec;
    wchar_t                  system_directory_i16vec260[MAX_PATH]  = {};
    std::vector<wchar_t>     wide_path_vec;
    wchar_t                  windows_directory_i16vec260[MAX_PATH] = {};

    if (in_architecture == Capture::InjectionLauncher::TargetArchitecture::X86)
    {
        ::GetSystemWow64DirectoryW(system_directory_i16vec260,
                                   MAX_PATH);
    }
    else
    {
        ::GetSystemDirectoryW(system_directory_i16vec260,
                              MAX_PATH);
    }

    ::GetSystemWindowsDirectoryW(windows_directory_i16vec260,
                                 MAX_PATH);

    result_vec.push_back(executable_directory);
    result_vec.push_back(Utils::Files::WindowsPathEncoding::to_utf8(system_directory_i16vec260) );
    result_vec.push_back(Utils::Files::WindowsPathEncoding::to_utf8(windows_directory_i16vec260) );
    result_vec.push_back(in_app.working_directory);

    /* The application gets the PATH of this program. */
    {
        const DWORD n_characters = ::GetEnvironmentVariableW(L"PATH",
                                                             nullptr,
                                                             0);

        wide_path_vec.resize(n_characters + 1);

        ::GetEnvironmentVariableW(L"PATH",
                                  wide_path_vec.data(),
                                  n_characters);
    }

    path_text = Utils::Files::WindowsPathEncoding::to_utf8(wide_path_vec.data() );

    while (n_path_character < path_text.size() )
    {
        const size_t n_separator_character = path_text.find(';',
                                                            n_path_character);
        const size_t n_end_character       = (n_separator_character == std::string::npos) ? path_text.size()
                                                                                          : n_separator_character;

        result_vec.push_back(path_text.substr(n_path_character,
                                              n_end_character - n_path_character) );

        n_path_character = n_end_character + 1;
    }

    return result_vec;
}

bool VRPlayer::AppCatalog::DependencyFinder::is_found(const std::string&                                    in_file_name,
                                                      const std::vector<std::string>&                       in_directory_vec,
                                                      const Capture::InjectionLauncher::TargetArchitecture& in_architecture)
{
    bool result = false;

    for (const auto& directory : in_directory_vec)
    {
        Capture::InjectionLauncher::TargetArchitecture architecture = Capture::InjectionLauncher::TargetArchitecture::UNKNOWN;
        std::string                                    error;
        const std::string                              path         = directory +
                                                                      "\\"      +
                                                                      in_file_name;

        if (directory.empty() )
        {
            continue;
        }

        /* False, too, if there is no such file. Windows goes on past a DLL of the other architecture, and so does this. */
        if (Capture::InjectionLauncher::Launcher::get_target_architecture(path,
                                                                         &architecture,
                                                                         &error) )
        {
            if (architecture == in_architecture)
            {
                result = true;

                break;
            }
        }
    }

    return result;
}
