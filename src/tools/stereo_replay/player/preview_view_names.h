/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_PLAYER_PREVIEW_VIEW_NAMES_H
#define STEREO_REPLAY_PLAYER_PREVIEW_VIEW_NAMES_H

#include "types.h"
#include <string>
#include <vector>

namespace Stereo
{
    namespace Replay
    {
        namespace Player
        {
            /* The texts of the views of the preview window: the name on the command line, the line in the list of the control window, and
             * the title of the preview window. One table, so that the three agree.
             */
            class PreviewViewNames
            {
            public:
                /* The name of the view after --view. */
                static const char* get_command_line_name_ptr(const PreviewView& in_view);

                /* The line of the view in the list of the control window. */
                static const char* get_label_ptr(const PreviewView& in_view);

                /* The title of the preview window while it shows the view. */
                static const wchar_t* get_title_ptr(const PreviewView& in_view);

                /* The views in the order of the list: the one that is shown at the start first. */
                static std::vector<PreviewView> get_view_vec();

                /* Finds the view that a name after --view stands for. Returns false for any other name. */
                static bool parse_command_line_name(const std::string& in_name,
                                                    PreviewView*       out_view_ptr);

            private:
                struct Row
                {
                    const char*    command_line_name_ptr;
                    const char*    label_ptr;
                    const wchar_t* title_ptr;
                    PreviewView    view;
                };


                static const Row& get_row(const PreviewView& in_view);

                static const Row ROW_ARRAY[];
            };
        }
    }
}

#endif /* STEREO_REPLAY_PLAYER_PREVIEW_VIEW_NAMES_H */
