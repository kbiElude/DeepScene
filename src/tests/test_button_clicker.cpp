/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for ButtonClicker: a button of a dialog is pressed, and checkboxes of the dialog are unticked before it.
 */
#include <gtest/gtest.h>
#include "runtime/launcher/button_clicker.h"
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#include <Windows.h>

namespace
{
    constexpr int  CHECKBOX_ID  = 101;
    constexpr int  PLAY_ID      = 102;
    constexpr int  VSYNC_ID     = 103;
    constexpr DWORD TIMEOUT_MILLISECONDS = 5000;

    /* The state of the checkboxes when the button was pressed: the application reads them then. */
    std::atomic<int>  g_checkbox_state_at_play = -1;
    std::atomic<bool> g_is_play_pressed        = false;
    std::atomic<int>  g_vsync_state_at_play    = -1;

    LRESULT CALLBACK dialog_procedure(HWND   in_window,
                                      UINT   in_message,
                                      WPARAM in_w_param,
                                      LPARAM in_l_param)
    {
        if (in_message == WM_COMMAND &&
            LOWORD(in_w_param) == PLAY_ID)
        {
            const HWND checkbox = ::GetDlgItem(in_window,
                                               CHECKBOX_ID);

            g_checkbox_state_at_play = static_cast<int>(::SendMessageA(checkbox,
                                                                       BM_GETCHECK,
                                                                       0,
                                                                       0) );
            g_vsync_state_at_play    = static_cast<int>(::SendDlgItemMessageA(in_window,
                                                                              VSYNC_ID,
                                                                              BM_GETCHECK,
                                                                              0,
                                                                              0) );
            g_is_play_pressed        = true;
        }

        return ::DefWindowProcA(in_window,
                                in_message,
                                in_w_param,
                                in_l_param);
    }

    /* A window of its own thread with two checkboxes and a button, like the dialog that a demo shows before it starts. The second checkbox,
     * "VSync", is ticked and comes after the button.
     */
    class TestDialog
    {
    public:
        TestDialog(const bool&        in_is_checkbox_ticked,
                   const std::string& in_checkbox_text)
        {
            g_checkbox_state_at_play = -1;
            g_is_play_pressed        = false;
            g_vsync_state_at_play    = -1;

            m_thread = std::thread([this, in_is_checkbox_ticked, in_checkbox_text]()
            {
                WNDCLASSA window_class     = {};
                HWND      window           = nullptr;
                MSG       message          = {};

                window_class.hInstance     = ::GetModuleHandleA(nullptr);
                window_class.lpfnWndProc   = dialog_procedure;
                window_class.lpszClassName = "ButtonClickerTestDialog";

                ::RegisterClassA(&window_class);

                window = ::CreateWindowA("ButtonClickerTestDialog",
                                         "Setup",
                                         WS_OVERLAPPED | WS_VISIBLE,
                                         0,
                                         0,
                                         300,
                                         200,
                                         nullptr,
                                         nullptr,
                                         window_class.hInstance,
                                         nullptr);

                const HWND checkbox = ::CreateWindowA("BUTTON",
                                                      in_checkbox_text.c_str(),
                                                      WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                                      10,
                                                      10,
                                                      200,
                                                      24,
                                                      window,
                                                      reinterpret_cast<HMENU>(static_cast<INT_PTR>(CHECKBOX_ID) ),
                                                      window_class.hInstance,
                                                      nullptr);

                ::CreateWindowA("BUTTON",
                                "&Play >",
                                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                10,
                                50,
                                100,
                                28,
                                window,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(PLAY_ID) ),
                                window_class.hInstance,
                                nullptr);

                const HWND vsync_checkbox = ::CreateWindowA("BUTTON",
                                                            "VSync",
                                                            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                                            10,
                                                            90,
                                                            200,
                                                            24,
                                                            window,
                                                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(VSYNC_ID) ),
                                                            window_class.hInstance,
                                                            nullptr);

                ::SendMessageA(vsync_checkbox,
                               BM_SETCHECK,
                               BST_CHECKED,
                               0);

                ::SendMessageA(checkbox,
                               BM_SETCHECK,
                               (in_is_checkbox_ticked) ? BST_CHECKED
                                                       : BST_UNCHECKED,
                               0);

                m_thread_id = ::GetCurrentThreadId();
                m_window    = window;

                while (::GetMessageA(&message,
                                     nullptr,
                                     0,
                                     0) > 0)
                {
                    ::TranslateMessage(&message);
                    ::DispatchMessageA(&message);
                }

                ::DestroyWindow(window);
                ::UnregisterClassA("ButtonClickerTestDialog",
                                   window_class.hInstance);
            });

            while (m_window == nullptr)
            {
                ::Sleep(5);
            }
        }

        ~TestDialog()
        {
            ::PostThreadMessageA(m_thread_id,
                                 WM_QUIT,
                                 0,
                                 0);

            m_thread.join();
        }

    private:
        std::atomic<HWND>  m_window    = nullptr;
        std::thread        m_thread;
        std::atomic<DWORD> m_thread_id = 0;
    };

    bool wait_for_play()
    {
        for (uint32_t n_wait = 0;
                      n_wait < 200 && g_is_play_pressed == false;
                    ++n_wait)
        {
            ::Sleep(10);
        }

        return g_is_play_pressed;
    }
}

TEST(ButtonClicker, TheButtonOfTheDialogIsPressed)
{
    std::vector<Stereo::Launcher::CheckboxOutcome> outcome_vec;
    const TestDialog                  dialog(true,
                                             "Fullscreen");

    const bool is_clicked = Stereo::Launcher::ButtonClicker::click_when_shown(::GetCurrentProcess(),
                                                                              ::GetCurrentProcessId(),
                                                                              "play >",
                                                                              std::vector<std::string>(),
                                                                             TIMEOUT_MILLISECONDS,
                                                                             &outcome_vec);

    EXPECT_TRUE(is_clicked);
    EXPECT_TRUE(wait_for_play() );
    EXPECT_TRUE(outcome_vec.empty() );
    EXPECT_EQ  (g_checkbox_state_at_play.load(),
                static_cast<int>(BST_CHECKED) );
}

TEST(ButtonClicker, ATickedCheckboxIsUntickedBeforeTheButtonIsPressed)
{
    std::vector<Stereo::Launcher::CheckboxOutcome> outcome_vec;
    const TestDialog                  dialog(true,
                                             "&Fullscreen");

    const bool is_clicked = Stereo::Launcher::ButtonClicker::click_when_shown(::GetCurrentProcess(),
                                                                              ::GetCurrentProcessId(),
                                                                              "Play >",
                                                                              std::vector<std::string>{"fullscreen"},
                                                                             TIMEOUT_MILLISECONDS,
                                                                             &outcome_vec);

    EXPECT_TRUE(is_clicked);
    EXPECT_TRUE(wait_for_play() );
    ASSERT_EQ  (outcome_vec.size(),
                1u);
    EXPECT_EQ  (outcome_vec.at(0),
                Stereo::Launcher::CheckboxOutcome::UNTICKED);

    /* The application read the checkbox when the button was pressed: it was not ticked then. */
    EXPECT_EQ  (g_checkbox_state_at_play.load(),
                static_cast<int>(BST_UNCHECKED) );
}

TEST(ButtonClicker, ACheckboxWhichIsNotTickedIsLeftAlone)
{
    std::vector<Stereo::Launcher::CheckboxOutcome> outcome_vec;
    const TestDialog                  dialog(false,
                                             "Fullscreen");

    const bool is_clicked = Stereo::Launcher::ButtonClicker::click_when_shown(::GetCurrentProcess(),
                                                                              ::GetCurrentProcessId(),
                                                                              "Play >",
                                                                              std::vector<std::string>{"Fullscreen"},
                                                                             TIMEOUT_MILLISECONDS,
                                                                             &outcome_vec);

    EXPECT_TRUE(is_clicked);
    EXPECT_TRUE(wait_for_play() );
    ASSERT_EQ  (outcome_vec.size(),
                1u);
    EXPECT_EQ  (outcome_vec.at(0),
                Stereo::Launcher::CheckboxOutcome::ALREADY_UNTICKED);
    EXPECT_EQ  (g_checkbox_state_at_play.load(),
                static_cast<int>(BST_UNCHECKED) );
}

TEST(ButtonClicker, ACheckboxThatTheDialogDoesNotHaveIsReportedAndTheButtonIsPressedAllTheSame)
{
    std::vector<Stereo::Launcher::CheckboxOutcome> outcome_vec;
    const TestDialog                  dialog(true,
                                             "Fullscreen");

    const bool is_clicked = Stereo::Launcher::ButtonClicker::click_when_shown(::GetCurrentProcess(),
                                                                              ::GetCurrentProcessId(),
                                                                              "Play >",
                                                                              std::vector<std::string>{"Windowed"},
                                                                             TIMEOUT_MILLISECONDS,
                                                                             &outcome_vec);

    EXPECT_TRUE(is_clicked);
    EXPECT_TRUE(wait_for_play() );
    ASSERT_EQ  (outcome_vec.size(),
                1u);
    EXPECT_EQ  (outcome_vec.at(0),
                Stereo::Launcher::CheckboxOutcome::NOT_FOUND);
}

TEST(ButtonClicker, EveryNamedCheckboxIsUntickedBeforeTheButtonIsPressedAlsoOneThatComesAfterIt)
{
    std::vector<Stereo::Launcher::CheckboxOutcome> outcome_vec;
    const TestDialog                               dialog(true,
                                                          "Fullscreen");

    const bool is_clicked = Stereo::Launcher::ButtonClicker::click_when_shown(::GetCurrentProcess(),
                                                                              ::GetCurrentProcessId(),
                                                                              "Play >",
                                                                              std::vector<std::string>{"Fullscreen", "vsync", "Loop"},
                                                                             TIMEOUT_MILLISECONDS,
                                                                             &outcome_vec);

    EXPECT_TRUE(is_clicked);
    EXPECT_TRUE(wait_for_play() );
    EXPECT_EQ  (outcome_vec,
                (std::vector<Stereo::Launcher::CheckboxOutcome>{Stereo::Launcher::CheckboxOutcome::UNTICKED,
                                                                Stereo::Launcher::CheckboxOutcome::UNTICKED,
                                                                Stereo::Launcher::CheckboxOutcome::NOT_FOUND}) );
    EXPECT_EQ  (g_checkbox_state_at_play.load(),
                static_cast<int>(BST_UNCHECKED) );
    EXPECT_EQ  (g_vsync_state_at_play.load(),
                static_cast<int>(BST_UNCHECKED) );
}
