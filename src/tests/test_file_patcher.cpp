/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for FilePatcher: a known file gets its new bytes, once, and a file that is not the known one is never written to.
 */
#include <gtest/gtest.h>
#include "utils/files/file_patcher.h"
#include "utils/files/sha256.h"
#include "temp_directory.h"
#include <fstream>
#include <sstream>

class FilePatcherTest : public ::testing::Test
{
protected:
    FilePatcherTest()
        :m_is_cancelled(false),
         m_path        (m_directory.get_path() + "\\program.exe")
    {
        Utils::Files::FileEdit first_edit;
        Utils::Files::FileEdit last_edit;

        first_edit.expected_u8_vec = {'c'};
        first_edit.new_u8_vec      = {'C'};
        first_edit.n_first_byte    = 2;
        last_edit.expected_u8_vec  = {'g', 'h'};
        last_edit.new_u8_vec       = {'G', 'H'};
        last_edit.n_first_byte     = 6;

        m_patch.edit_vec            = {first_edit, last_edit};
        m_patch.original_sha256_hex = get_hash("abcdefgh");
        m_patch.patched_sha256_hex  = get_hash("abCdefGH");
    }

    bool apply()
    {
        return Utils::Files::FilePatcher::apply(m_path,
                                                m_patch,
                                                m_is_cancelled,
                                               &m_error);
    }

    std::string read() const
    {
        std::ifstream      file     (m_path,
                                     std::ios::binary);
        std::ostringstream file_text;

        file_text << file.rdbuf();

        return file_text.str();
    }

    void write(const std::string& in_text) const
    {
        std::ofstream file(m_path,
                           std::ios::binary);

        file << in_text;
    }

    static std::string get_hash(const std::string& in_text)
    {
        std::string result;

        Utils::Files::Sha256::hash_bytes(in_text.data(),
                                         in_text.size(),
                                        &result);

        return result;
    }

    Tests::TempDirectory    m_directory;
    std::string             m_error;
    std::atomic<bool>       m_is_cancelled;
    Utils::Files::FilePatch m_patch;
    std::string             m_path;
};

TEST_F(FilePatcherTest, TheEditsAreMadeOnceAndASecondTimeChangesNothing)
{
    write("abcdefgh");

    EXPECT_FALSE(Utils::Files::FilePatcher::is_applied(m_path,
                                                       m_patch) );
    ASSERT_TRUE (apply() ) << m_error;
    EXPECT_EQ   (read(),
                 "abCdefGH");
    EXPECT_TRUE (Utils::Files::FilePatcher::is_applied(m_path,
                                                       m_patch) );
    EXPECT_TRUE (apply() ) << m_error;
    EXPECT_EQ   (read(),
                 "abCdefGH");
}

TEST_F(FilePatcherTest, AnotherFileIsNotWrittenTo)
{
    /* It has the expected bytes at the right places, but it is another file. */
    write("abcdeXgh");

    EXPECT_FALSE(apply() );
    EXPECT_NE   (m_error.find("not the file which was expected"),
                 std::string::npos) << m_error;
    EXPECT_EQ   (read(),
                 "abcdeXgh");
}

TEST_F(FilePatcherTest, AnEditThatDoesNotFitTheKnownFileIsRefused)
{
    write("abcdefgh");

    m_patch.edit_vec.at(0).expected_u8_vec = {'x'};

    EXPECT_FALSE(apply() );
    EXPECT_NE   (m_error.find("expected bytes at 2"),
                 std::string::npos) << m_error;
    EXPECT_EQ   (read(),
                 "abcdefgh");

    /* Past the end of the file. */
    m_patch.edit_vec.at(0).expected_u8_vec = {'c'};
    m_patch.edit_vec.at(0).n_first_byte    = 100;

    EXPECT_FALSE(apply() );
    EXPECT_EQ   (read(),
                 "abcdefgh");
}

TEST_F(FilePatcherTest, AResultThatIsNotTheExpectedOneIsAnError)
{
    write("abcdefgh");

    m_patch.patched_sha256_hex = get_hash("something else");

    EXPECT_FALSE(apply() );
    EXPECT_NE   (m_error.find("after the change"),
                 std::string::npos) << m_error;
}

TEST_F(FilePatcherTest, AFileThatIsNotThereCannotBePatchedAndHasNoEdits)
{
    EXPECT_FALSE(apply() );
    EXPECT_FALSE(m_error.empty() );
    EXPECT_FALSE(Utils::Files::FilePatcher::is_applied(m_path,
                                                       m_patch) );
}

TEST_F(FilePatcherTest, ACancelStopsItBeforeTheFileIsWrittenTo)
{
    write("abcdefgh");

    m_is_cancelled = true;

    EXPECT_FALSE(apply() );
    EXPECT_EQ   (read(),
                 "abcdefgh");
}

TEST_F(FilePatcherTest, APatchWithoutEditsIsAlwaysApplied)
{
    write("anything");

    EXPECT_TRUE(Utils::Files::FilePatcher::is_applied(m_path,
                                                      Utils::Files::FilePatch() ));
}

TEST_F(FilePatcherTest, APatchWithoutEditsIsMadeInAnyFileAndOneWithEditsInNoneThatIsNotThere)
{
    Utils::Files::FilePatch patch;

    EXPECT_TRUE(Utils::Files::FilePatcher::is_applied("c:\\nowhere_of_a_test\\program.exe",
                                                      patch) );

    patch.edit_vec.resize(1);
    patch.edit_vec.at(0).new_u8_vec = {0x2F};

    EXPECT_FALSE(Utils::Files::FilePatcher::is_applied("c:\\nowhere_of_a_test\\program.exe",
                                                       patch) );
}
