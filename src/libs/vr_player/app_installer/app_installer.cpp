/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "utils/files/cabinet_extractor.h"
#include "utils/files/directory_operations.h"
#include "utils/files/file_patcher.h"
#include "utils/files/windows_path_encoding.h"
#include "utils/files/sha256.h"
#include "utils/files/zip_extractor.h"
#include "vr_player/app_installer/app_installer.h"
#include <Windows.h>
#include <algorithm>

VRPlayer::AppInstaller::AppInstaller::AppInstaller(Utils::Files::IDownloader* in_downloader_ptr)
    :m_downloader_ptr(in_downloader_ptr),
     m_is_busy       (false),
     m_is_cancelled  (false)
{
    /* Nothing to do. */
}

VRPlayer::AppInstaller::AppInstaller::~AppInstaller()
{
    cancel();

    if (m_thread.joinable() )
    {
        m_thread.join();
    }
}

void VRPlayer::AppInstaller::AppInstaller::cancel()
{
    m_is_cancelled = true;
}

bool VRPlayer::AppInstaller::AppInstaller::download_and_check(const DownloadSource& in_source,
                                                              const std::string&    in_subject,
                                                              const std::string&    in_file_path,
                                                              std::string*          out_error_ptr)
{
    Utils::Files::ProgressCallback download_func;
    std::string                    hash_hex;
    bool                           is_downloaded     = false;
    std::string                    mirror_error_text;
    bool                           result            = false;

    download_func = [this, &in_source](const uint64_t& in_n_bytes_done,
                                       const uint64_t& in_n_bytes_total)
    {
        set_progress(InstallPhase::DOWNLOADING,
                     "Downloading",
                     in_n_bytes_done,
                     (in_n_bytes_total != 0) ? in_n_bytes_total
                                             : in_source.n_archive_bytes);
    };

    for (size_t n_url = 0;
                n_url < in_source.url_vec.size();
              ++n_url)
    {
        const std::string progress_text = "Downloading from " + get_host(in_source.url_vec.at(n_url) );
        std::string       url_error;

        set_progress(InstallPhase::DOWNLOADING,
                     progress_text,
                     0,
                     in_source.n_archive_bytes);

        if (m_downloader_ptr->download(in_source.url_vec.at(n_url),
                                       in_file_path,
                                       m_is_cancelled,
                                       download_func,
                                      &url_error) )
        {
            is_downloaded = true;

            break;
        }

        if (m_is_cancelled.load() )
        {
            *out_error_ptr = "Cancelled";

            goto end;
        }

        mirror_error_text += "\n"                                   +
                             get_host(in_source.url_vec.at(n_url) ) +
                             ": "                                   +
                             url_error;
    }

    if (is_downloaded == false)
    {
        *out_error_ptr = in_subject                  +
                         " could not be downloaded." +
                         mirror_error_text;

        if (in_source.page_url.empty() == false)
        {
            *out_error_ptr += "\n\nIt can be downloaded by hand from " +
                              in_source.page_url;
        }

        goto end;
    }

    set_progress(InstallPhase::VERIFYING,
                 "Checking the download",
                 0,
                 0);

    if (Utils::Files::Sha256::hash_file(in_file_path,
                                        m_is_cancelled,
                                       &hash_hex,
                                        out_error_ptr) == false)
    {
        goto end;
    }

    if (hash_hex != in_source.sha256_hex)
    {
        *out_error_ptr = "The download is not the file which was expected, so it was not used.";

        goto end;
    }

    result = true;

end:
    return result;
}

std::string VRPlayer::AppInstaller::AppInstaller::get_host(const std::string& in_url)
{
    const size_t n_scheme_separator_character = in_url.find("://");
    const size_t n_host_start_character       = (n_scheme_separator_character == std::string::npos) ? 0
                                                                                                    : n_scheme_separator_character + 3;
    const size_t n_host_end_character         = in_url.find_first_of("/:?",
                                                                     n_host_start_character);

    return in_url.substr(n_host_start_character,
                         (n_host_end_character == std::string::npos) ? std::string::npos
                                                                     : n_host_end_character - n_host_start_character);
}

VRPlayer::AppInstaller::InstallProgress VRPlayer::AppInstaller::AppInstaller::get_progress() const
{
    InstallProgress result;

    {
        std::lock_guard<std::mutex> state_lock(m_shared_state.progress_mutex);

        result = m_shared_state.progress;
    }

    return result;
}

std::string VRPlayer::AppInstaller::AppInstaller::get_write_error_text(const std::string& in_directory)
{
    return "DeepScene cannot write to "                                           +
           in_directory                                                           +
           ", so the application cannot be downloaded there.\n\nMove the folder "
           "of DeepScene to a place which you can write to, and start it again.";
}

bool VRPlayer::AppInstaller::AppInstaller::install_application(const InstallSpec& in_spec,
                                                               const std::string& in_staging_directory,
                                                               std::string*       out_error_ptr)
{
    const std::string              archive_path       = in_staging_directory +
                                                        "\\archive.zip";
    Utils::Files::ProgressCallback extract_func;
    bool                           result             = false;
    const std::string              unpacked_directory = in_staging_directory +
                                                        "\\unpacked";

    if (download_and_check(in_spec,
                           "The application",
                           archive_path,
                           out_error_ptr) == false)
    {
        goto end;
    }

    extract_func = [this](const uint64_t& in_n_bytes_done,
                          const uint64_t& in_n_bytes_total)
    {
        set_progress(InstallPhase::EXTRACTING,
                     "Unpacking",
                     in_n_bytes_done,
                     in_n_bytes_total);
    };

    set_progress(InstallPhase::EXTRACTING,
                 "Unpacking",
                 0,
                 0);

    if (Utils::Files::ZipExtractor::extract(archive_path,
                                            unpacked_directory,
                                            in_spec.n_unpacked_bytes_max,
                                            m_is_cancelled,
                                            extract_func,
                                           out_error_ptr) == false)
    {
        goto end;
    }

    if (in_spec.executable_patch.edit_vec.empty() == false)
    {
        const std::string executable_subpath       = in_spec.executable_path.substr(in_spec.install_directory.size() ); /* begins with the separator */
        const std::string unpacked_executable_path = unpacked_directory +
                                                     executable_subpath;

        set_progress(InstallPhase::PATCHING,
                     "Preparing the program",
                     0,
                     0);

        if (Utils::Files::FilePatcher::apply(unpacked_executable_path,
                                             in_spec.executable_patch,
                                             m_is_cancelled,
                                            out_error_ptr) == false)
        {
            goto end;
        }
    }

    /* The install directory is created only now, complete. An installation that did not finish leaves nothing that looks like an installed application. */
    if (Utils::Files::DirectoryOperations::is_directory(in_spec.install_directory) )
    {
        ::RemoveDirectoryW(Utils::Files::WindowsPathEncoding::to_wide(in_spec.install_directory).c_str() );
    }

    {
        const std::wstring wide_install_directory  = Utils::Files::WindowsPathEncoding::to_wide(in_spec.install_directory);
        const std::wstring wide_unpacked_directory = Utils::Files::WindowsPathEncoding::to_wide(unpacked_directory);

        if (::MoveFileExW(wide_unpacked_directory.c_str(),
                          wide_install_directory.c_str (),
                          0) == FALSE)
        {
            *out_error_ptr = "Cannot put the application in "  +
                             in_spec.install_directory         +
                             " (error "                        +
                             std::to_string(::GetLastError() ) +
                             ")";

            goto end;
        }
    }

    result = true;

end:
    return result;
}

bool VRPlayer::AppInstaller::AppInstaller::install_dependencies(const std::vector<DependencyPackage>& in_package_vec,
                                                                const std::string&                    in_directory,
                                                                const std::string&                    in_staging_directory,
                                                                std::string*                          out_error_ptr)
{
    const std::string attached_cabinet_path = in_staging_directory +
                                              "\\attached.cab";
    const std::string inner_cabinet_path    = in_staging_directory +
                                              "\\inner.cab";
    const std::string package_path          = in_staging_directory +
                                              "\\package.bin";
    bool              result                = false;
    const std::string unpacked_directory    = in_staging_directory +
                                              "\\unpacked";

    if (Utils::Files::DirectoryOperations::create_directories(unpacked_directory,
                                                              out_error_ptr) == false)
    {
        goto end;
    }

    for (const auto& package : in_package_vec)
    {
        const bool                             has_inner_cabinet = (package.cabinet_name.empty() == false);
        const std::string                      cabinet_path      = (has_inner_cabinet) ? inner_cabinet_path
                                                                                       : attached_cabinet_path;
        std::vector<Utils::Files::CabinetFile> file_vec;

        if (download_and_check(package,
                               "The package with the missing files",
                               package_path,
                               out_error_ptr) == false)
        {
            goto end;
        }

        set_progress(InstallPhase::EXTRACTING,
                     "Taking out the files",
                     0,
                     0);

        if (Utils::Files::CabinetExtractor::copy_attached_cabinet(package_path,
                                                                  attached_cabinet_path,
                                                                  m_is_cancelled,
                                                                  out_error_ptr) == false)
        {
            goto end;
        }

        if (has_inner_cabinet)
        {
            const std::vector<Utils::Files::CabinetFile> inner_cabinet_vec = {{package.cabinet_name,
                                                                               inner_cabinet_path}};

            if (Utils::Files::CabinetExtractor::extract_files(attached_cabinet_path,
                                                              inner_cabinet_vec,
                                                              m_is_cancelled,
                                                              out_error_ptr) == false)
            {
                goto end;
            }
        }

        for (const auto& file : package.file_vec)
        {
            const std::string unpacked_path = unpacked_directory +
                                              "\\"               +
                                              file.file_name;

            file_vec.push_back({file.name_in_package,
                                unpacked_path});
        }

        if (Utils::Files::CabinetExtractor::extract_files(cabinet_path,
                                                          file_vec,
                                                          m_is_cancelled,
                                                          out_error_ptr) == false)
        {
            goto end;
        }

        for (size_t n_file = 0;
                    n_file < file_vec.size();
                  ++n_file)
        {
            std::string hash_hex;

            if (Utils::Files::Sha256::hash_file(file_vec.at(n_file).output_path,
                                                m_is_cancelled,
                                               &hash_hex,
                                                out_error_ptr) == false)
            {
                goto end;
            }

            if (hash_hex != package.file_vec.at(n_file).sha256_hex)
            {
                *out_error_ptr = package.file_vec.at(n_file).file_name                       +
                                 " in the package is not the file which was expected, so it "
                                 "was not used.";

                goto end;
            }
        }
    }

    /* All the files are right, so they can go to the application. */
    for (const auto& package : in_package_vec)
    {
        for (const auto& file : package.file_vec)
        {
            const std::string  installed_path      = in_directory +
                                                     "\\"         +
                                                     file.file_name;
            const std::string  unpacked_path       = unpacked_directory +
                                                     "\\"               +
                                                     file.file_name;
            const std::wstring wide_installed_path = Utils::Files::WindowsPathEncoding::to_wide(installed_path);
            const std::wstring wide_unpacked_path  = Utils::Files::WindowsPathEncoding::to_wide(unpacked_path);

            if (::MoveFileExW(wide_unpacked_path.c_str (),
                              wide_installed_path.c_str(),
                              MOVEFILE_REPLACE_EXISTING) == FALSE)
            {
                const DWORD last_error = ::GetLastError();

                *out_error_ptr = "Cannot write "            +
                                 installed_path             +
                                 " (error "                 +
                                 std::to_string(last_error) +
                                 ")";

                goto end;
            }
        }
    }

    result = true;

end:
    return result;
}
bool VRPlayer::AppInstaller::AppInstaller::is_busy() const
{
    return m_is_busy.load();
}

bool VRPlayer::AppInstaller::AppInstaller::is_source_valid(const DownloadSource& in_source)
{
    const bool has_urls      = (in_source.url_vec.empty() == false);
    const bool is_hash_valid = Utils::Files::Sha256::is_hash_hex(in_source.sha256_hex);

    return (has_urls      &&
            is_hash_valid);
}

void VRPlayer::AppInstaller::AppInstaller::run_work(const std::string&  in_install_directory,
                                                    const WorkFunction& in_work_func)
{
    uint64_t          directory_name_hash = 14695981039346656037ull;
    std::string       error;
    bool              is_done             = false;
    bool              is_only_one         = false;
    DWORD             lock_error          = 0;
    HANDLE            lock_handle         = nullptr;
    std::string       lock_name;
    const std::string staging_directory   = in_install_directory +
                                            ".download";

    /* Only one installation of a directory at a time, even if several DeepScene processes start one. */
    {
        std::string lower_directory = in_install_directory;

        std::transform(lower_directory.begin(),
                       lower_directory.end  (),
                       lower_directory.begin(),
                       ::tolower);

        for (size_t n_character = 0;
                    n_character < lower_directory.size();
                  ++n_character)
        {
            directory_name_hash = (directory_name_hash ^ static_cast<unsigned char>(lower_directory.at(n_character) ) ) * 1099511628211ull;
        }

        lock_name = "Local\\DeepScene.Install." + std::to_string(directory_name_hash);
    }

    {
        const std::wstring wide_lock_name = Utils::Files::WindowsPathEncoding::to_wide(lock_name);

        lock_handle = ::CreateMutexW(nullptr,
                                     FALSE,
                                     wide_lock_name.c_str() );
    }

    lock_error = ::GetLastError();

    if (lock_handle == nullptr                ||
        lock_error  == ERROR_ALREADY_EXISTS)
    {
        error = "Another DeepScene is installing this application.";

        goto end;
    }

    is_only_one = true;

    Utils::Files::DirectoryOperations::remove_tree(staging_directory);

    if (Utils::Files::DirectoryOperations::create_directories(staging_directory,
                                                              &error) == false)
    {
        goto end;
    }

    is_done = in_work_func(staging_directory,
                          &error);

end:
    /* The staging directory of another DeepScene is left alone. */
    if (is_only_one)
    {
        Utils::Files::DirectoryOperations::remove_tree(staging_directory);
    }

    if (lock_handle != nullptr)
    {
        ::CloseHandle(lock_handle);
    }

    if (is_done)
    {
        set_progress(InstallPhase::DONE,
                     "Installed",
                     0,
                     0);
    }
    else
    if (m_is_cancelled.load() )
    {
        set_progress(InstallPhase::CANCELLED,
                     "Cancelled",
                     0,
                     0);
    }
    else
    {
        set_progress(InstallPhase::FAILED,
                     error,
                     0,
                     0);
    }

    m_is_busy = false;
}

void VRPlayer::AppInstaller::AppInstaller::set_progress(const InstallPhase& in_phase,
                                                        const std::string&  in_message,
                                                        const uint64_t&     in_n_bytes_done,
                                                        const uint64_t&     in_n_bytes_total)
{
    std::lock_guard<std::mutex> state_lock(m_shared_state.progress_mutex);

    m_shared_state.progress.message       = in_message;
    m_shared_state.progress.n_bytes_done  = in_n_bytes_done;
    m_shared_state.progress.n_bytes_total = in_n_bytes_total;
    m_shared_state.progress.phase         = in_phase;
}

bool VRPlayer::AppInstaller::AppInstaller::start(const InstallSpec& in_spec,
                                                 std::string*       out_error_ptr)
{
    const bool  has_install_directory = (in_spec.install_directory.empty() == false);
    bool        is_patch_misplaced    = false;
    const bool  is_valid_source       = is_source_valid(in_spec);
    std::string parent_directory;
    bool        result                = false;

    if (m_is_busy.load() )
    {
        *out_error_ptr = "An application is being installed already.";

        goto end;
    }

    if (in_spec.executable_patch.edit_vec.empty() == false)
    {
        const int path_difference = in_spec.executable_path.compare(0,
                                                                    in_spec.install_directory.size(),
                                                                    in_spec.install_directory);

        is_patch_misplaced = (path_difference != 0);
    }

    if (has_install_directory        == false ||
        is_patch_misplaced                    ||
        is_valid_source              == false ||
        in_spec.n_unpacked_bytes_max == 0)
    {
        *out_error_ptr = "The application does not say where it comes from, or how to check it.";

        goto end;
    }

    if (Utils::Files::DirectoryOperations::is_directory(in_spec.install_directory) )
    {
        if (Utils::Files::DirectoryOperations::is_directory_empty(in_spec.install_directory) == false)
        {
            *out_error_ptr = "The folder "                                                      +
                             in_spec.install_directory                                          +
                             " is there, but the application is not in it. Remove the folder, "
                             "and launch the application again.";

            goto end;
        }
    }

    /* Everything is written under the directory of the applications. If that directory cannot be written to, the user is told and nothing is
     * written anywhere else.
     */
    parent_directory = Utils::Files::DirectoryOperations::get_parent_directory(in_spec.install_directory);

    if (Utils::Files::DirectoryOperations::create_directories(parent_directory,
                                                              out_error_ptr) == false)
    {
        *out_error_ptr = get_write_error_text(parent_directory);

        goto end;
    }

    if (Utils::Files::DirectoryOperations::test_write(parent_directory,
                                                      out_error_ptr) == false)
    {
        *out_error_ptr = get_write_error_text(parent_directory);

        goto end;
    }

    {
        const InstallSpec spec_copy = in_spec;

        const WorkFunction install_func = [this, spec_copy](const std::string& in_staging_directory,
                                                            std::string*       out_work_error_ptr)
        {
            return install_application(spec_copy,
                                       in_staging_directory,
                                       out_work_error_ptr);
        };

        start_work(in_spec.install_directory,
                   in_spec.n_archive_bytes,
                   install_func);
    }

    result = true;

end:
    return result;
}

bool VRPlayer::AppInstaller::AppInstaller::start_dependencies(const std::vector<DependencyPackage>& in_package_vec,
                                                              const std::string&                    in_directory,
                                                              std::string*                          out_error_ptr)
{
    bool     is_valid      = (in_package_vec.empty() == false);
    uint64_t n_bytes_total = 0;
    bool     result        = false;

    if (m_is_busy.load() )
    {
        *out_error_ptr = "An application is being installed already.";

        goto end;
    }

    for (const auto& package : in_package_vec)
    {
        const bool has_files       = (package.file_vec.empty() == false);
        const bool is_valid_source = is_source_valid(package);

        is_valid = (is_valid        &&
                    has_files       &&
                    is_valid_source);
    }

    if (is_valid == false)
    {
        *out_error_ptr = "The missing files do not say where they come from, or how to check them.";

        goto end;
    }

    if (Utils::Files::DirectoryOperations::test_write(in_directory,
                                                      out_error_ptr) == false)
    {
        *out_error_ptr = get_write_error_text(in_directory);

        goto end;
    }

    n_bytes_total = in_package_vec.at(0).n_archive_bytes;

    {
        const std::string                    directory_copy   = in_directory;
        const std::vector<DependencyPackage> package_vec_copy = in_package_vec;

        const WorkFunction install_func = [this, directory_copy, package_vec_copy](const std::string& in_staging_directory,
                                                                                   std::string*       out_work_error_ptr)
        {
            return install_dependencies(package_vec_copy,
                                        directory_copy,
                                        in_staging_directory,
                                        out_work_error_ptr);
        };

        start_work(in_directory,
                   n_bytes_total,
                   install_func);
    }

    result = true;

end:
    return result;
}

void VRPlayer::AppInstaller::AppInstaller::start_work(const std::string&  in_install_directory,
                                                      const uint64_t&     in_n_bytes_total,
                                                      const WorkFunction& in_work_func)
{
    const std::string  directory_copy = in_install_directory;
    const WorkFunction work_func_copy = in_work_func;

    const auto run_func = [this, directory_copy, work_func_copy]()
    {
        run_work(directory_copy,
                 work_func_copy);
    };

    if (m_thread.joinable() )
    {
        m_thread.join();
    }

    m_is_cancelled = false;
    m_is_busy      = true;

    set_progress(InstallPhase::DOWNLOADING,
                 "Starting",
                 0,
                 in_n_bytes_total);

    m_thread = std::thread(run_func);
}
