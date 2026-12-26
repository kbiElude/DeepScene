/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "gtest/gtest.h"
#include "vr_player/app_catalog/required_file_finder.h"
#include "temp_directory.h"
#include <fstream>

TEST(RequiredFileFinderTest, AFileIsMissingUntilItIsNextToTheProgram)
{
    VRPlayer::AppCatalog::AppEntry app;
    const Tests::TempDirectory     temp_directory;

    app.executable_path              = temp_directory.get_path() + "\\program.exe";
    app.required_files.file_name_vec = {"one_of_a_test.dll", "two_of_a_test.dll"};

    EXPECT_EQ(VRPlayer::AppCatalog::RequiredFileFinder::find_missing(app),
              app.required_files.file_name_vec);

    {
        std::ofstream output_file(temp_directory.get_path() + "\\one_of_a_test.dll",
                                  std::ios::binary);

        output_file << "x";
    }

    EXPECT_EQ(VRPlayer::AppCatalog::RequiredFileFinder::find_missing(app),
              std::vector<std::string>{"two_of_a_test.dll"});
}

TEST(RequiredFileFinderTest, AFileOfTheSystemFor32BitProgramsIsThere)
{
    VRPlayer::AppCatalog::AppEntry app;

    app.executable_path              = "c:\\nowhere_of_a_test\\program.exe";
    app.required_files.file_name_vec = {"kernel32.dll"};

    EXPECT_TRUE(VRPlayer::AppCatalog::RequiredFileFinder::find_missing(app).empty() );
}
