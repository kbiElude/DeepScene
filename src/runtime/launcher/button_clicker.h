/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_LAUNCHER_BUTTON_CLICKER_H
#define STEREO_LAUNCHER_BUTTON_CLICKER_H

#include "types.h"
#include <string>
#include <vector>
#include <Windows.h>

namespace Stereo
{
    namespace Launcher
    {
        /* Presses a button in a window that an application shows before it starts, such as the "Launch" button of a demo's setup dialog, so that
         * the user does not have to. Checkboxes of the same window can be unticked first (the option to run full screen, for example).
         */
        class ButtonClicker
        {
        public:
            /* Searches, until the process exits or the timeout expires, for a button in a window of the process whose text matches in_button_text
             * (ignoring '&' and case), and presses it. Returns false if no such button was found. Each checkbox of the same window whose text is
             * in in_checkbox_text_vec is unticked just before the button is pressed, in the order of the texts; out_checkbox_outcome_vec_ptr
             * says what became of each, in the same order.
             */
            static bool click_when_shown(const HANDLE&                   in_process,
                                         const DWORD&                    in_process_id,
                                         const std::string&              in_button_text,
                                         const std::vector<std::string>& in_checkbox_text_vec,
                                         const DWORD&                    in_timeout_milliseconds,
                                         std::vector<CheckboxOutcome>*   out_checkbox_outcome_vec_ptr);

            /* Returns the text in lower case without '&' (the mark of the keyboard shortcut of a button). */
            static std::string get_normalized_text(const std::string& in_text);

        private:
            /* What the window enumeration searches for, and what it found. */
            struct Search
            {
                HWND                     button      = nullptr;
                std::string              button_text;       /* normalized                                        */
                std::vector<std::string> checkbox_text_vec; /* normalized                                        */
                std::vector<HWND>        checkbox_vec;      /* of each text, in the same order; nullptr: not found */
                DWORD                    process_id  = 0;
            };

            static bool click_once(const DWORD&                    in_process_id,
                                   const std::string&              in_button_text,
                                   const std::vector<std::string>& in_checkbox_text_vec,
                                   std::vector<CheckboxOutcome>*   out_checkbox_outcome_vec_ptr);

            /* True once the button and every checkbox are found. */
            static bool is_search_done(const Search& in_search);

            static BOOL CALLBACK on_child_window    (HWND   in_window,
                                                     LPARAM in_search_ptr);
            static BOOL CALLBACK on_top_level_window(HWND   in_window,
                                                     LPARAM in_search_ptr);

            /* Clicks the checkbox if it is ticked, and waits a moment for the application to untick it. */
            static CheckboxOutcome untick_checkbox(const HWND& in_checkbox);
        };
    }
}

#endif /* STEREO_LAUNCHER_BUTTON_CLICKER_H */
