/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "gtest/gtest.h"
#include "vr_player/app_catalog/dependency_finder.h"
#include "temp_directory.h"
#include <Windows.h>

class DependencyFinderTest : public ::testing::Test
{
protected:
    /* An application with a program of 32 bits, that needs one_of_a_test.dll and two_of_a_test.dll. */
    DependencyFinderTest()
    {
        VRPlayer::AppInstaller::DependencyPackage package;
        wchar_t                                   path_i16vec[32768] = {};

        ::GetEnvironmentVariableW(L"PATH",
                                  path_i16vec,
                                  32768);

        m_path                       = path_i16vec;
        package.file_vec             = {{"one_of_a_test.dll", "one", ""}, {"two_of_a_test.dll", "two", ""}};
        m_app.dependency_package_vec = {package};
        m_app.executable_path        = m_program_directory.get_path() + "\\program.exe";
        m_app.working_directory      = m_working_directory.get_path();

        copy_dll(m_app.executable_path,
                 true); /* in_is_x86 */
    }

    ~DependencyFinderTest() override
    {
        ::SetEnvironmentVariableW(L"PATH",
                                  m_path.c_str() );
    }

    /* Puts a DLL of Windows there. */
    void copy_dll(const std::string& in_path,
                  const bool&        in_is_x86) const
    {
        char directory_i8vec260[MAX_PATH] = {};

        if (in_is_x86)
        {
            ::GetSystemWow64DirectoryA(directory_i8vec260,
                                       MAX_PATH);
        }
        else
        {
            #if defined(_WIN64)
                ::GetSystemDirectoryA(directory_i8vec260,
                                      MAX_PATH);
            #else
                /* The name under which a program of 32 bits sees the other one. */
                ::GetWindowsDirectoryA(directory_i8vec260,
                                       MAX_PATH);
                ::strcat_s            (directory_i8vec260,
                                       "\\Sysnative");
            #endif
        }

        const std::string source_path = std::string(directory_i8vec260) +
                                        "\\version.dll";

        ASSERT_NE(::CopyFileA(source_path.c_str(),
                              in_path.c_str    (),
                              FALSE),
                  FALSE) << source_path;
    }

    /* The names of the files that are missing, with a space after each. */
    std::string get_missing_text() const
    {
        std::string result;

        for (const auto& package : VRPlayer::AppCatalog::DependencyFinder::find_missing(m_app) )
        {
            for (const auto& file : package.file_vec)
            {
                result += file.file_name +
                          " ";
            }
        }

        return result;
    }

    VRPlayer::AppCatalog::AppEntry m_app;
    std::wstring                   m_path;
    Tests::TempDirectory           m_path_directory;
    Tests::TempDirectory           m_program_directory;
    Tests::TempDirectory           m_working_directory;
};

TEST_F(DependencyFinderTest, AFileIsMissingUntilItIsNextToTheProgram)
{
    EXPECT_EQ(get_missing_text(),
              "one_of_a_test.dll two_of_a_test.dll ");

    copy_dll(m_program_directory.get_path() + "\\one_of_a_test.dll",
             true); /* in_is_x86 */

    EXPECT_EQ(get_missing_text(),
              "two_of_a_test.dll ");

    copy_dll(m_program_directory.get_path() + "\\two_of_a_test.dll",
             true); /* in_is_x86 */

    EXPECT_EQ(get_missing_text(),
              "");
}

TEST_F(DependencyFinderTest, TheWorkingDirectoryAndThePathAreSearchedToo)
{
    const std::string path_text = "c:\\nowhere_of_a_test;;" +
                                  m_path_directory.get_path();

    copy_dll(m_working_directory.get_path() + "\\one_of_a_test.dll",
             true); /* in_is_x86 */
    copy_dll(m_path_directory.get_path() + "\\two_of_a_test.dll",
             true); /* in_is_x86 */

    EXPECT_EQ(get_missing_text(),
              "two_of_a_test.dll ");

    ::SetEnvironmentVariableA("PATH",
                              path_text.c_str() );

    EXPECT_EQ(get_missing_text(),
              "");
}

TEST_F(DependencyFinderTest, ADllOfTheOtherArchitectureDoesNotCount)
{
    m_app.dependency_package_vec.at(0).file_vec.resize(1);

    copy_dll(m_program_directory.get_path() + "\\one_of_a_test.dll",
             false); /* in_is_x86 */

    EXPECT_EQ(get_missing_text(),
              "one_of_a_test.dll ");

    /* Windows goes on to the next directory, and so does the finder. */
    copy_dll(m_working_directory.get_path() + "\\one_of_a_test.dll",
             true); /* in_is_x86 */

    EXPECT_EQ(get_missing_text(),
              "");

    /* For a program of 64 bits it is the other way around. */
    copy_dll(m_app.executable_path,
             false); /* in_is_x86 */

    EXPECT_EQ(get_missing_text(),
              "");

    ::DeleteFileA( (m_program_directory.get_path() + "\\one_of_a_test.dll").c_str() );

    EXPECT_EQ(get_missing_text(),
              "one_of_a_test.dll ");
}

TEST_F(DependencyFinderTest, AFileOfTheSystemIsThere)
{
    m_app.dependency_package_vec.at(0).file_vec = {{"kernel32.dll", "kernel32", ""}};

    EXPECT_EQ(get_missing_text(),
              "");

    /* Also before the application is downloaded. */
    m_app.executable_path = "c:\\nowhere_of_a_test\\program.exe";

    EXPECT_EQ(get_missing_text(),
              "");
}
