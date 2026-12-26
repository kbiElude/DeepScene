/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for the loader of the catalog of the VR player: what an application takes from the recipe and from the catalog, how an
 * application whose files are missing is listed, where an application is downloaded from, and what is refused, with the place of
 * the error.
 */
#include <gtest/gtest.h>
#include "vr_player/app_catalog/catalog_loader.h"
#include "data_fixtures.h"
#include "fixtures.h"
#include "temp_directory.h"
#include "utils/files/directory_operations.h"
#include <algorithm>
#include <fstream>
#include <Windows.h>

static std::string get_directory(const std::string& in_path)
{
    std::string result = in_path.substr(0,
                                        in_path.find_last_of("\\/") );

    std::replace(result.begin(),
                 result.end  (),
                 '/',
                 '\\');

    return result;
}

static std::string get_json_path(const std::string& in_path)
{
    std::string result;

    for (const char character : in_path)
    {
        result += (character == '\\') ? std::string("\\\\")
                                      : std::string(1,
                                                    character);
    }

    return result;
}

class CatalogLoaderTest : public ::testing::Test
{
protected:
    /* The text of a catalog of one application which is there, with the fields the test adds to it. */
    std::string get_text(const std::string& in_extra_fields = std::string()) const
    {
        return "{\"catalog_version\": 0, \"apps\": [{\"id\": \"fr08\", \"recipe\": \"fr08_example.json\", \"executable\": \"" +
               get_json_path(Tests::Fixtures::get_test_executable_path() ) + "\"" + in_extra_fields + "}]}";
    }

    bool parse(const std::string& in_text)
    {
        return VRPlayer::AppCatalog::CatalogLoader::parse(in_text,
                                                          get_directory(Tests::DataFixtures::get_recipe_example_filename() ),
                                                          &m_catalog,
                                                          &m_error);
    }

    VRPlayer::AppCatalog::Catalog m_catalog;
    std::string                   m_error;
};

TEST_F(CatalogLoaderTest, AnApplicationTakesItsNameAndDescriptionFromTheRecipe)
{
    ASSERT_TRUE(parse(get_text() ) ) << m_error;
    ASSERT_EQ  (m_catalog.app_vec.size(),
                1u);

    const auto& app = m_catalog.app_vec.at(0);

    EXPECT_EQ(app.id,
              "fr08");
    EXPECT_EQ(app.name,
              "fr08");
    EXPECT_FALSE(app.description.empty() );
    EXPECT_FLOAT_EQ(app.overlay_parallax,
                    0.0f);
    EXPECT_TRUE (app.unavailable_reason.empty() ) << app.unavailable_reason;
    EXPECT_TRUE (app.arguments.empty() );
    EXPECT_EQ(app.executable_path,
              Tests::Fixtures::get_test_executable_path() );
    EXPECT_EQ(app.working_directory,
              get_directory(Tests::Fixtures::get_test_executable_path() ) );
}

TEST_F(CatalogLoaderTest, TheCatalogCanSayTheTitleTheArgumentsAndTheWorkingDirectory)
{
    ASSERT_TRUE(parse(get_text(", \"title\": \"The corridor\", \"arguments\": \"-windowed\", \"working_directory\": \"work/dir\"") ) ) << m_error;

    const auto& app = m_catalog.app_vec.at(0);

    EXPECT_EQ(app.name,
              "The corridor");
    EXPECT_EQ(app.arguments,
              "-windowed");
    EXPECT_EQ(app.working_directory,
              get_directory(Tests::DataFixtures::get_recipe_example_filename() ) + "\\work\\dir");
    EXPECT_TRUE(app.unavailable_reason.empty() ) << app.unavailable_reason;
}

TEST_F(CatalogLoaderTest, TheCatalogCanGiveAnAddressForThePictureOfAnApplicationWhichIsKeptNextToTheCatalog)
{
    ASSERT_TRUE(parse(get_text() ) ) << m_error;

    EXPECT_TRUE(m_catalog.app_vec.at(0).thumbnail_url.empty() );
    EXPECT_TRUE(m_catalog.app_vec.at(0).thumbnail_path.empty() );

    ASSERT_TRUE(parse(get_text(", \"thumbnail\": \"https://pictures.example/shots/1221.jpg\"") ) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).thumbnail_url,
              "https://pictures.example/shots/1221.jpg");
    EXPECT_EQ(m_catalog.app_vec.at(0).thumbnail_path,
              get_directory(Tests::DataFixtures::get_recipe_example_filename() ) + "\\thumbnails\\fr08.jpg");

    /* The file has the kind of the picture that the address names. */
    ASSERT_TRUE(parse(get_text(", \"thumbnail\": \"https://pictures.example/shots/1884.gif\"") ) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).thumbnail_path,
              get_directory(Tests::DataFixtures::get_recipe_example_filename() ) + "\\thumbnails\\fr08.gif");

    ASSERT_TRUE(parse(get_text(", \"thumbnail\": \"https://pictures.example/shot\"") ) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).thumbnail_path,
              get_directory(Tests::DataFixtures::get_recipe_example_filename() ) + "\\thumbnails\\fr08.img");
}

TEST_F(CatalogLoaderTest, TheAddressOfAPictureMustBeHttpsAndAText)
{
    EXPECT_FALSE(parse(get_text(", \"thumbnail\": \"http://pictures.example/shot.jpg\"") ) );
    EXPECT_NE   (m_error.find("apps[0].thumbnail: expected an address of https"),
                 std::string::npos) << m_error;

    EXPECT_FALSE(parse(get_text(", \"thumbnail\": 5") ) );
    EXPECT_NE   (m_error.find("apps[0].thumbnail: expected a text"),
                 std::string::npos) << m_error;
}

TEST_F(CatalogLoaderTest, TheCatalogCanSayWhichButtonOfTheFirstDialogIsPressedForTheUser)
{
    ASSERT_TRUE(parse(get_text(", \"launch_button\": \"Launch\"") ) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).launch_button_text,
              "Launch");
}

TEST_F(CatalogLoaderTest, TheCatalogCanSayWhichCheckboxesOfTheFirstDialogAreUntickedForTheUser)
{
    ASSERT_TRUE(parse(get_text(", \"launch_button\": \"Play\", \"untick_checkboxes\": [\"Fullscreen\", \"VSync\"]") ) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).untick_checkbox_text_vec,
              (std::vector<std::string>{"Fullscreen", "VSync"}) );
}

TEST_F(CatalogLoaderTest, AListOfCheckboxesThatIsNotAListOfTextsIsRefused)
{
    for (const char* value_ptr : {"\"Fullscreen\"", "[]", "[\"\"]", "[1]"})
    {
        EXPECT_FALSE(parse(get_text(std::string(", \"untick_checkboxes\": ") + value_ptr) ) ) << value_ptr;
        EXPECT_NE   (m_error.find("untick_checkboxes"),
                     std::string::npos) << m_error;
    }
}

TEST_F(CatalogLoaderTest, NoCheckboxIsUntickedUnlessTheCatalogNamesOne)
{
    ASSERT_TRUE(parse(get_text("") ) ) << m_error;

    EXPECT_TRUE(m_catalog.app_vec.at(0).untick_checkbox_text_vec.empty() );
}

TEST_F(CatalogLoaderTest, TheCatalogCanSayWhyAnApplicationWhoseRecipeIsThereCannotBeStarted)
{
    ASSERT_TRUE(parse(get_text(", \"unavailable_reason\": \"Not converted yet.\"") ) ) << m_error;

    const auto& app = m_catalog.app_vec.at(0);

    EXPECT_EQ(app.unavailable_reason,
              "Not converted yet.");

    /* The recipe is read all the same: the name and the description are its. */
    EXPECT_FALSE(app.description.empty() );

    EXPECT_FALSE(parse(get_text(", \"unavailable_reason\": 5") ) );
    EXPECT_NE   (m_error.find("unavailable_reason"),
                 std::string::npos);
}

TEST_F(CatalogLoaderTest, RelativePathsAreRelativeToTheCatalogAndTheOtherSeparatorIsAccepted)
{
    ASSERT_TRUE(parse("{\"catalog_version\": 0, \"apps\": [{\"id\": \"a\", \"recipe\": \"x/y.json\", \"executable\": \"z/w.exe\"}]}") ) << m_error;

    const std::string base = get_directory(Tests::DataFixtures::get_recipe_example_filename() );

    EXPECT_EQ(m_catalog.app_vec.at(0).recipe_path,
              base + "\\x\\y.json");
    EXPECT_EQ(m_catalog.app_vec.at(0).executable_path,
              base + "\\z\\w.exe");
}

TEST_F(CatalogLoaderTest, DotsInAPathAreResolvedSoThatTheDisplayedPathIsWhereTheFileIs)
{
    ASSERT_TRUE(VRPlayer::AppCatalog::CatalogLoader::parse("{\"catalog_version\": 0, \"apps\": [{\"id\": \"a\", \"recipe\": \"../r/./x.json\", \"executable\": \"C:/p/../q/e.exe\"}]}",
                                                           "D:\\base\\dir",
                                                           &m_catalog,
                                                           &m_error) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).recipe_path,
              "D:\\base\\r\\x.json");
    EXPECT_EQ(m_catalog.app_vec.at(0).executable_path,
              "C:\\q\\e.exe");

    /* A ".." above the root of a drive has nothing to remove. */
    ASSERT_TRUE(VRPlayer::AppCatalog::CatalogLoader::parse("{\"catalog_version\": 0, \"apps\": [{\"id\": \"a\", \"recipe\": \"r.json\", \"executable\": \"C:/../e.exe\"}]}",
                                                           "D:\\base",
                                                           &m_catalog,
                                                           &m_error) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).executable_path,
              "C:\\..\\e.exe");
}

TEST_F(CatalogLoaderTest, AnApplicationWithoutItsFilesIsListedWithTheReason)
{
    ASSERT_TRUE(parse("{\"catalog_version\": 0, \"apps\": [{\"id\": \"no-recipe\", \"recipe\": \"nothing.json\", \"executable\": \"" +
                      get_json_path(Tests::Fixtures::get_test_executable_path() ) + "\"}," +
                      "{\"id\": \"no-exe\", \"recipe\": \"fr08_example.json\", \"executable\": \"nothing.exe\"}," +
                      "{\"id\": \"bad-recipe\", \"recipe\": \"" + get_json_path(Tests::Fixtures::get_test_executable_path() ) + "\", \"executable\": \"" +
                      get_json_path(Tests::Fixtures::get_test_executable_path() ) + "\"}]}") ) << m_error;
    ASSERT_EQ  (m_catalog.app_vec.size(),
                3u);

    /* They are listed by name: bad-recipe, fr08 (the name of the recipe, for no-exe), no-recipe. */
    EXPECT_NE(m_catalog.app_vec.at(0).unavailable_reason.find("The recipe is not valid"),
              std::string::npos);

    EXPECT_NE(m_catalog.app_vec.at(1).unavailable_reason.find("The application cannot be found"),
              std::string::npos);
    EXPECT_EQ(m_catalog.app_vec.at(1).name,
              "fr08");

    EXPECT_NE(m_catalog.app_vec.at(2).unavailable_reason.find("The recipe cannot be found"),
              std::string::npos);
    EXPECT_EQ(m_catalog.app_vec.at(2).name,
              "no-recipe");
}

TEST_F(CatalogLoaderTest, AnEmptyCatalogAndAByteOrderMarkAreAccepted)
{
    EXPECT_TRUE(parse("{\"catalog_version\": 0, \"apps\": []}") ) << m_error;
    EXPECT_TRUE(m_catalog.app_vec.empty() );

    EXPECT_TRUE(parse("\xEF\xBB\xBF{\"catalog_version\": 0, \"apps\": []}") ) << m_error;
}

TEST_F(CatalogLoaderTest, WhatIsNotRightIsRefusedWithItsPlace)
{
    const struct
    {
        std::string text;
        std::string error_part;
    } case_array[] =
    {
        {"{",                                                                               "Not valid JSON"},
        {"[]",                                                                              "must be a JSON object"},
        {"{\"catalog_version\": 0, \"apps\": [], \"x\": 1}",                                "unknown field \"x\""},
        {"{\"apps\": []}",                                                                  "catalog_version"},
        {"{\"catalog_version\": 1, \"apps\": []}",                                          "catalog_version"},
        {"{\"catalog_version\": 0}",                                                        "apps: expected a list"},
        {"{\"catalog_version\": 0, \"apps\": [5]}",                                         "apps[0]: expected an object"},
        {"{\"catalog_version\": 0, \"apps\": [{\"recipe\": \"r\", \"executable\": \"e\"}]}", "apps[0].id: is missing"},
        {"{\"catalog_version\": 0, \"apps\": [{\"id\": \"\", \"recipe\": \"r\", \"executable\": \"e\"}]}", "apps[0].id: expected a text which is not empty"},
        {"{\"catalog_version\": 0, \"apps\": [{\"id\": \"a b\", \"recipe\": \"r\", \"executable\": \"e\"}]}", "apps[0].id: only letters"},
        {"{\"catalog_version\": 0, \"apps\": [{\"id\": \"a\", \"executable\": \"e\"}]}",    "apps[0].recipe: is missing"},
        {"{\"catalog_version\": 0, \"apps\": [{\"id\": \"a\", \"recipe\": \"r\"}]}",        "apps[0].executable: is missing"},
        {"{\"catalog_version\": 0, \"apps\": [{\"id\": \"a\", \"recipe\": \"r\", \"executable\": 3}]}", "apps[0].executable: expected"},
        {"{\"catalog_version\": 0, \"apps\": [{\"id\": \"a\", \"recipe\": \"r\", \"executable\": \"e\", \"arguments\": 1}]}", "apps[0].arguments: expected a text"},
        {"{\"catalog_version\": 0, \"apps\": [{\"id\": \"a\", \"recipe\": \"r\", \"executable\": \"e\", \"api\": \"d3d8\"}]}", "apps[0]: unknown field \"api\""},
        {"{\"catalog_version\": 0, \"apps\": [{\"id\": \"a\", \"recipe\": \"r\", \"executable\": \"e\"}, {\"id\": \"a\", \"recipe\": \"r\", \"executable\": \"e\"}]}", "apps[1].id: \"a\" is used"}
    };

    for (const auto& test_case : case_array)
    {
        EXPECT_FALSE(parse(test_case.text) ) << test_case.text;
        EXPECT_NE   (m_error.find(test_case.error_part),
                     std::string::npos) << test_case.text << " -> " << m_error;
    }
}

TEST_F(CatalogLoaderTest, ACatalogWhichIsNotThereIsNotRead)
{
    EXPECT_FALSE(VRPlayer::AppCatalog::CatalogLoader::load("Z:/no/such/catalog.json",
                                                           &m_catalog,
                                                           &m_error) );
    EXPECT_NE   (m_error.find("Cannot open"),
                 std::string::npos);
}

TEST_F(CatalogLoaderTest, TheCatalogWhichComesWithTheRepositoryListsTheAppsOfTheRepository)
{
    /* Its executable is downloaded when it is first launched, so the catalog is usable without it. */
    ASSERT_TRUE(VRPlayer::AppCatalog::CatalogLoader::load(std::string(DEMOVRPLAYER_APPS_DIR) + "/apps.json",
                                                          &m_catalog,
                                                          &m_error) ) << m_error;
    ASSERT_EQ  (m_catalog.app_vec.size(),
                9u);

    /* Ceasefire (Direct3D 9): Fullscreen and VSync unticked, Run pressed, an archive to download, one change to the program and two files that the
     * demo depends on. The catalog is sorted by name, so it comes first.
     */
    EXPECT_EQ(m_catalog.app_vec.at(0).id,
              "ceasefire");
    EXPECT_EQ(m_catalog.app_vec.at(0).name,
              "Ceasefire (all falls down..) by CNCD & Fairlight (2010)");
    EXPECT_EQ(m_catalog.app_vec.at(0).launch_button_text,
              "Run");
    EXPECT_EQ(m_catalog.app_vec.at(0).untick_checkbox_text_vec,
              (std::vector<std::string>{"Fullscreen", "VSync"}) );
    EXPECT_TRUE(m_catalog.app_vec.at(0).unavailable_reason.empty() ) << m_catalog.app_vec.at(0).unavailable_reason;
    EXPECT_EQ(m_catalog.app_vec.at(0).install_spec.executable_patch.edit_vec.size(),
              1u);
    EXPECT_EQ(m_catalog.app_vec.at(0).install_spec.executable_path,
              m_catalog.app_vec.at(0).executable_path);
    ASSERT_EQ(m_catalog.app_vec.at(0).dependency_package_vec.size(),
              1u);
    EXPECT_EQ(m_catalog.app_vec.at(0).dependency_package_vec.at(0).file_vec.size(),
              2u);
    EXPECT_NE(m_catalog.app_vec.at(0).dependency_package_vec.at(0).instructions.find("7-Zip"),
              std::string::npos);
    EXPECT_GE(m_catalog.app_vec.at(0).install_spec.url_vec.size(),
              2u);
    EXPECT_EQ(m_catalog.app_vec.at(0).install_spec.sha256_hex.size(),
              64u);
    EXPECT_EQ(m_catalog.app_vec.at(0).install_spec.n_archive_bytes,
              85729511u);
    EXPECT_NE(m_catalog.app_vec.at(0).install_spec.install_directory.find("\\apps\\ceasefire"),
              std::string::npos);

    /* Chaos Theory (OpenGL): Fullscreen and V-sync unticked, GO! pressed, a picture of 4 to 3, no stall guard (it ends by itself), a recipe which
     * is valid, and an archive to download.
     */
    EXPECT_EQ(m_catalog.app_vec.at(1).id,
              "chaos_theory");
    EXPECT_EQ(m_catalog.app_vec.at(1).name,
              "Chaos Theory by Conspiracy (2006)");
    EXPECT_TRUE(m_catalog.app_vec.at(1).unavailable_reason.empty() ) << m_catalog.app_vec.at(1).unavailable_reason;
    EXPECT_EQ(m_catalog.app_vec.at(1).launch_button_text,
              "GO!");
    EXPECT_EQ(m_catalog.app_vec.at(1).untick_checkbox_text_vec,
              (std::vector<std::string>{"Fullscreen", "V-sync"}) );
    EXPECT_EQ(m_catalog.app_vec.at(1).eye_aspect.width,
              4u);
    EXPECT_EQ(m_catalog.app_vec.at(1).eye_aspect.height,
              3u);
    EXPECT_EQ(m_catalog.app_vec.at(1).stall_termination.after_n_seconds,
              0u);
    EXPECT_GE(m_catalog.app_vec.at(1).install_spec.url_vec.size(),
              2u);
    EXPECT_EQ(m_catalog.app_vec.at(1).install_spec.sha256_hex.size(),
              64u);
    EXPECT_EQ(m_catalog.app_vec.at(1).install_spec.n_archive_bytes,
              67787u);

    /* It is the only one whose card warns of its camera. */
    for (const auto& app : m_catalog.app_vec)
    {
        EXPECT_EQ(app.has_intense_motion,
                  app.id == "chaos_theory") << app.id;
    }
    EXPECT_NE(m_catalog.app_vec.at(1).install_spec.install_directory.find("\\apps\\chaos_theory"),
              std::string::npos);

    /* Debris (Direct3D 9): Full screen and Wait for VSync unticked, Demo pressed, and an archive to download. */
    EXPECT_EQ(m_catalog.app_vec.at(2).id,
              "debris");
    EXPECT_EQ(m_catalog.app_vec.at(2).name,
              "Debris by Farbrausch (2007)");
    EXPECT_EQ(m_catalog.app_vec.at(2).launch_button_text,
              "Demo");
    EXPECT_EQ(m_catalog.app_vec.at(2).untick_checkbox_text_vec,
              (std::vector<std::string>{"Full screen", "Wait for VSync"}) );
    EXPECT_TRUE(m_catalog.app_vec.at(2).unavailable_reason.empty() ) << m_catalog.app_vec.at(2).unavailable_reason;
    EXPECT_GE(m_catalog.app_vec.at(2).install_spec.url_vec.size(),
              2u);
    EXPECT_EQ(m_catalog.app_vec.at(2).install_spec.sha256_hex.size(),
              64u);
    EXPECT_EQ(m_catalog.app_vec.at(2).install_spec.n_archive_bytes,
              183462u);
    EXPECT_NE(m_catalog.app_vec.at(2).install_spec.install_directory.find("\\apps\\debris"),
              std::string::npos);

    EXPECT_EQ(m_catalog.app_vec.at(3).id,
              "fr08");
    EXPECT_EQ(m_catalog.app_vec.at(3).name,
              "fr08 by Farbrausch (2000)");
    EXPECT_EQ(m_catalog.app_vec.at(3).unavailable_reason.find("recipe"),
              std::string::npos) << m_catalog.app_vec.at(3).unavailable_reason;

    /* Where it comes from: mirrors which are https, and what the archive has to be. */
    EXPECT_GE(m_catalog.app_vec.at(3).install_spec.url_vec.size(),
              2u);
    EXPECT_EQ(m_catalog.app_vec.at(3).install_spec.sha256_hex.size(),
              64u);
    EXPECT_EQ(m_catalog.app_vec.at(3).install_spec.n_archive_bytes,
              66454u);
    EXPECT_NE(m_catalog.app_vec.at(3).install_spec.install_directory.find("\\apps\\fr08"),
              std::string::npos);

    /* fr08 wants its overlays (the text and circles of its scenes) in front of the screen: the recipe has an amount. */
    EXPECT_GT(m_catalog.app_vec.at(3).overlay_parallax,
              0.0f);

    /* Gerbera (OpenGL): the archive is listed and the recipe is there (for the replay tools),, and it is started like the others. */
    EXPECT_EQ(m_catalog.app_vec.at(4).id,
              "gerbera");
    EXPECT_EQ(m_catalog.app_vec.at(4).name,
              "Gerbera by Moppi Productions (2001)");
    EXPECT_TRUE(m_catalog.app_vec.at(4).unavailable_reason.empty() ) << m_catalog.app_vec.at(4).unavailable_reason;
    EXPECT_GE(m_catalog.app_vec.at(4).install_spec.url_vec.size(),
              2u);
    EXPECT_EQ(m_catalog.app_vec.at(4).install_spec.sha256_hex.size(),
              64u);
    EXPECT_EQ(m_catalog.app_vec.at(4).install_spec.n_archive_bytes,
              7877223u);
    EXPECT_NE(m_catalog.app_vec.at(4).install_spec.install_directory.find("\\apps\\gerbera"),
              std::string::npos);

    /* Kasparov: a recipe which is valid, and an archive of the demo to download, from the mirrors of scene.org. */
    EXPECT_EQ(m_catalog.app_vec.at(5).id,
              "kasparov");
    EXPECT_EQ(m_catalog.app_vec.at(5).name,
              "Kasparov by Elitegroup (1999)");
    EXPECT_EQ(m_catalog.app_vec.at(5).unavailable_reason.find("recipe"),
              std::string::npos) << m_catalog.app_vec.at(5).unavailable_reason;
    EXPECT_GE(m_catalog.app_vec.at(5).install_spec.url_vec.size(),
              2u);
    EXPECT_EQ(m_catalog.app_vec.at(5).install_spec.sha256_hex.size(),
              64u);
    EXPECT_EQ(m_catalog.app_vec.at(5).install_spec.n_archive_bytes,
              4389733u);
    EXPECT_NE(m_catalog.app_vec.at(5).install_spec.install_directory.find("\\apps\\kasparov"),
              std::string::npos);

    /* Propaganda (OpenGL): a recipe which is valid, started like the others (Fullscreen unticked, Start pressed), and an archive to download.
     * The catalog is sorted by name, so it comes before Tesla.
     */
    EXPECT_EQ(m_catalog.app_vec.at(6).id,
              "propaganda");
    EXPECT_EQ(m_catalog.app_vec.at(6).name,
              "Propaganda by INF (2001)");
    EXPECT_TRUE(m_catalog.app_vec.at(6).unavailable_reason.empty() ) << m_catalog.app_vec.at(6).unavailable_reason;
    EXPECT_EQ(m_catalog.app_vec.at(6).launch_button_text,
              "Start");
    EXPECT_EQ(m_catalog.app_vec.at(6).untick_checkbox_text_vec,
              std::vector<std::string>{"Fullscreen"});
    EXPECT_GE(m_catalog.app_vec.at(6).install_spec.url_vec.size(),
              2u);
    EXPECT_EQ(m_catalog.app_vec.at(6).install_spec.sha256_hex.size(),
              64u);
    EXPECT_EQ(m_catalog.app_vec.at(6).install_spec.n_archive_bytes,
              6030064u);
    EXPECT_NE(m_catalog.app_vec.at(6).install_spec.install_directory.find("\\apps\\propaganda"),
              std::string::npos);

    /* Tesla (OpenGL): a recipe which is valid, and an archive of the demo to download. */
    EXPECT_EQ(m_catalog.app_vec.at(7).id,
              "tesla");
    EXPECT_EQ(m_catalog.app_vec.at(7).name,
              "Tesla by Sunflower (2000)");
    EXPECT_EQ(m_catalog.app_vec.at(7).unavailable_reason.find("recipe"),
              std::string::npos) << m_catalog.app_vec.at(7).unavailable_reason;
    EXPECT_GE(m_catalog.app_vec.at(7).install_spec.url_vec.size(),
              2u);
    EXPECT_EQ(m_catalog.app_vec.at(7).install_spec.sha256_hex.size(),
              64u);
    EXPECT_EQ(m_catalog.app_vec.at(7).install_spec.n_archive_bytes,
              7367658u);
    EXPECT_NE(m_catalog.app_vec.at(7).install_spec.install_directory.find("\\apps\\tesla"),
              std::string::npos);

    /* we cell (OpenGL): Fullscreen and VSync unticked (it would wait for the monitor and not for the headset), Run pressed, a recipe which is
     * valid, and an archive to download.
     */
    EXPECT_EQ(m_catalog.app_vec.at(8).id,
              "we_cell");
    EXPECT_EQ(m_catalog.app_vec.at(8).name,
              "we cell by Kewlers (2004)");
    EXPECT_EQ(m_catalog.app_vec.at(8).launch_button_text,
              "Run");
    EXPECT_EQ(m_catalog.app_vec.at(8).untick_checkbox_text_vec,
              (std::vector<std::string>{"Fullscreen", "VSync"}) );
    EXPECT_EQ(m_catalog.app_vec.at(8).unavailable_reason.find("recipe"),
              std::string::npos) << m_catalog.app_vec.at(8).unavailable_reason;
    EXPECT_GE(m_catalog.app_vec.at(8).install_spec.url_vec.size(),
              2u);
    EXPECT_EQ(m_catalog.app_vec.at(8).install_spec.sha256_hex.size(),
              64u);
    EXPECT_EQ(m_catalog.app_vec.at(8).install_spec.n_archive_bytes,
              5760323u);
    EXPECT_NE(m_catalog.app_vec.at(8).install_spec.install_directory.find("\\apps\\we_cell"),
              std::string::npos);
}

TEST_F(CatalogLoaderTest, AnApplicationTakesTheAmountOfItsOverlayFromTheRecipe)
{
    ASSERT_TRUE(VRPlayer::AppCatalog::CatalogLoader::parse("{\"catalog_version\": 0, \"apps\": [{\"id\": \"fr08\", \"recipe\": \"fr08_overlay.json\", \"executable\": \"" +
                                                           get_json_path(Tests::Fixtures::get_test_executable_path() ) + "\"}]}",
                                                           get_directory(Tests::DataFixtures::get_recipe_example_filename() ),
                                                           &m_catalog,
                                                           &m_error) ) << m_error;
    ASSERT_EQ  (m_catalog.app_vec.size(),
                1u);

    EXPECT_TRUE (m_catalog.app_vec.at(0).unavailable_reason.empty() ) << m_catalog.app_vec.at(0).unavailable_reason;
    EXPECT_FLOAT_EQ(m_catalog.app_vec.at(0).overlay_parallax,
                    0.04f);
}

/* The text of a catalog of one application which is downloaded: the executable, and the download. */
static std::string get_download_text(const std::string& in_executable,
                                     const std::string& in_download)
{
    return "{\"catalog_version\": 0, \"apps\": [{\"id\": \"fr08\", \"recipe\": \"" +
           get_json_path(Tests::DataFixtures::get_recipe_example_filename() ) + "\", \"executable\": \"" + in_executable +
           "\", \"download\": " + in_download + "}]}";
}

static const std::string GOOD_DOWNLOAD = "{\"urls\": [\"https://a.example/x.zip\", \"https://b.example/x.zip\"], "
                                         "\"sha256\": \"ABCDEF0123456789abcdef0123456789ABCDEF0123456789abcdef0123456789\", "
                                         "\"size\": 1000, \"unpacked_size\": 5000, \"page\": \"https://p.example/x\"}";

TEST_F(CatalogLoaderTest, AnApplicationWhichIsNotThereIsDownloadedWhenTheCatalogSaysWhereFrom)
{
    const Tests::TempDirectory directory;

    ASSERT_TRUE(VRPlayer::AppCatalog::CatalogLoader::parse(get_download_text("fr08/fr08v101.exe",
                                                                             GOOD_DOWNLOAD),
                                                     directory.get_path(),
                                                    &m_catalog,
                                                    &m_error) ) << m_error;
    ASSERT_EQ  (m_catalog.app_vec.size(),
                1u);

    const VRPlayer::AppCatalog::AppEntry& app = m_catalog.app_vec.at(0);

    EXPECT_TRUE(app.is_download_needed);
    EXPECT_TRUE(app.unavailable_reason.empty() ) << app.unavailable_reason;

    EXPECT_EQ(app.install_spec.install_directory,
              directory.get_path() + "\\fr08");
    EXPECT_EQ(app.install_spec.url_vec.size(),
              2u);
    EXPECT_EQ(app.install_spec.sha256_hex,
              "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789");
    EXPECT_EQ(app.install_spec.n_archive_bytes,
              1000u);
    EXPECT_EQ(app.install_spec.n_unpacked_bytes_max,
              5000u);
    EXPECT_EQ(app.install_spec.page_url,
              "https://p.example/x");
    EXPECT_EQ(app.executable_path,
              directory.get_path() + "\\fr08\\fr08v101.exe");
}

TEST_F(CatalogLoaderTest, AnApplicationWhichIsThereIsNotDownloaded)
{
    const Tests::TempDirectory directory;
    std::string                error;

    ASSERT_TRUE(Utils::Files::DirectoryOperations::create_directories(directory.get_path() + "\\fr08",
                                                                      &error) ) << error;

    {
        std::ofstream file(directory.get_path() + "\\fr08\\fr08v101.exe");

        file << "program";
    }

    ASSERT_TRUE(VRPlayer::AppCatalog::CatalogLoader::parse(get_download_text("fr08/fr08v101.exe",
                                                                             GOOD_DOWNLOAD),
                                                     directory.get_path(),
                                                    &m_catalog,
                                                    &m_error) ) << m_error;
    ASSERT_EQ  (m_catalog.app_vec.size(),
                1u);

    EXPECT_FALSE(m_catalog.app_vec.at(0).is_download_needed);
    EXPECT_TRUE (m_catalog.app_vec.at(0).unavailable_reason.empty() );
}

TEST_F(CatalogLoaderTest, WhatIsNotRightInADownloadIsRefusedWithItsPlace)
{
    struct Case
    {
        std::string download;
        std::string executable;
        std::string expected;
    };

    const std::string good_download_text = GOOD_DOWNLOAD;

    const Case case_array[] =
    {
        {"{\"urls\": [\"http://a.example/x.zip\"], " + good_download_text.substr(good_download_text.find("\"sha256\"") ), "fr08/a.exe", "urls[0]: expected an address of https"},
        {"{\"urls\": [], " + good_download_text.substr(good_download_text.find("\"sha256\"") ), "fr08/a.exe", "urls: expected a list"},
        {"{\"urls\": [\"https://a.example/x.zip\"], \"sha256\": \"abc\", \"size\": 1, \"unpacked_size\": 1}", "fr08/a.exe", "sha256: expected 64 digits"},
        {"{\"urls\": [\"https://a.example/x.zip\"], \"sha256\": \"" + std::string(64, 'a') + "\", \"unpacked_size\": 1}", "fr08/a.exe", "size: expected a whole number"},
        {"{\"urls\": [\"https://a.example/x.zip\"], \"sha256\": \"" + std::string(64, 'a') + "\", \"size\": 0, \"unpacked_size\": 1}", "fr08/a.exe", "size: expected a whole number"},
        {"{\"urls\": [\"https://a.example/x.zip\"], \"sha256\": \"" + std::string(64, 'a') + "\", \"size\": 1}", "fr08/a.exe", "unpacked_size: expected a whole number"},
        {"{\"urls\": [\"https://a.example/x.zip\"], \"sha256\": \"" + std::string(64, 'a') + "\", \"size\": 1, \"unpacked_size\": 1, \"mirror\": 1}", "fr08/a.exe", "unknown field \"mirror\""},
        {good_download_text, "other/a.exe", ".executable: has to be in"},
        {"[]", "fr08/a.exe", "expected an object"}
    };

    for (const Case& test_case : case_array)
    {
        EXPECT_FALSE(VRPlayer::AppCatalog::CatalogLoader::parse(get_download_text(test_case.executable,
                                                                                  test_case.download),
                                                          "C:\\apps",
                                                         &m_catalog,
                                                         &m_error) ) << test_case.expected;
        EXPECT_NE   (m_error.find(test_case.expected),
                     std::string::npos) << m_error << " (expected: " << test_case.expected << ")";
    }
}

TEST_F(CatalogLoaderTest, TheApplicationsAreListedByNameWhateverTheOrderOfTheFileAndTheCaseOfTheLettersAre)
{
    const std::string executable = get_json_path(Tests::Fixtures::get_test_executable_path() );
    const std::string common     = "\"recipe\": \"fr08_example.json\", \"executable\": \"" + executable + "\"";

    /* In the file: Cherry, banana, apple, and a second banana which only its id tells from the first. */
    ASSERT_TRUE(parse("{\"catalog_version\": 0, \"apps\": ["
                      "{\"id\": \"a_app\", \"title\": \"Cherry\", " + common + "},"
                      "{\"id\": \"c_app\", \"title\": \"banana\", " + common + "},"
                      "{\"id\": \"b_app\", \"title\": \"Apple\", "  + common + "},"
                      "{\"id\": \"b_other\", \"title\": \"Banana\", " + common + "}]}") ) << m_error;
    ASSERT_EQ(m_catalog.app_vec.size(),
              4u);

    EXPECT_EQ(m_catalog.app_vec.at(0).id,
              "b_app");
    EXPECT_EQ(m_catalog.app_vec.at(1).id,
              "b_other");
    EXPECT_EQ(m_catalog.app_vec.at(2).id,
              "c_app");
    EXPECT_EQ(m_catalog.app_vec.at(3).id,
              "a_app");
}

TEST_F(CatalogLoaderTest, TheCatalogCanGiveTheShapeOfThePictureOfAnApplication)
{
    ASSERT_TRUE(parse(get_text(", \"eye_aspect\": {\"width\": 4, \"height\": 3}") ) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).eye_aspect.width,
              4u);
    EXPECT_EQ(m_catalog.app_vec.at(0).eye_aspect.height,
              3u);

    ASSERT_TRUE(parse(get_text("") ) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).eye_aspect.width,
              0u);
}

TEST_F(CatalogLoaderTest, AShapeThatLacksARatioOrHasAWrongOneIsRefused)
{
    for (const char* value_ptr : {"4",
                                  "{}",
                                  "{\"width\": 4}",
                                  "{\"width\": 0, \"height\": 3}",
                                  "{\"width\": 4, \"height\": 1.5}",
                                  "{\"width\": 4, \"height\": 300}",
                                  "{\"width\": 4, \"height\": 3, \"depth\": 1}"})
    {
        EXPECT_FALSE(parse(get_text(std::string(", \"eye_aspect\": ") + value_ptr) ) ) << value_ptr;
        EXPECT_NE   (m_error.find("eye_aspect"),
                     std::string::npos) << m_error;
    }
}

TEST_F(CatalogLoaderTest, TheCatalogCanSayThatTheCameraOfAnApplicationMovesAbruptly)
{
    ASSERT_TRUE(parse(get_text(", \"has_intense_motion\": true") ) ) << m_error;
    EXPECT_TRUE(m_catalog.app_vec.at(0).has_intense_motion);

    ASSERT_TRUE (parse(get_text(", \"has_intense_motion\": false") ) ) << m_error;
    EXPECT_FALSE(m_catalog.app_vec.at(0).has_intense_motion);

    ASSERT_TRUE (parse(get_text("") ) ) << m_error;
    EXPECT_FALSE(m_catalog.app_vec.at(0).has_intense_motion);

    for (const char* value_ptr : {"1",
                                  "\"true\"",
                                  "null"})
    {
        EXPECT_FALSE(parse(get_text(std::string(", \"has_intense_motion\": ") + value_ptr) ) ) << value_ptr;
        EXPECT_NE   (m_error.find("has_intense_motion"),
                     std::string::npos) << m_error;
    }
}

TEST_F(CatalogLoaderTest, TheCatalogCanSayWhenAnApplicationThatHangsIsEnded)
{
    ASSERT_TRUE(parse(get_text(", \"terminate_when_stalled\": {\"after_seconds\": 300, \"no_frames_seconds\": 5}") ) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).stall_termination.after_n_seconds,
              300u);
    EXPECT_EQ(m_catalog.app_vec.at(0).stall_termination.no_frames_n_seconds,
              5u);

    ASSERT_TRUE(parse(get_text("") ) ) << m_error;

    EXPECT_EQ(m_catalog.app_vec.at(0).stall_termination.after_n_seconds,
              0u);
}

TEST_F(CatalogLoaderTest, ATerminationThatLacksATimeOrHasAWrongOneIsRefused)
{
    for (const char* value_ptr : {"5",
                                  "{}",
                                  "{\"after_seconds\": 300}",
                                  "{\"no_frames_seconds\": 5}",
                                  "{\"after_seconds\": 0, \"no_frames_seconds\": 5}",
                                  "{\"after_seconds\": 300, \"no_frames_seconds\": 1.5}",
                                  "{\"after_seconds\": 300, \"no_frames_seconds\": 90000}",
                                  "{\"after_seconds\": 300, \"no_frames_seconds\": 5, \"frames\": 1}"})
    {
        EXPECT_FALSE(parse(get_text(std::string(", \"terminate_when_stalled\": ") + value_ptr) ) ) << value_ptr;
        EXPECT_NE   (m_error.find("terminate_when_stalled"),
                     std::string::npos) << m_error;
    }
}

/* The text of a catalog of one application, with a recipe that lists the dependencies, and of the packages that are given. */
static std::string get_dependency_text(const std::string& in_recipe_path,
                                       const std::string& in_packages)
{
    return "{\"catalog_version\": 0, \"dependency_packages\": "                         +
           in_packages                                                                  +
           ", \"apps\": [{\"id\": \"app\", \"recipe\": \""                              +
           get_json_path(in_recipe_path)                                                +
           "\", \"executable\": \""                                                     +
           get_json_path(Tests::Fixtures::get_test_executable_path() )                  +
           "\"}]}";
}

/* The text of a package with one.dll and two.dll, and the fields the test adds to it. */
static std::string get_package_text(const std::string& in_extra_fields = std::string() )
{
    const std::string hash_hex(64,
                               'a');

    return "{\"files\": [{\"name\": \"one.dll\", \"in_package\": \"FL_one\", \"sha256\": \"" +
           hash_hex                                                                          +
           "\"}, {\"name\": \"two.dll\", \"in_package\": \"FL_two\", \"sha256\": \""         +
           hash_hex                                                                          +
           "\"}], \"urls\": [\"https://a.b/setup.exe\"], \"size\": 10, \"sha256\": \""       +
           hash_hex                                                                          +
           "\", \"notice\": [\"one\", \"two\"], \"instructions\": [\"by hand\"]"             +
           in_extra_fields                                                                   +
           "}";
}

TEST_F(CatalogLoaderTest, ADependencyOfTheRecipeBringsItsPackageWithOnlyTheFilesItNeeds)
{
    const Tests::TempDirectory temp_directory;
    const std::string          recipe_path    = temp_directory.get_path() + "\\recipe.json";

    std::ofstream(recipe_path) << "{\"recipe_version\": 0, \"key_scheme_version\": 1, \"dependencies\": [\"two.dll\"], \"rules\": []}";

    ASSERT_TRUE(parse(get_dependency_text(recipe_path,
                                          "[" + get_package_text() + "]") ) ) << m_error;

    const auto& app = m_catalog.app_vec.at(0);

    EXPECT_TRUE(app.unavailable_reason.empty() ) << app.unavailable_reason;
    ASSERT_EQ  (app.dependency_package_vec.size(),
                1u);
    ASSERT_EQ  (app.dependency_package_vec.at(0).file_vec.size(),
                1u);
    EXPECT_EQ  (app.dependency_package_vec.at(0).file_vec.at(0).name_in_package,
                "FL_two");
    EXPECT_EQ  (app.dependency_package_vec.at(0).notice,
                "one\ntwo");

    /* No package has the file: the application cannot be started, and says why. */
    ASSERT_TRUE(parse(get_dependency_text(recipe_path,
                                          "[]") ) ) << m_error;
    EXPECT_NE  (m_catalog.app_vec.at(0).unavailable_reason.find("two.dll"),
                std::string::npos) << m_catalog.app_vec.at(0).unavailable_reason;
}

TEST_F(CatalogLoaderTest, ARecipeWithoutDependenciesHasNothingToDoWithThePackages)
{
    ASSERT_TRUE(parse(get_dependency_text(Tests::DataFixtures::get_recipe_example_filename(),
                                          "[" + get_package_text() + "]") ) ) << m_error;

    EXPECT_TRUE(m_catalog.app_vec.at(0).dependency_package_vec.empty() );
    EXPECT_TRUE(m_catalog.app_vec.at(0).unavailable_reason.empty    () ) << m_catalog.app_vec.at(0).unavailable_reason;
}

TEST_F(CatalogLoaderTest, APackageThatIsNotCompleteMakesTheCatalogUnreadable)
{
    const std::string recipe_path = Tests::DataFixtures::get_recipe_example_filename();

    EXPECT_FALSE(parse(get_dependency_text(recipe_path,
                                           "[" + get_package_text(", \"other\": 1") + "]") ) );
    EXPECT_NE   (m_error.find("other"),
                 std::string::npos) << m_error;
    EXPECT_FALSE(parse(get_dependency_text(recipe_path,
                                           "[" + get_package_text(", \"page\": \"http://a.b\"") + "]") ) );
    EXPECT_NE   (m_error.find(".page"),
                 std::string::npos) << m_error;
    EXPECT_FALSE(parse(get_dependency_text(recipe_path,
                                           "[{\"urls\": [\"https://a.b/c\"]}]") ) );

    {
        std::string  package_text = get_package_text();
        const size_t n_name       = package_text.find("one.dll");

        package_text.replace(n_name,
                             7,
                             "../one.dll");

        EXPECT_FALSE(parse(get_dependency_text(recipe_path,
                                               "[" + package_text + "]") ) );
        EXPECT_NE   (m_error.find("without a directory"),
                     std::string::npos) << m_error;
    }
}
