/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef APPINSTALLER_TYPES_H
#define APPINSTALLER_TYPES_H

#include "utils/files/types.h"
#include <stdint.h>
#include <string>
#include <vector>

namespace VRPlayer
{
    namespace AppInstaller
    {
        /* A file which is taken out of a package. */
        struct DependencyFile
        {
            std::string file_name;       /* what the application looks for, without a directory */
            std::string name_in_package;
            std::string sha256_hex;      /* of the file, as lower-case hex                      */
        };

        /* A file that is downloaded: from where, and what it must be. */
        struct DownloadSource
        {
            uint64_t                 n_archive_bytes = 0; /* size of the download; 0 if unknown                                          */
            std::string              page_url;            /* where it can be downloaded by hand; shown if the download fails             */
            std::string              sha256_hex;          /* SHA-256 as lower-case hex; a download with another hash is not used         */
            std::vector<std::string> url_vec;             /* addresses of the file, tried in order until one works                       */
        };

        /* An installer of somebody else that has files which applications need and DeepScene does not have. It is never run: the files are taken out of the
         * cabinet that is attached to it.
         */
        struct DependencyPackage : DownloadSource
        {
            std::string                 cabinet_name; /* of the cabinet with the files, inside the attached one; empty: they are in the attached one */
            std::vector<DependencyFile> file_vec;
            std::string                 instructions; /* how to get the files by hand; can have several lines    */
            std::string                 notice;       /* what the person is told before the package is downloaded */
        };

        enum class InstallPhase
        {
            CANCELLED,
            DONE,
            DOWNLOADING,
            EXTRACTING,
            FAILED,
            IDLE,
            PATCHING,
            VERIFYING
        };

        /* Where an application is downloaded from and what its archive must look like. */
        struct InstallSpec : DownloadSource
        {
            Utils::Files::FilePatch  executable_patch;         /* made in the unpacked program before the application is put in its directory; no edits: none */
            std::string              executable_path;          /* absolute, in install_directory; needed only for a patch                           */
            std::string              install_directory;        /* absolute: where the application files go; the installer creates it, so it must not exist beforehand */
            uint64_t                 n_unpacked_bytes_max = 0; /* the most that the unpacked files may take together                                */
        };

        struct InstallProgress
        {
            std::string  message;           /* what is being done, or why it failed */
            uint64_t     n_bytes_done  = 0; /* within the current phase                   */
            uint64_t     n_bytes_total = 0; /* of the current phase; 0 if unknown         */
            InstallPhase phase         = InstallPhase::IDLE;
        };
    }
}

#endif /* APPINSTALLER_TYPES_H */
