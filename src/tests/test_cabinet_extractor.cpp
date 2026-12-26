/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "gtest/gtest.h"
#include "utils/files/cabinet_extractor.h"
#include "utils/files/directory_operations.h"
#include "cabinet_fixture.h"
#include "temp_directory.h"
#include <fstream>
#include <sstream>

class CabinetExtractorTest : public ::testing::Test
{
protected:
    CabinetExtractorTest()
        :m_is_cancelled  (false),
         m_attached_path (m_directory.get_path() + "\\attached.cab"),
         m_inner_path    (m_directory.get_path() + "\\inner.cab"),
         m_installer_path(m_directory.get_path() + "\\setup.exe")
    {
        write(m_installer_path,
              Tests::CabinetFixture::get_installer_bytes() );
    }

    std::string get_text(const std::string& in_path) const
    {
        std::ostringstream file_text;
        std::ifstream      input_file(in_path,
                                      std::ios::binary);

        file_text << input_file.rdbuf();

        return file_text.str();
    }

    void write(const std::string& in_path,
               const std::string& in_bytes) const
    {
        std::ofstream output_file(in_path,
                                  std::ios::binary);

        output_file.write(in_bytes.data(),
                          static_cast<std::streamsize>(in_bytes.size() ) );
    }

    Tests::TempDirectory m_directory;
    std::string          m_error;
    std::atomic<bool>    m_is_cancelled;
    std::string          m_attached_path;
    std::string          m_inner_path;
    std::string          m_installer_path;
};

TEST_F(CabinetExtractorTest, FilesComeOutOfACabinetInACabinetThatIsAttachedToAProgram)
{
    const std::string two_path = m_directory.get_path() + "\\two.dll";

    ASSERT_TRUE(Utils::Files::CabinetExtractor::copy_attached_cabinet(m_installer_path,
                                                                      m_attached_path,
                                                                      m_is_cancelled,
                                                                     &m_error) ) << m_error;
    ASSERT_TRUE(Utils::Files::CabinetExtractor::extract_files(m_attached_path,
                                                              {{"inner.cab", m_inner_path}},
                                                              m_is_cancelled,
                                                             &m_error) ) << m_error;
    ASSERT_TRUE(Utils::Files::CabinetExtractor::extract_files(m_inner_path,
                                                              {{"FL_two_dll", two_path}},
                                                              m_is_cancelled,
                                                             &m_error) ) << m_error;

    EXPECT_EQ   (get_text(two_path),
                 "second file");
    EXPECT_FALSE(Utils::Files::DirectoryOperations::is_file(m_directory.get_path() + "\\FL_one_dll") );
}

TEST_F(CabinetExtractorTest, ACabinetAcrossTheBorderOfTwoChunksIsFound)
{
    constexpr size_t N_CHUNK_BYTES = 1 << 20;

    const std::string installer_bytes  = Tests::CabinetFixture::get_installer_bytes();
    const size_t      n_cabinet_byte   = installer_bytes.rfind("MSCF");
    const std::string cabinet_bytes    = installer_bytes.substr(n_cabinet_byte);

    for (const size_t n_bytes_before_border : {1u, 20u, 35u, 36u})
    {
        const std::string padding(N_CHUNK_BYTES - n_bytes_before_border,
                                  'x');

        write(m_installer_path,
              padding + cabinet_bytes);

        ASSERT_TRUE(Utils::Files::CabinetExtractor::copy_attached_cabinet(m_installer_path,
                                                                          m_attached_path,
                                                                          m_is_cancelled,
                                                                         &m_error) ) << n_bytes_before_border << ": " << m_error;
        EXPECT_TRUE(Utils::Files::CabinetExtractor::extract_files(m_attached_path,
                                                                  {{"inner.cab", m_inner_path}},
                                                                  m_is_cancelled,
                                                                 &m_error) ) << n_bytes_before_border << ": " << m_error;
    }
}

TEST_F(CabinetExtractorTest, WhatIsNotThereIsAnError)
{
    ASSERT_TRUE (Utils::Files::CabinetExtractor::copy_attached_cabinet(m_installer_path,
                                                                       m_attached_path,
                                                                       m_is_cancelled,
                                                                      &m_error) ) << m_error;
    EXPECT_FALSE(Utils::Files::CabinetExtractor::extract_files(m_attached_path,
                                                               {{"other.cab", m_inner_path}},
                                                               m_is_cancelled,
                                                              &m_error) );
    EXPECT_NE   (m_error.find("does not have all the files"),
                 std::string::npos) << m_error;

    write(m_installer_path,
          "MZ a program without a cabinet, although it says MSCF somewhere in the middle of it");

    EXPECT_FALSE(Utils::Files::CabinetExtractor::copy_attached_cabinet(m_installer_path,
                                                                       m_attached_path,
                                                                       m_is_cancelled,
                                                                      &m_error) );
    EXPECT_NE   (m_error.find("There is no cabinet"),
                 std::string::npos) << m_error;

    write(m_attached_path,
          "not a cabinet");

    EXPECT_FALSE(Utils::Files::CabinetExtractor::extract_files(m_attached_path,
                                                               {{"inner.cab", m_inner_path}},
                                                               m_is_cancelled,
                                                              &m_error) );
}

TEST_F(CabinetExtractorTest, ACancelStopsBoth)
{
    ASSERT_TRUE(Utils::Files::CabinetExtractor::copy_attached_cabinet(m_installer_path,
                                                                      m_attached_path,
                                                                      m_is_cancelled,
                                                                     &m_error) ) << m_error;

    m_is_cancelled = true;

    EXPECT_FALSE(Utils::Files::CabinetExtractor::copy_attached_cabinet(m_installer_path,
                                                                       m_inner_path,
                                                                       m_is_cancelled,
                                                                      &m_error) );
    EXPECT_EQ   (m_error,
                 "Cancelled");
    EXPECT_FALSE(Utils::Files::CabinetExtractor::extract_files(m_attached_path,
                                                               {{"inner.cab", m_inner_path}},
                                                               m_is_cancelled,
                                                              &m_error) );
    EXPECT_EQ   (m_error,
                 "Cancelled");
}
