/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The contents of the VR player catalog: the applications that can be played in VR, each with the recipe that converts it and what is
 * needed to start it.
 */
#ifndef APPCATALOG_TYPES_H
#define APPCATALOG_TYPES_H

#include "vr_player/app_installer/types.h"
#include <stdint.h>
#include <string>
#include <vector>

namespace VRPlayer
{
    namespace AppCatalog
    {
        /* For an application that is known to hang at its end: it is ended once at least after_n_seconds have passed since its first frame
         * and no new frame has come for no_frames_n_seconds. Both are 0 for an application that is left alone.
         */
        struct StallTermination
        {
            uint32_t after_n_seconds     = 0;
            uint32_t no_frames_n_seconds = 0;
        };

        /* The shape of the picture of an application, as a ratio of whole numbers (4 to 3). Both are 0 for an application whose picture has no shape that the catalog
         * says. The eye is then rendered at the size that was chosen, and the picture is centered in it with black around it.
         */
        struct EyeAspect
        {
            uint32_t height = 0;
            uint32_t width  = 0;
        };

        /* Files that an application needs and that neither its download nor DeepScene has, so the person has to get them (see RequiredFileFinder). */
        struct RequiredFiles
        {
            std::vector<std::string> file_name_vec; /* without a directory; empty: the application needs none */
            std::string              instructions;  /* what to do, for the person; can have several lines     */
            std::string              page_url;      /* https address where the files can be got; can be empty */
        };

        struct AppEntry
        {
            std::string                         arguments;                  /* command line arguments of the application                                        */
            std::string                         description;                /* from the target of the recipe                                                    */
            EyeAspect                           eye_aspect;                 /* see EyeAspect                                                                    */
            std::string                         executable_path;            /* absolute                                                                         */
            bool                                has_intense_motion = false; /* the camera moves abruptly, which can cause nausea in a headset: the card says so  */
            std::string                         id;                         /* in the catalog; letters, digits, '-' and '_'                                     */
            VRPlayer::AppInstaller::InstallSpec install_spec;               /* where to download it, if the catalog says so; empty otherwise                    */
            bool                                is_download_needed = false; /* the executable is missing and the catalog says where to download it              */
            std::string                         launch_button_text;         /* text of a button in the first dialog of the application, which the launcher presses for the user; empty: none */
            std::string                         name;                       /* the displayed name: the title, else the name of the recipe target, else the id */
            float                               overlay_parallax   = 0.0f;  /* from the comfort section of the recipe: how far overlays may be pushed toward the viewer; 0 if the recipe gives no amount, which means the application wants none */
            std::string                         recipe_path;                /* absolute                                                                         */
            RequiredFiles                       required_files;             /* see RequiredFiles                                                                */
            StallTermination                    stall_termination;          /* see StallTermination                                                             */
            std::string                         thumbnail_path;             /* where the picture of the application is kept once it is downloaded; empty if the catalog gives no address */
            std::string                         thumbnail_url;              /* https address of the picture; empty if there is none                             */
            std::string                         unavailable_reason;         /* empty if the application can be launched                                         */
            std::vector<std::string>            untick_checkbox_text_vec;   /* texts of checkboxes in the same dialog, which the launcher unticks before it presses the button */
            std::string                         working_directory;          /* absolute; the directory of the executable unless the catalog names another       */
        };

        struct Catalog
        {
            std::vector<AppEntry> app_vec;
        };
    }
}

#endif /* APPCATALOG_TYPES_H */
