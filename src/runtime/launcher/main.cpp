/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Starts an application with the stereo converter in it (see command_line.cpp for the arguments). The converter is a DLL with the
 * architecture of the application, so there is one launcher for each architecture: Detours can only inject it from a launcher of that architecture.
 */
#include "analysis/recipe/recipe_loader.h"
#include "capture/injection_launcher/launcher.h"
#include "stereo/session/session_environment.h"
#include "button_clicker.h"
#include "command_line.h"
#include "log_summarizer.h"
#include "stalled_application_detector.h"
#include "stereo/transport/frame_channel.h"
#include "utils/files/file_patcher.h"
#include <stdio.h>
#include <stdlib.h>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include <Windows.h>

namespace Stereo
{
    namespace Launcher
    {
        std::string              describe_checkbox_outcome   (const CheckboxOutcome&          in_outcome,
                                                              const std::string&              in_checkbox_text);
        std::string              get_converter_failure_reason(const std::string&              in_session_id);
        std::string              get_own_directory           ();
        bool                     is_file                     (const std::string&              in_path);
        std::vector<std::string> read_log_lines              (const std::string&              in_session_id);
        int                      run                         (const std::vector<std::string>& in_argument_vec);
        void                     wait_for_application        (const HANDLE&                   in_process,
                                                              const Options&                  in_options,
                                                              const bool&                     in_ends_when_finished);
    }
}

std::string Stereo::Launcher::describe_checkbox_outcome(const CheckboxOutcome& in_outcome,
                                                        const std::string&     in_checkbox_text)
{
    std::string result;

    switch (in_outcome)
    {
        case CheckboxOutcome::ALREADY_UNTICKED:
        {
            result = "[*] The checkbox [" + in_checkbox_text + "] was not ticked.\n";

            break;
        }

        case CheckboxOutcome::NOT_FOUND:
        {
            result = "[!] The checkbox [" + in_checkbox_text + "] was not found; it has to be unticked by hand.\n";

            break;
        }

        case CheckboxOutcome::STILL_TICKED:
        {
            result = "[!] The checkbox [" + in_checkbox_text + "] is still ticked after it was clicked.\n";

            break;
        }

        case CheckboxOutcome::UNTICKED:
        {
            result = "[*] Unticked the checkbox [" + in_checkbox_text + "].\n";

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

std::string Stereo::Launcher::get_converter_failure_reason(const std::string& in_session_id)
{
    std::string       line;
    const std::string marker = "The application cannot be converted:";
    std::string       result = "The converter stopped the application; its log says why.";

    std::ifstream log(Stereo::Session::SessionEnvironment::get_log_path(in_session_id));

    /* Takes the last matching line the converter wrote, without the suffix it adds to every line (the process, the program, the recipe). */
    while (std::getline(log,
                        line) )
    {
        const auto marker_position = line.find(marker);

        if (marker_position != std::string::npos)
        {
            const auto details_position = line.rfind(" (process ");

            result = line.substr(marker_position,
                                 (details_position != std::string::npos && details_position > marker_position) ? details_position - marker_position
                                                                                                               : std::string::npos);
        }
    }

    return result;
}

std::string Stereo::Launcher::get_own_directory()
{
    char path_i8vec260[MAX_PATH] = {};

    ::GetModuleFileNameA(nullptr,
                         path_i8vec260,
                         MAX_PATH);

    const std::string path                  = path_i8vec260;
    const size_t      n_last_separator_char = path.find_last_of('\\');

    return path.substr(0,
                       n_last_separator_char);
}

bool Stereo::Launcher::is_file(const std::string& in_path)
{
    const DWORD attributes = ::GetFileAttributesA(in_path.c_str() );

    return (attributes                              != INVALID_FILE_ATTRIBUTES &&
            (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

std::vector<std::string> Stereo::Launcher::read_log_lines(const std::string& in_session_id)
{
    std::string              line;
    std::vector<std::string> result_vec;

    std::ifstream log(Stereo::Session::SessionEnvironment::get_log_path(in_session_id));

    while (std::getline(log,
                        line) )
    {
        result_vec.push_back(line);
    }

    return result_vec;
}

int Stereo::Launcher::run(const std::vector<std::string>& in_argument_vec)
{
    Capture::InjectionLauncher::TargetArchitecture architecture = Capture::InjectionLauncher::TargetArchitecture::UNKNOWN;
    std::string                                    error;
    Capture::InjectionLauncher::LaunchRequest      request;
    Options                                        options;
    PROCESS_INFORMATION                            process_info = {};
    Analysis::Recipe::Recipe                       recipe;
    ExitCode                                       result       = ExitCode::LAUNCH_FAILED;
    Stereo::Session::SessionInfo                   session_info;

    if (CommandLine::parse(in_argument_vec,
                          &options,
                          &error) == false)
    {
        fprintf(stderr,
                "[!] %s\n%s",
                error.c_str(),
                CommandLine::get_usage_ptr() );

        result = ExitCode::BAD_ARGUMENTS;

        goto end;
    }

    if (is_file(options.executable_path) == false)
    {
        fprintf(stderr,
                "[!] The application [%s] cannot be found.\n",
                options.executable_path.c_str() );

        goto end;
    }

    if (Capture::InjectionLauncher::Launcher::get_target_architecture(options.executable_path,
                                                                     &architecture,
                                                                     &error) == false)
    {
        fprintf(stderr,
                "[!] Could not determine the architecture of [%s]: %s\n",
                options.executable_path.c_str(),
                error.c_str() );

        goto end;
    }

    if (architecture != Capture::InjectionLauncher::Launcher::get_own_architecture() )
    {
        const bool is_x86 = (architecture == Capture::InjectionLauncher::TargetArchitecture::X86);

        fprintf(stderr,
                "[!] [%s] is an %s application, and this is the %s launcher. Use StereoLauncher_%s.exe instead.\n",
                options.executable_path.c_str(),
                (is_x86) ? "x86" : "x64",
                (is_x86) ? "x64" : "x86",
                (is_x86) ? "x86" : "x64");

        goto end;
    }

    request.dll_path = get_own_directory() + ((architecture == Capture::InjectionLauncher::TargetArchitecture::X86) ? "\\StereoConverterDLL_x86.dll"
                                                                                                                    : "\\StereoConverterDLL_x64.dll");

    if (is_file(request.dll_path) == false)
    {
        fprintf(stderr,
                "[!] The converter [%s] cannot be found.\n",
                request.dll_path.c_str() );

        goto end;
    }

    /* Load the recipe here so that an unusable recipe is found before the application starts. */
    if (Analysis::Recipe::RecipeLoader::load(options.recipe_path,
                                             &recipe,
                                             &error) == false)
    {
        fprintf(stderr,
                "[!] The recipe [%s] cannot be used: %s\n",
                options.recipe_path.c_str(),
                error.c_str() );

        goto end;
    }

    /* An unchanged copy would start, but could fail much later (for example by running out of memory), so say it now. */
    if (Utils::Files::FilePatcher::is_applied(options.executable_path,
                                              recipe.executable_patch) == false)
    {
        fprintf(stderr,
                "[!] The recipe needs a change to [%s] that this copy does not have (executable_patch). DeepScene makes it when it downloads the application: remove the "
                "folder of the application, and launch it from DeepScene again.\n",
                options.executable_path.c_str() );

        goto end;
    }

    session_info.is_logging  = options.is_logging;
    session_info.recipe_path = options.recipe_path;
    session_info.session_id  = options.session_id;

    if (Stereo::Session::SessionEnvironment::write(session_info) == false)
    {
        fprintf(stderr,
                "[!] The playback cannot be handed over to the converter.\n");

        goto end;
    }

    request.arguments         = options.arguments;
    request.executable_path   = options.executable_path;
    request.working_directory = options.working_directory;

    if (Capture::InjectionLauncher::Launcher::launch(request,
                                                    &process_info,
                                                    &error) == false)
    {
        fprintf(stderr,
                "[!] %s\n",
                error.c_str() );

        goto end;
    }

    fprintf(stdout,
            "[*] Started [%s] (process %lu).\n",
            options.executable_path.c_str(),
            process_info.dwProcessId);
    fflush (stdout);

    /* Some demos show a dialog before they start. Press its button. */
    if (options.click_button_text.empty() == false)
    {
        constexpr DWORD CLICK_TIMEOUT_MILLISECONDS = 60000;

        std::vector<CheckboxOutcome> checkbox_outcome_vec;

        const bool is_clicked = ButtonClicker::click_when_shown(process_info.hProcess,
                                                                process_info.dwProcessId,
                                                                options.click_button_text,
                                                                options.untick_checkbox_text_vec,
                                                                CLICK_TIMEOUT_MILLISECONDS,
                                                               &checkbox_outcome_vec);

        for (size_t n_checkbox = 0;
                    n_checkbox < checkbox_outcome_vec.size();
                  ++n_checkbox)
        {
            const std::string checkbox_message = describe_checkbox_outcome(checkbox_outcome_vec.at            (n_checkbox),
                                                                           options.untick_checkbox_text_vec.at(n_checkbox) );

            fprintf(stdout,
                    "%s",
                    checkbox_message.c_str() );
        }

        fprintf(stdout,
                (is_clicked) ? "[*] Pressed the button [%s].\n"
                             : "[!] The button [%s] was not found; it has to be pressed by hand.\n",
                options.click_button_text.c_str() );
        fflush (stdout);
    }

    if (options.should_wait)
    {
        const bool ends_when_finished = (recipe.finish_condition.for_n_seconds != 0);
        DWORD      exit_code          = 0;

        wait_for_application(process_info.hProcess,
                             options,
                             ends_when_finished);
        ::GetExitCodeProcess(process_info.hProcess,
                            &exit_code);

        fprintf(stdout,
                "[*] The application exited with code %lu.\n",
                exit_code);

        /* The converter stops an application it cannot convert and writes the reason to its log. */
        if (exit_code == Stereo::Session::SessionEnvironment::get_converter_failed_exit_code() )
        {
            const std::string failure_reason = get_converter_failure_reason(options.session_id);

            fprintf(stdout,
                    "[!] %s\n",
                    failure_reason.c_str() );

            result = ExitCode::CONVERTER_FAILED;
        }

        /* A short summary of the run, taken from the log of the converter. */
        if (options.is_logging)
        {
            for (const auto& report_line : LogSummarizer::make_report_lines(LogSummarizer::summarize(read_log_lines(options.session_id) ) ) )
            {
                fprintf(stdout,
                        "%s\n",
                        report_line.c_str() );
            }
        }
    }

    ::CloseHandle(process_info.hProcess);
    ::CloseHandle(process_info.hThread);

    if (result != ExitCode::CONVERTER_FAILED)
    {
        result = ExitCode::SUCCESS;
    }

end:
    return static_cast<int>(result);
}

void Stereo::Launcher::wait_for_application(const HANDLE&  in_process,
                                            const Options& in_options,
                                            const bool&    in_ends_when_finished)
{
    constexpr DWORD POLL_N_MILLISECONDS = 500;

    std::unique_ptr<Stereo::Transport::FrameChannel> channel_ptr;
    std::string                                      error;
    const bool                                       ends_when_stalled   = (in_options.stall_after_n_seconds != 0);

    if (ends_when_stalled     ||
        in_ends_when_finished)
    {
        channel_ptr = Stereo::Transport::FrameChannel::open_ptr(in_options.session_id,
                                                               &error);

        if (channel_ptr == nullptr)
        {
            fprintf(stdout,
                    "[!] The application has to be closed by hand if it does not close by itself: %s\n",
                    error.c_str() );
            fflush (stdout);
        }
    }

    if (channel_ptr != nullptr)
    {
        StalledApplicationDetector detector   (in_options.stall_after_n_seconds,
                                               in_options.stall_no_frames_n_seconds);
        bool                       is_finished = false;
        bool                       is_stalled  = false;
        DWORD                      wait_result = WAIT_TIMEOUT;

        while (is_finished == false        &&
               is_stalled  == false        &&
               wait_result == WAIT_TIMEOUT)
        {
            wait_result = ::WaitForSingleObject(in_process,
                                                POLL_N_MILLISECONDS);

            if (wait_result == WAIT_TIMEOUT)
            {
                const uint64_t n_frames           = channel_ptr->get_n_frames_published();
                const uint64_t now_n_milliseconds = ::GetTickCount64();

                const bool     has_no_new_frames  = detector.update(now_n_milliseconds,
                                                                    n_frames);

                /* The channel says so only for a recipe that says how to tell (finished_when). */
                is_finished = channel_ptr->get_is_application_finished();
                is_stalled  = (ends_when_stalled  &&
                               has_no_new_frames);
            }
        }

        if (is_finished)
        {
            fprintf(stdout,
                    "[*] The application has shown everything: it is ended.\n");
        }
        else
        if (is_stalled)
        {
            fprintf(stdout,
                    "[*] No frame for %u seconds, %u seconds or more after the first one: the application is ended.\n",
                    in_options.stall_no_frames_n_seconds,
                    in_options.stall_after_n_seconds);
        }

        if (is_finished ||
            is_stalled)
        {
            fflush(stdout);

            ::TerminateProcess(in_process,
                               0); /* uExitCode */
        }
    }

    ::WaitForSingleObject(in_process,
                          INFINITE);
}

int main(int   in_argc,
         char* in_argv[])
{
    std::vector<std::string> argument_vec;

    for (int n_argument = 1;
             n_argument < in_argc;
           ++n_argument)
    {
        argument_vec.push_back(in_argv[n_argument]);
    }

    return Stereo::Launcher::run(argument_vec);
}
