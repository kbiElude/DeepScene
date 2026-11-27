/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "command_line.h"
#include <stdlib.h>

const char* Stereo::Launcher::CommandLine::get_usage_ptr()
{
    return "Usage: StereoLauncher --recipe file.json --session id [--arguments \"text\"] [--click-button \"text\"] [--working-directory dir] [--log] [--wait [--terminate-stalled-after n --stalled-seconds n]] application.exe\n"
           "Starts the application with the stereo converter in it. The launcher has to be of the architecture of the application:\n"
           "StereoLauncher_x86.exe for a 32-bit one, StereoLauncher_x64.exe for a 64-bit one.\n"
           "\n"
           "  --recipe file.json        the recipe which converts the application to stereo (required)\n"
           "  --session id              names the playback, so that the programs which take part in it find each other (required)\n"
           "  --arguments \"text\"        put on the command line of the application as it is\n"
           "  --click-button \"text\"     presses the button of that text (not looking at the case or at the '&') when the application shows it,\n"
           "                            for the dialog that a demo shows before it starts; given up after a minute\n"
           "  --untick-checkbox \"text\"  unticks the checkbox of that text in the same dialog just before the button is pressed (for the\n"
           "                            option to run full screen, for example); may be given more than once; of use only with\n"
           "                            --click-button\n"
           "  --working-directory dir   where the application runs (the current directory by default)\n"
           "  --log                     the converter writes a log of what it does (see SessionEnvironment::get_log_path());\n"
           "                            without it, only why it stops the application is written\n"
           "  --wait                    does not return until the application exits\n"
           "  --terminate-stalled-after n\n"
           "  --stalled-seconds n       ends the application once n seconds have passed since its first frame and no new frame has come\n"
           "                            for the other n seconds, for an application that hangs at its end; both are needed, with --wait\n";
}

bool Stereo::Launcher::CommandLine::parse(const std::vector<std::string>& in_argument_vec,
                                          Options*                        out_options_ptr,
                                          std::string*                    out_error_ptr)
{
    bool result = false;

    *out_options_ptr = Options();

    for (size_t n_argument = 0;
                n_argument < in_argument_vec.size();
              ++n_argument)
    {
        const std::string& argument = in_argument_vec.at(n_argument);
        const bool         has_next = (n_argument + 1 < in_argument_vec.size() );

        if (argument == "--wait")
        {
            out_options_ptr->should_wait = true;
        }
        else
        if (argument == "--log")
        {
            out_options_ptr->is_logging = true;
        }
        else
        if (argument == "--arguments"               ||
            argument == "--click-button"            ||
            argument == "--recipe"                  ||
            argument == "--session"                 ||
            argument == "--stalled-seconds"         ||
            argument == "--terminate-stalled-after" ||
            argument == "--untick-checkbox"         ||
            argument == "--working-directory")
        {
            if (has_next == false)
            {
                *out_error_ptr = argument + " needs a value";

                goto end;
            }

            const std::string& value = in_argument_vec.at(++n_argument);

            if (argument == "--arguments")
            {
                out_options_ptr->arguments = value;
            }
            else
            if (argument == "--click-button")
            {
                out_options_ptr->click_button_text = value;
            }
            else
            if (argument == "--recipe")
            {
                out_options_ptr->recipe_path = value;
            }
            else
            if (argument == "--session")
            {
                out_options_ptr->session_id = value;
            }
            else
            if (argument == "--untick-checkbox")
            {
                out_options_ptr->untick_checkbox_text_vec.push_back(value);
            }
            else
            if (argument == "--stalled-seconds"         ||
                argument == "--terminate-stalled-after")
            {
                uint32_t& n_seconds_ref = (argument == "--stalled-seconds") ? out_options_ptr->stall_no_frames_n_seconds
                                                                            : out_options_ptr->stall_after_n_seconds;

                if (parse_seconds(value,
                                 &n_seconds_ref) == false)
                {
                    *out_error_ptr = argument + " needs a whole number of seconds, from 1 to 86400";

                    goto end;
                }
            }
            else
            {
                out_options_ptr->working_directory = value;
            }
        }
        else
        if (argument.empty() == false &&
            argument.at(0)   == '-')
        {
            *out_error_ptr = "Unknown argument " + argument;

            goto end;
        }
        else
        if (out_options_ptr->executable_path.empty() )
        {
            out_options_ptr->executable_path = argument;
        }
        else
        {
            *out_error_ptr = "More than one application is given; the arguments of the application go after --arguments";

            goto end;
        }
    }

    if (out_options_ptr->executable_path.empty() )
    {
        *out_error_ptr = "No application is given";

        goto end;
    }

    if (out_options_ptr->recipe_path.empty() )
    {
        *out_error_ptr = "--recipe is needed";

        goto end;
    }

    if (out_options_ptr->session_id.empty() )
    {
        *out_error_ptr = "--session is needed";

        goto end;
    }

    if ( (out_options_ptr->stall_after_n_seconds == 0) != (out_options_ptr->stall_no_frames_n_seconds == 0) )
    {
        *out_error_ptr = "--terminate-stalled-after and --stalled-seconds are given together";

        goto end;
    }

    if (out_options_ptr->stall_after_n_seconds != 0     &&
        out_options_ptr->should_wait           == false)
    {
        *out_error_ptr = "--terminate-stalled-after needs --wait";

        goto end;
    }

    result = true;

end:
    return result;
}

bool Stereo::Launcher::CommandLine::parse_seconds(const std::string& in_text,
                                                  uint32_t*          out_n_seconds_ptr)
{
    constexpr unsigned long N_SECONDS_MAX = 86400;

    char* end_ptr = nullptr;
    bool  result  = false;

    const unsigned long value = ::strtoul(in_text.c_str(),
                                         &end_ptr,
                                          10); /* base */

    if (in_text.find_first_not_of("0123456789") == std::string::npos &&
        in_text.empty()                         == false             &&
        value                                   >= 1                 &&
        value                                   <= N_SECONDS_MAX)
    {
        *out_n_seconds_ptr = static_cast<uint32_t>(value);
        result             = true;
    }

    return result;
}
