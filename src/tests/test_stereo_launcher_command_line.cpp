/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for the command line of the stereo launcher.
 */
#include <gtest/gtest.h>
#include "runtime/launcher/command_line.h"

TEST(StereoLauncherCommandLineTest, EverythingIsRead)
{
    std::string               error;
    Stereo::Launcher::Options options;

    ASSERT_TRUE(Stereo::Launcher::CommandLine::parse({"--recipe", "r.json", "--session", "7-9", "--arguments", "-a \"b c\"",
                                                      "--working-directory", "C:\\work", "--wait", "--log", "C:\\demo\\demo.exe"},
                                                     &options,
                                                     &error) ) << error;

    EXPECT_EQ(options.recipe_path,
              "r.json");
    EXPECT_EQ(options.session_id,
              "7-9");
    EXPECT_EQ(options.arguments,
              "-a \"b c\"");
    EXPECT_EQ(options.working_directory,
              "C:\\work");
    EXPECT_EQ(options.executable_path,
              "C:\\demo\\demo.exe");
    EXPECT_TRUE(options.should_wait);
    EXPECT_TRUE(options.is_logging);
}

TEST(StereoLauncherCommandLineTest, TheButtonToPressIsRead)
{
    std::string               error;
    Stereo::Launcher::Options options;

    ASSERT_TRUE(Stereo::Launcher::CommandLine::parse({"--session", "s", "--recipe", "r.json", "--click-button", "Launch", "demo.exe"},
                                                     &options,
                                                     &error) ) << error;

    EXPECT_EQ(options.click_button_text,
              "Launch");
}

TEST(StereoLauncherCommandLineTest, EveryCheckboxToUntickIsRead)
{
    std::string               error;
    Stereo::Launcher::Options options;

    ASSERT_TRUE(Stereo::Launcher::CommandLine::parse({"--session", "s", "--recipe", "r.json", "--click-button", "Play", "--untick-checkbox", "Fullscreen", "--untick-checkbox", "VSync", "demo.exe"},
                                                     &options,
                                                     &error) ) << error;

    EXPECT_EQ(options.untick_checkbox_text_vec,
              (std::vector<std::string>{"Fullscreen", "VSync"}) );
}

TEST(StereoLauncherCommandLineTest, NoCheckboxIsUntickedUnlessOneIsGiven)
{
    std::string               error;
    Stereo::Launcher::Options options;

    ASSERT_TRUE(Stereo::Launcher::CommandLine::parse({"--session", "s", "--recipe", "r.json", "demo.exe"},
                                                     &options,
                                                     &error) ) << error;

    EXPECT_TRUE(options.untick_checkbox_text_vec.empty() );
}

TEST(StereoLauncherCommandLineTest, NoButtonIsPressedUnlessOneIsGiven)
{
    std::string               error;
    Stereo::Launcher::Options options;

    ASSERT_TRUE(Stereo::Launcher::CommandLine::parse({"--session", "s", "--recipe", "r.json", "demo.exe"},
                                                     &options,
                                                     &error) ) << error;

    EXPECT_TRUE(options.click_button_text.empty() );
}

TEST(StereoLauncherCommandLineTest, OnlyTheApplicationTheRecipeAndTheSessionAreNeeded)
{
    std::string               error;
    Stereo::Launcher::Options options;

    ASSERT_TRUE(Stereo::Launcher::CommandLine::parse({"--session", "s", "--recipe", "r.json", "demo.exe"},
                                                     &options,
                                                     &error) ) << error;

    EXPECT_FALSE(options.should_wait);
    EXPECT_FALSE(options.is_logging);
    EXPECT_TRUE (options.arguments.empty() );
    EXPECT_TRUE (options.working_directory.empty() );

    EXPECT_FALSE(Stereo::Launcher::CommandLine::parse({"--session", "s", "--recipe", "r.json"},
                                                      &options,
                                                      &error) );
    EXPECT_NE   (error.find("application"),
                 std::string::npos);

    EXPECT_FALSE(Stereo::Launcher::CommandLine::parse({"--session", "s", "demo.exe"},
                                                      &options,
                                                      &error) );
    EXPECT_NE   (error.find("--recipe"),
                 std::string::npos);

    EXPECT_FALSE(Stereo::Launcher::CommandLine::parse({"--recipe", "r.json", "demo.exe"},
                                                      &options,
                                                      &error) );
    EXPECT_NE   (error.find("--session"),
                 std::string::npos);
}

TEST(StereoLauncherCommandLineTest, WhatIsNotRightIsRefused)
{
    std::string               error;
    Stereo::Launcher::Options options;

    EXPECT_FALSE(Stereo::Launcher::CommandLine::parse({"--recipe"},
                                                      &options,
                                                      &error) );
    EXPECT_NE   (error.find("needs a value"),
                 std::string::npos);

    EXPECT_FALSE(Stereo::Launcher::CommandLine::parse({"--fullscreen", "demo.exe"},
                                                      &options,
                                                      &error) );
    EXPECT_NE   (error.find("--fullscreen"),
                 std::string::npos);

    EXPECT_FALSE(Stereo::Launcher::CommandLine::parse({"a.exe", "b.exe"},
                                                      &options,
                                                      &error) );
    EXPECT_NE   (error.find("More than one"),
                 std::string::npos);
}

TEST(StereoLauncherCommandLineTest, TheTimesAfterWhichAStalledApplicationIsEndedAreReadTogetherAndNeedAWait)
{
    std::string               error;
    Stereo::Launcher::Options options;

    ASSERT_TRUE(Stereo::Launcher::CommandLine::parse({"--session", "s", "--recipe", "r.json", "--terminate-stalled-after", "300", "--stalled-seconds", "5", "--wait", "demo.exe"},
                                                     &options,
                                                     &error) ) << error;

    EXPECT_EQ(options.stall_after_n_seconds,
              300u);
    EXPECT_EQ(options.stall_no_frames_n_seconds,
              5u);

    for (const auto& argument_vec : {std::vector<std::string>{"--terminate-stalled-after", "300", "--wait"},
                                     std::vector<std::string>{"--stalled-seconds", "5", "--wait"},
                                     std::vector<std::string>{"--terminate-stalled-after", "300", "--stalled-seconds", "5"},
                                     std::vector<std::string>{"--terminate-stalled-after", "0", "--stalled-seconds", "5", "--wait"},
                                     std::vector<std::string>{"--terminate-stalled-after", "-5", "--stalled-seconds", "5", "--wait"},
                                     std::vector<std::string>{"--terminate-stalled-after", "300", "--stalled-seconds", "5s", "--wait"}})
    {
        std::vector<std::string> all_argument_vec = {"--session", "s", "--recipe", "r.json", "demo.exe"};

        all_argument_vec.insert(all_argument_vec.end(),
                                argument_vec.begin(),
                                argument_vec.end  () );

        EXPECT_FALSE(Stereo::Launcher::CommandLine::parse(all_argument_vec,
                                                         &options,
                                                         &error) ) << argument_vec.at(1);
    }
}
