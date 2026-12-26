/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for RecipeLoader: a valid recipe loads as written, and each kind of invalid recipe is refused with a message that says
 * where.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/recipe_loader.h"
#include "interception/core/D3D7Utils/constants.h"
#include "interception/hooks/D3D8/types.h"
#include "data_fixtures.h"

class RecipeLoaderTest : public ::testing::Test
{
protected:
    /* Builds a valid recipe around the given top-level fields and rules. */
    static std::string get_recipe_text(const std::string& in_top_part,
                                       const std::string& in_rule_part)
    {
        return "{\"recipe_version\": 0, \"key_scheme_version\": 1," + in_top_part + "\"rules\": [" + in_rule_part + "]}";
    }

    /* A recipe with a vertex shader and two pixel shaders, the second of which has the flat depth and the conditions. */
    static std::string get_shader_edits_text(const std::string& in_camera_matrix,
                                             const std::string& in_flat_depth,
                                             const std::string& in_same_picture_when)
    {
        const std::string edits   = "\"edits\": [{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"00000001\"], \"note\": \"n\"}]";
        const std::string section = "\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255}," +
                                    std::string("\"pixel_eye_shift\": {\"binding\": \"ps_float_constant\", \"register\": 100}, \"pixel_shaders\": [")           +
                                    "{\"hash\": \"0x00000000000000a1\", \"drawn\": \"once\"},"                                                                  +
                                    "{\"hash\": \"0x00000000000000a2\", \"drawn\": \"each_eye\", \"flat_depth\": "                                              +
                                    in_flat_depth                                                                                                               +
                                    ", \"same_picture_when\": "                                                                                                 +
                                    in_same_picture_when                                                                                                        +
                                    ", "                                                                                                                        +
                                    edits                                                                                                                       +
                                    "}], \"shaders\": [{\"hash\": \"0x0123456789abcdef\", \"shift\": \"always\", \"camera_matrix\": "                           +
                                    in_camera_matrix                                                                                                            +
                                    ", "                                                                                                                        +
                                    edits                                                                                                                       +
                                    "}]},";

        return get_recipe_text(section,
                               "");
    }

    static std::string get_rule_text(const std::string& in_call,
                                     const std::string& in_when,
                                     const std::string& in_action)
    {
        return "{\"call\": " + in_call + ", \"when\": " + in_when + ", \"action\": " + in_action + "}";
    }

    static std::string get_matrix_text(const std::string& in_translation_x)
    {
        return "[1,0,0,0, 0,1,0,0, 0,0,1,0, " + in_translation_x + ",0,0,1]";
    }

    static std::string get_action_text(const std::string& in_type_and_order)
    {
        return "{" + in_type_and_order + ", \"left\": " + get_matrix_text("0.5") + ", \"right\": " + get_matrix_text("-0.5") + "}";
    }

    /* Expects the recipe to be refused with a message containing the text. */
    void expect_refused(const std::string& in_text,
                        const std::string& in_message_part)
    {
        Analysis::Recipe::Recipe recipe;
        std::string              error;

        EXPECT_FALSE(Analysis::Recipe::RecipeLoader::parse(in_text,
                                                           &recipe,
                                                           &error) ) << in_text;
        EXPECT_NE   (error.find(in_message_part),
                     std::string::npos) << in_message_part << " not in: " << error;
    }

    const std::string m_good_action = get_action_text("\"type\": \"multiply\", \"order\": \"post\"");
    const std::string m_good_call   = "\"IDirect3DDevice8::SetTransform\"";
};

TEST_F(RecipeLoaderTest, TheExampleFileIsRead)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::load(Tests::DataFixtures::get_recipe_example_filename(),
                                                        &recipe,
                                                        &error) ) << error;

    EXPECT_EQ(recipe.version,
              0u);
    EXPECT_EQ(recipe.key_scheme_version,
              1u);
    EXPECT_EQ(recipe.target_name,
              "fr08");
    EXPECT_FALSE(recipe.target_description.empty() );
    EXPECT_EQ(recipe.unknown_frame_policy,
              Analysis::Recipe::UnknownFramePolicy::MONO);
    ASSERT_EQ(recipe.known_shape_key_vec.size(),
              1u);
    EXPECT_EQ(recipe.known_shape_key_vec.at(0),
              0x0123456789abcdefull);

    EXPECT_EQ  (recipe.unaffected.pass_key_vec,
                (std::vector<uint64_t>{0x1111111111111111ull}) );
    EXPECT_EQ  (recipe.unaffected.draw_key_vec,
                (std::vector<uint64_t>{0x2222222222222222ull}) );
    EXPECT_EQ  (recipe.affected.draw_key_vec,
                (std::vector<uint64_t>{0x3333333333333333ull}) );
    EXPECT_TRUE(recipe.affected.pass_key_vec.empty() );

    ASSERT_EQ(recipe.rule_vec.size(),
              3u);

    const auto& offset_rule = recipe.rule_vec.at(2);

    EXPECT_EQ(offset_rule.action_kind,
              Analysis::Recipe::ActionKind::EYE_OFFSET);
    EXPECT_EQ(offset_rule.offset_axis,
              Analysis::Recipe::Axis::Y);
    EXPECT_EQ(offset_rule.multiply_order,
              Analysis::Recipe::MultiplyOrder::PRE);

    const auto& view_rule = recipe.rule_vec.at(0);

    EXPECT_EQ(view_rule.name,
              "scene view");
    EXPECT_EQ(view_rule.function,
              APIInterceptor::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_SETTRANSFORM);
    EXPECT_EQ(view_rule.action_kind,
              Analysis::Recipe::ActionKind::MULTIPLY);
    EXPECT_EQ(view_rule.multiply_order,
              Analysis::Recipe::MultiplyOrder::POST);
    EXPECT_EQ(view_rule.matrix_kind,
              Analysis::Recipe::MatrixKind::ANY);
    EXPECT_EQ(view_rule.matrix_argument_index,
              2u);
    ASSERT_EQ(view_rule.argument_condition_vec.size(),
              1u);
    EXPECT_EQ(view_rule.argument_condition_vec.at(0).argument_index,
              1u);
    EXPECT_EQ(view_rule.argument_condition_vec.at(0).value,
              static_cast<uint32_t>(Interception::Hooks::D3D8::D3DTS_VIEW) );
    ASSERT_EQ(view_rule.pass_key_vec.size(),
              1u);
    EXPECT_EQ(view_rule.pass_key_vec.at(0),
              0xb5eee7f8dc36efb0ull);
    EXPECT_TRUE(view_rule.shape_key_vec.empty() );
    EXPECT_FLOAT_EQ(view_rule.left_matrix_fp32vec16.at(12),
                    0.032f);
    EXPECT_FLOAT_EQ(view_rule.right_matrix_fp32vec16.at(12),
                    -0.032f);

    const auto& projection_rule = recipe.rule_vec.at(1);

    EXPECT_EQ(projection_rule.action_kind,
              Analysis::Recipe::ActionKind::REPLACE);
    EXPECT_EQ(projection_rule.matrix_kind,
              Analysis::Recipe::MatrixKind::PERSPECTIVE);
    ASSERT_EQ(projection_rule.argument_condition_vec.size(),
              1u);
    EXPECT_EQ(projection_rule.argument_condition_vec.at(0).value,
              static_cast<uint32_t>(Interception::Hooks::D3D8::D3DTS_PROJECTION) );
    EXPECT_TRUE(projection_rule.pass_key_vec.empty() );
}

TEST_F(RecipeLoaderTest, AFileThatIsNotThereIsReported)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    EXPECT_FALSE(Analysis::Recipe::RecipeLoader::load("this_recipe_does_not_exist.json",
                                                      &recipe,
                                                      &error) );
    EXPECT_NE   (error.find("Cannot open"),
                 std::string::npos);
}

TEST_F(RecipeLoaderTest, ARecipeWithNoRulesIsRead)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_TRUE(recipe.rule_vec.empty() );
    EXPECT_TRUE(recipe.known_shape_key_vec.empty() );
    EXPECT_EQ  (recipe.unknown_frame_policy,
                Analysis::Recipe::UnknownFramePolicy::MONO);
}

TEST_F(RecipeLoaderTest, TheOptionalPartsOfARuleCanBeLeftOut)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       "{\"call\": " + m_good_call + ", \"action\": " + m_good_action + "}"),
                                                           &recipe,
                                                           &error) ) << error;

    ASSERT_EQ(recipe.rule_vec.size(),
              1u);
    EXPECT_TRUE(recipe.rule_vec.at(0).name.empty() );
    EXPECT_TRUE(recipe.rule_vec.at(0).argument_condition_vec.empty() );
    EXPECT_EQ  (recipe.rule_vec.at(0).matrix_kind,
                Analysis::Recipe::MatrixKind::ANY);
}

TEST_F(RecipeLoaderTest, ARuleCanBeAboutTheTransformsOfDirect3D7)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       get_rule_text("\"IDirect3DDevice7::SetTransform\"",
                                                                                     "{\"state\": \"D3DTRANSFORMSTATE_VIEW\"}",
                                                                                     m_good_action) ),
                                                           &recipe,
                                                           &error) ) << error;

    ASSERT_EQ(recipe.rule_vec.size(),
              1u);
    EXPECT_EQ(recipe.rule_vec.at(0).function,
              APIInterceptor::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_SETTRANSFORM);
    EXPECT_EQ(recipe.rule_vec.at(0).matrix_argument_index,
              2u);
    ASSERT_EQ(recipe.rule_vec.at(0).argument_condition_vec.size(),
              1u);
    EXPECT_EQ(recipe.rule_vec.at(0).argument_condition_vec.at(0).argument_index,
              1u);
    EXPECT_EQ(recipe.rule_vec.at(0).argument_condition_vec.at(0).value,
              static_cast<uint32_t>(Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_VIEW) );
}

TEST_F(RecipeLoaderTest, TheNamesOfTheTransformsAreThoseOfTheAPIOfTheFunction)
{
    expect_refused(get_recipe_text("",
                                   get_rule_text("\"IDirect3DDevice7::SetTransform\"",
                                                 "{\"state\": \"D3DTS_VIEW\"}",
                                                 m_good_action) ),
                   "rules[0].when.state: \"D3DTS_VIEW\" is not a transform state");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{\"state\": \"D3DTRANSFORMSTATE_VIEW\"}",
                                                 m_good_action) ),
                   "rules[0].when.state: \"D3DTRANSFORMSTATE_VIEW\" is not a transform state");
}

TEST_F(RecipeLoaderTest, ThePolicyForCarriedTexturesIsRead)
{
    const std::pair<const char*, Analysis::Recipe::CarriedTexturePolicy> case_array[] =
    {
        {"",                                   Analysis::Recipe::CarriedTexturePolicy::FAIL},
        {"\"on_carried_texture\": \"fail\",", Analysis::Recipe::CarriedTexturePolicy::FAIL},
        {"\"on_carried_texture\": \"mono\",", Analysis::Recipe::CarriedTexturePolicy::MONO}
    };

    for (const auto& policy_case : case_array)
    {
        std::string              error;
        Analysis::Recipe::Recipe recipe;

        ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text(policy_case.first,
                                                                          ""),
                                                         &recipe,
                                                         &error) ) << error;
        EXPECT_EQ  (recipe.carried_texture_policy,
                    policy_case.second);
    }

    for (const char* bad_text_ptr : {"\"on_carried_texture\": \"skip\",", "\"on_carried_texture\": 1,"})
    {
        expect_refused(get_recipe_text(bad_text_ptr,
                                       ""),
                       "on_carried_texture: expected \"fail\" or \"mono\"");
    }

    /* The frames that need the copies are played once, so a list of them is left over from another setting. */
    expect_refused(get_recipe_text("\"on_carried_texture\": \"mono\", \"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"per_eye_textures\": [{\"description_key\": \"0x14779f78666e20cb\", \"ordinal\": 0}]},",
                                   ""),
                   "baked.per_eye_textures must be empty");
}

TEST_F(RecipeLoaderTest, TheKindOfTheLiveAnalysisIsRead)
{
    const char* const shader_edits_text_ptr = "\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255}, \"shaders\": [{\"hash\": \"0x0000000000000001\", \"shift\": \"always\", \"edits\": [{\"op\": \"insert\", \"at_word\": 1, \"words\": [\"00000000\"], \"note\": \"nop\"}]}]},";

    const std::pair<std::string, Analysis::Recipe::LiveAnalysisKind> case_array[] =
    {
        {shader_edits_text_ptr,                                                     Analysis::Recipe::LiveAnalysisKind::CALLS},
        {std::string("\"live_analysis\": \"calls\",")   + shader_edits_text_ptr, Analysis::Recipe::LiveAnalysisKind::CALLS},
        {std::string("\"live_analysis\": \"shaders\",") + shader_edits_text_ptr, Analysis::Recipe::LiveAnalysisKind::SHADERS}
    };

    for (const auto& kind_case : case_array)
    {
        std::string              error;
        Analysis::Recipe::Recipe recipe;

        ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text(kind_case.first.c_str(),
                                                                          ""),
                                                         &recipe,
                                                         &error) ) << error;
        EXPECT_EQ  (recipe.live_analysis_kind,
                    kind_case.second);
    }

    expect_refused(get_recipe_text("\"live_analysis\": \"guess\",",
                                   ""),
                   "live_analysis: expected \"calls\" or \"shaders\"");
    expect_refused(get_recipe_text("\"live_analysis\": \"shaders\",",
                                   ""),
                   "needs the shader_edits section");
}

TEST_F(RecipeLoaderTest, EveryPolicyForUnknownFramesIsRead)
{
    const struct
    {
        const char*                          text_ptr;
        Analysis::Recipe::UnknownFramePolicy policy;
    } case_array[] =
    {
        {"mono", Analysis::Recipe::UnknownFramePolicy::MONO},
        {"skip", Analysis::Recipe::UnknownFramePolicy::SKIP},
        {"fail", Analysis::Recipe::UnknownFramePolicy::FAIL}
    };

    for (const auto& policy_case : case_array)
    {
        Analysis::Recipe::Recipe recipe;
        std::string              error;

        ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text(std::string("\"on_unknown_frame\": \"") + policy_case.text_ptr + "\",",
                                                                           ""),
                                                               &recipe,
                                                               &error) ) << error;
        EXPECT_EQ  (recipe.unknown_frame_policy,
                    policy_case.policy);
    }
}

TEST_F(RecipeLoaderTest, ATextThatIsNotJsonIsRefused)
{
    expect_refused("{\"recipe_version\": 0,}",
                   "Not valid JSON");
    expect_refused("",
                   "Not valid JSON");
}

TEST_F(RecipeLoaderTest, ARecipeThatIsNotAnObjectIsRefused)
{
    expect_refused("[]",
                   "must be a JSON object");
}

TEST_F(RecipeLoaderTest, TheVersionsMustBeThoseOfThisBuild)
{
    expect_refused("{\"recipe_version\": 1, \"key_scheme_version\": 1, \"rules\": []}",
                   "recipe_version: this version reads recipes of version 0, not 1");
    expect_refused("{\"key_scheme_version\": 1, \"rules\": []}",
                   "recipe_version is missing");
    expect_refused("{\"recipe_version\": 0, \"key_scheme_version\": 2, \"rules\": []}",
                   "key_scheme_version: the keys of version 2");
    expect_refused("{\"recipe_version\": 0, \"rules\": []}",
                   "key_scheme_version is missing");
    expect_refused("{\"recipe_version\": \"0\", \"key_scheme_version\": 1, \"rules\": []}",
                   "recipe_version: expected a whole number");
    expect_refused("{\"recipe_version\": 0.5, \"key_scheme_version\": 1, \"rules\": []}",
                   "recipe_version: expected a whole number");
    expect_refused("{\"recipe_version\": -1, \"key_scheme_version\": 1, \"rules\": []}",
                   "recipe_version: expected a whole number");
}

TEST_F(RecipeLoaderTest, FieldsThatAreNotKnownAreRefused)
{
    expect_refused(get_recipe_text("\"extra\": 1,",
                                   ""),
                   "unknown field \"extra\"");
    expect_refused(get_recipe_text("\"target\": {\"nme\": \"x\"},",
                                   ""),
                   "target: unknown field \"nme\"");
    expect_refused(get_recipe_text("",
                                   "{\"call\": " + m_good_call + ", \"action\": " + m_good_action + ", \"colour\": 1}"),
                   "rules[0]: unknown field \"colour\"");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{\"stat\": \"D3DTS_VIEW\"}",
                                                 m_good_action) ),
                   "rules[0].when: unknown field \"stat\"");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 "{\"type\": \"replace\", \"left\": " + get_matrix_text("0") + ", \"right\": " +
                                                 get_matrix_text("0") + ", \"scale\": 2}") ),
                   "rules[0].action: unknown field \"scale\"");
}

TEST_F(RecipeLoaderTest, TheTargetMustBeText)
{
    expect_refused(get_recipe_text("\"target\": 5,",
                                   ""),
                   "target: expected an object");
    expect_refused(get_recipe_text("\"target\": {\"name\": 5},",
                                   ""),
                   "target.name: expected a string");
    expect_refused(get_recipe_text("\"target\": {\"description\": []},",
                                   ""),
                   "target.description: expected a string");
}

TEST_F(RecipeLoaderTest, ThePolicyForUnknownFramesMustBeOneOfThree)
{
    expect_refused(get_recipe_text("\"on_unknown_frame\": \"ignore\",",
                                   ""),
                   "on_unknown_frame: expected \"mono\", \"skip\" or \"fail\", not \"ignore\"");
    expect_refused(get_recipe_text("\"on_unknown_frame\": 1,",
                                   ""),
                   "on_unknown_frame: expected");
}

TEST_F(RecipeLoaderTest, KeysMustBeSixteenHexDigitsAfter0x)
{
    const char* bad_key_ptr_array[] =
    {
        "\"0123456789abcdef\"",
        "\"0x123\"",
        "\"0x0123456789abcdeg\"",
        "\"0x0123456789abcdef0\"",
        "12",
        "\"\""
    };

    for (const auto& bad_key_ptr : bad_key_ptr_array)
    {
        expect_refused(get_recipe_text(std::string("\"known_shape_keys\": [") + bad_key_ptr + "],",
                                       ""),
                       "known_shape_keys[0]: expected a key");
    }

    expect_refused(get_recipe_text("\"known_shape_keys\": \"0x0123456789abcdef\",",
                                   ""),
                   "known_shape_keys: expected an array of keys");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{\"pass_keys\": [\"0x0123456789abcdef\", \"x\"]}",
                                                 m_good_action) ),
                   "rules[0].when.pass_keys[1]: expected a key");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{\"shape_keys\": [7]}",
                                                 m_good_action) ),
                   "rules[0].when.shape_keys[0]: expected a key");
}

TEST_F(RecipeLoaderTest, KeysInCapitalLettersAreRead)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"known_shape_keys\": [\"0xFEDCBA9876543210\"],",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;
    EXPECT_EQ  (recipe.known_shape_key_vec.at(0),
                0xfedcba9876543210ull);
}

TEST_F(RecipeLoaderTest, RulesMustBeAnArrayOfObjects)
{
    expect_refused("{\"recipe_version\": 0, \"key_scheme_version\": 1}",
                   "rules is missing");
    expect_refused("{\"recipe_version\": 0, \"key_scheme_version\": 1, \"rules\": {}}",
                   "rules: expected an array");
    expect_refused(get_recipe_text("",
                                   "5"),
                   "rules[0]: expected an object");
    expect_refused(get_recipe_text("",
                                   "{\"call\": " + m_good_call + ", \"action\": " + m_good_action + "}, 3"),
                   "rules[1]: expected an object");
}

TEST_F(RecipeLoaderTest, ACallMustBeOneThatARuleCanBeAbout)
{
    expect_refused(get_recipe_text("",
                                   "{\"action\": " + m_good_action + "}"),
                   "rules[0].call: expected the name of a function");
    expect_refused(get_recipe_text("",
                                   get_rule_text("\"IDirect3DDevice8::Present\"",
                                                 "{}",
                                                 m_good_action) ),
                   "is not a function that a rule can be about");
    expect_refused(get_recipe_text("",
                                   get_rule_text("5",
                                                 "{}",
                                                 m_good_action) ),
                   "rules[0].call: expected the name of a function");
}

TEST_F(RecipeLoaderTest, ARuleNeedsAnAction)
{
    expect_refused(get_recipe_text("",
                                   "{\"call\": " + m_good_call + "}"),
                   "rules[0].action is missing");
}

TEST_F(RecipeLoaderTest, TheStateOfATransformIsANameOrANumber)
{
    const struct
    {
        const char* state_ptr;
        uint32_t    expected;
    } case_array[] =
    {
        {"\"D3DTS_VIEW\"",       Interception::Hooks::D3D8::D3DTS_VIEW},
        {"\"D3DTS_PROJECTION\"", Interception::Hooks::D3D8::D3DTS_PROJECTION},
        {"\"D3DTS_WORLD\"",      Interception::Hooks::D3D8::D3DTS_WORLD},
        {"\"D3DTS_WORLD3\"",     Interception::Hooks::D3D8::D3DTS_WORLD3},
        {"\"D3DTS_TEXTURE7\"",   Interception::Hooks::D3D8::D3DTS_TEXTURE7},
        {"2",                    Interception::Hooks::D3D8::D3DTS_VIEW},
        {"300",                  300}
    };

    for (const auto& state_case : case_array)
    {
        Analysis::Recipe::Recipe recipe;
        std::string              error;

        ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                           get_rule_text(m_good_call,
                                                                                         std::string("{\"state\": ") + state_case.state_ptr + "}",
                                                                                         m_good_action) ),
                                                               &recipe,
                                                               &error) ) << error;
        EXPECT_EQ  (recipe.rule_vec.at(0).argument_condition_vec.at(0).value,
                    state_case.expected);
    }

    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{\"state\": \"D3DTS_VIEWY\"}",
                                                 m_good_action) ),
                   "rules[0].when.state: \"D3DTS_VIEWY\" is not a transform state");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{\"state\": true}",
                                                 m_good_action) ),
                   "rules[0].when.state: expected a transform state");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{\"state\": -3}",
                                                 m_good_action) ),
                   "rules[0].when.state: expected a whole number");
}

TEST_F(RecipeLoaderTest, TheKindOfMatrixIsOneOfThree)
{
    const struct
    {
        const char*                  text_ptr;
        Analysis::Recipe::MatrixKind kind;
    } case_array[] =
    {
        {"any",          Analysis::Recipe::MatrixKind::ANY},
        {"orthographic", Analysis::Recipe::MatrixKind::ORTHOGRAPHIC},
        {"perspective",  Analysis::Recipe::MatrixKind::PERSPECTIVE}
    };

    for (const auto& kind_case : case_array)
    {
        Analysis::Recipe::Recipe recipe;
        std::string              error;

        ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                           get_rule_text(m_good_call,
                                                                                         std::string("{\"matrix\": \"") + kind_case.text_ptr + "\"}",
                                                                                         m_good_action) ),
                                                               &recipe,
                                                               &error) ) << error;
        EXPECT_EQ  (recipe.rule_vec.at(0).matrix_kind,
                    kind_case.kind);
    }

    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{\"matrix\": \"round\"}",
                                                 m_good_action) ),
                   "rules[0].when.matrix: expected");
}

TEST_F(RecipeLoaderTest, AMultiplyAndAnEyeOffsetNeedAnOrderAndAReplaceHasNone)
{
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 get_action_text("\"type\": \"multiply\"") ) ),
                   "rules[0].action.order is missing");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 get_action_text("\"type\": \"multiply\", \"order\": \"before\"") ) ),
                   "rules[0].action.order: expected \"post\" or \"pre\"");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 get_action_text("\"type\": \"replace\", \"order\": \"post\"") ) ),
                   "rules[0].action.order: replace has no order");

    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       get_rule_text(m_good_call,
                                                                                     "{}",
                                                                                     get_action_text("\"type\": \"multiply\", \"order\": \"pre\"") ) ),
                                                           &recipe,
                                                           &error) ) << error;
    EXPECT_EQ  (recipe.rule_vec.at(0).multiply_order,
                Analysis::Recipe::MultiplyOrder::PRE);
}

TEST_F(RecipeLoaderTest, TheTypeOfAnActionIsEyeOffsetMultiplyOrReplace)
{
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 get_action_text("\"order\": \"post\"") ) ),
                   "rules[0].action.type is missing");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 get_action_text("\"type\": \"add\"") ) ),
                   "rules[0].action.type: expected \"eye_convergence\", \"eye_offset\", \"multiply\" or \"replace\"");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 "5") ),
                   "rules[0].action: expected an object");
}

TEST_F(RecipeLoaderTest, MatricesNeedSixteenNumbersEach)
{
    const std::string identity     = get_matrix_text("0");
    const std::string no_left      = "{\"type\": \"replace\", \"right\": " + identity + "}";
    const std::string no_right     = "{\"type\": \"replace\", \"left\": " + identity + "}";
    const std::string short_left   = "{\"type\": \"replace\", \"left\": [1,2,3], \"right\": " + identity + "}";
    const std::string text_in_left = "{\"type\": \"replace\", \"left\": [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,\"x\",1], \"right\": " + identity + "}";
    const std::string huge_right   = "{\"type\": \"replace\", \"left\": " + identity + ", \"right\": [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,1e300,1]}";
    const std::string not_array    = "{\"type\": \"replace\", \"left\": 1, \"right\": " + identity + "}";

    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 no_left) ),
                   "rules[0].action.left is missing");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 no_right) ),
                   "rules[0].action.right is missing");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 short_left) ),
                   "rules[0].action.left: expected 16 numbers");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 text_in_left) ),
                   "rules[0].action.left[14]: expected a number");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 huge_right) ),
                   "rules[0].action.right[14]: expected a number that fits a float");
    expect_refused(get_recipe_text("",
                                   get_rule_text(m_good_call,
                                                 "{}",
                                                 not_array) ),
                   "rules[0].action.left: expected 16 numbers");
}

TEST_F(RecipeLoaderTest, TheNamesOfRulesAreUnique)
{
    const std::string rule_text = "{\"name\": \"a\", \"call\": " + m_good_call + ", \"action\": " + m_good_action + "}";

    expect_refused(get_recipe_text("",
                                   rule_text + "," + rule_text),
                   "rules[1].name: \"a\" is used by another rule");

    std::string              error;
    Analysis::Recipe::Recipe recipe;

    /* Unnamed rules do not clash. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       "{\"call\": " + m_good_call + ", \"action\": " + m_good_action + "}," +
                                                                       "{\"call\": " + m_good_call + ", \"action\": " + m_good_action + "}"),
                                                           &recipe,
                                                           &error) ) << error;
    EXPECT_EQ  (recipe.rule_vec.size(),
                2u);
}

TEST_F(RecipeLoaderTest, AFailedReadLeavesNothingBehind)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::load(Tests::DataFixtures::get_recipe_example_filename(),
                                                        &recipe,
                                                        &error) );

    EXPECT_FALSE(Analysis::Recipe::RecipeLoader::parse("{\"recipe_version\": 3}",
                                                       &recipe,
                                                       &error) );
    EXPECT_TRUE (recipe.rule_vec.empty() );
    EXPECT_TRUE (recipe.known_shape_key_vec.empty() );
}

TEST_F(RecipeLoaderTest, ATextWhichStartsWithAByteOrderMarkLoads)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    EXPECT_TRUE(Analysis::Recipe::RecipeLoader::parse(std::string("\xEF\xBB\xBF") + get_recipe_text("", ""),
                                                      &recipe,
                                                      &error) ) << error;
}

TEST_F(RecipeLoaderTest, AnEmptyListOfKnownShapesIsRefused)
{
    expect_refused(get_recipe_text("\"known_shape_keys\": [],", ""),
                   "known_shape_keys: the list is empty");
}

TEST_F(RecipeLoaderTest, WithoutSelectorsEveryDrawIsAffected)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("", ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE (recipe.affected.draw_key_vec.empty() );
    EXPECT_TRUE (recipe.affected.pass_key_vec.empty() );
    EXPECT_TRUE (recipe.unaffected.draw_key_vec.empty() );
    EXPECT_TRUE (recipe.unaffected.pass_key_vec.empty() );
}

TEST_F(RecipeLoaderTest, TheEyeSeparationIsNotAFieldOfARecipe)
{
    expect_refused(get_recipe_text("\"eye_separation\": 0.2,", ""),
                   "eye_separation");
}

TEST_F(RecipeLoaderTest, AnEyeOffsetNeedsAnAxisAndAnOrderAndTakesNoMatrices)
{
    const std::string call = "\"IDirect3DDevice8::SetTransform\"";
    const std::string when = "{\"state\": \"D3DTS_VIEW\"}";

    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("", get_rule_text(call, when, "{\"type\": \"eye_offset\", \"order\": \"post\", \"axis\": \"z\"}") ),
                                                      &recipe,
                                                      &error) ) << error;

    ASSERT_EQ(recipe.rule_vec.size(),
              1u);
    EXPECT_EQ(recipe.rule_vec.at(0).action_kind,
              Analysis::Recipe::ActionKind::EYE_OFFSET);
    EXPECT_EQ(recipe.rule_vec.at(0).offset_axis,
              Analysis::Recipe::Axis::Z);
    EXPECT_EQ(recipe.rule_vec.at(0).multiply_order,
              Analysis::Recipe::MultiplyOrder::POST);

    expect_refused(get_recipe_text("", get_rule_text(call, when, "{\"type\": \"eye_offset\", \"order\": \"post\"}") ),
                   ".axis is missing");
    expect_refused(get_recipe_text("", get_rule_text(call, when, "{\"type\": \"eye_offset\", \"axis\": \"x\"}") ),
                   ".order is missing");
    expect_refused(get_recipe_text("", get_rule_text(call, when, "{\"type\": \"eye_offset\", \"order\": \"post\", \"axis\": \"w\"}") ),
                   ".axis: expected");
    expect_refused(get_recipe_text("", get_rule_text(call, when, "{\"type\": \"eye_offset\", \"order\": \"post\", \"axis\": \"x\", \"left\": " + get_matrix_text("0") + "}") ),
                   "eye_offset takes no matrices");
    expect_refused(get_recipe_text("", get_rule_text(call, when, get_action_text("\"type\": \"multiply\", \"order\": \"post\", \"axis\": \"x\"") ) ),
                   "only eye_offset has an axis");
}

TEST_F(RecipeLoaderTest, SelectorsThatAreNotRightAreRefusedWithTheirPlace)
{
    expect_refused(get_recipe_text("\"unaffected\": [],", ""),
                   "unaffected: expected an object");
    expect_refused(get_recipe_text("\"unaffected\": {},", ""),
                   "unaffected: names no draw and no pass");
    expect_refused(get_recipe_text("\"unaffected\": {\"pass_keys\": []},", ""),
                   "unaffected.pass_keys: the list is empty");
    expect_refused(get_recipe_text("\"affected\": {\"draw_keys\": [\"0x0000000000000012\", 5]},", ""),
                   "affected.draw_keys[1]");
    expect_refused(get_recipe_text("\"affected\": {\"frame_keys\": [\"0x0000000000000012\"]},", ""),
                   "frame_keys");
}

TEST_F(RecipeLoaderTest, SkippedDrawsAndPassesAreRead)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"skipped\": {\"pass_keys\": [\"0x0000000000000012\"], \"draw_keys\": [\"0x0000000000000034\"]},", ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_EQ(recipe.skipped.pass_key_vec,
              (std::vector<uint64_t>{0x12ull}) );
    EXPECT_EQ(recipe.skipped.draw_key_vec,
              (std::vector<uint64_t>{0x34ull}) );

    /* A skipped draw may also be named affected or unaffected: skipping wins, so it is not a conflict. */
    EXPECT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"skipped\": {\"draw_keys\": [\"0x0000000000000034\"]}, \"unaffected\": {\"draw_keys\": [\"0x0000000000000034\"]},", ""),
                                                      &recipe,
                                                      &error) ) << error;

    expect_refused(get_recipe_text("\"skipped\": {},", ""),
                   "skipped: names no draw and no pass");
}

TEST_F(RecipeLoaderTest, PushedDrawsAndPassesAreReadAndMayAlsoBeNamedByTheOtherLists)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"pushed\": {\"pass_keys\": [\"0x0000000000000012\"], \"draw_keys\": [\"0x0000000000000034\"], \"pass_draws\": [{\"pass_key\": \"0x0000000000000056\", \"draw_key\": \"0x0000000000000078\"}]}, \"unaffected\": {\"draw_keys\": [\"0x0000000000000034\"]},", ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_EQ(recipe.pushed.pass_key_vec,
              (std::vector<uint64_t>{0x12ull}) );
    EXPECT_EQ(recipe.pushed.draw_key_vec,
              (std::vector<uint64_t>{0x34ull}) );
    ASSERT_EQ(recipe.pushed.pass_draw_vec.size(),
              1u);
    EXPECT_EQ(recipe.pushed.pass_draw_vec.at(0).draw_key,
              0x78ull);

    expect_refused(get_recipe_text("\"pushed\": {},", ""),
                   "pushed: names no draw and no pass");
}

TEST_F(RecipeLoaderTest, PartsThatProtrudeAreNamedBySizeAndPushedByThePartParallax)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"overlay_parallax\": 0.015, \"part_parallax\": 0.004}, \"pushed\": {\"part_cover_keys\": [\"0x0000000000000012\"]},", ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_EQ(recipe.pushed.part_cover_key_vec,
              (std::vector<uint64_t>{0x12ull}) );
    EXPECT_FLOAT_EQ(recipe.comfort.part_parallax,
                    0.004f);

    expect_refused(get_recipe_text("\"unaffected\": {\"part_cover_keys\": [\"0x0000000000000012\"]},", ""),
                   "unaffected.part_cover_keys: only \"pushed\" can name draws by their size");
    expect_refused(get_recipe_text("\"comfort\": {\"part_parallax\": 0.9},", ""),
                   "part_parallax");
}

TEST_F(RecipeLoaderTest, OnlyThePushedDrawsCanBeNamedByTheirSize)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"pushed\": {\"cover_keys\": [\"0x0000000000000012\"]},", ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_EQ(recipe.pushed.cover_key_vec,
              (std::vector<uint64_t>{0x12ull}) );

    expect_refused(get_recipe_text("\"skipped\": {\"cover_keys\": [\"0x0000000000000012\"]},", ""),
                   "skipped.cover_keys: only \"pushed\" can name draws by their size");
}

TEST_F(RecipeLoaderTest, AKeyInBothListsOfTheSameKindIsRefusedButOneKeyOfEachKindIsNot)
{
    expect_refused(get_recipe_text("\"unaffected\": {\"draw_keys\": [\"0x0000000000000012\"]}, \"affected\": {\"draw_keys\": [\"0x0000000000000012\"]},", ""),
                   "a key is in both");
    expect_refused(get_recipe_text("\"unaffected\": {\"pass_keys\": [\"0x0000000000000012\"]}, \"affected\": {\"pass_keys\": [\"0x0000000000000034\", \"0x0000000000000012\"]},", ""),
                   "a key is in both");

    /* A pass and a draw may have the same key: they are keys of different things. */
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    EXPECT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"unaffected\": {\"pass_keys\": [\"0x0000000000000012\"]}, \"affected\": {\"draw_keys\": [\"0x0000000000000012\"]},", ""),
                                                      &recipe,
                                                      &error) ) << error;
}

TEST_F(RecipeLoaderTest, BakedDrawRulesAreRead)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": ["
                                                                      "{\"signature\": \"0x0000000000000001\", \"class\": \"skipped\"},"
                                                                      "{\"signature\": \"0x0000000000000002\", \"class\": \"unaffected\","
                                                                      " \"when\": {\"constant\": \"view_matrix\", \"equals_any\": [" + get_matrix_text("2.5") + "," + get_matrix_text("3") + "]}},"
                                                                      "{\"signature\": \"0x0000000000000002\", \"class\": \"affected\"}]},",
                                                                      ""),
                                                           &recipe,
                                                           &error) ) << error;

    ASSERT_EQ(recipe.draw_rule_vec.size(),
              3u);
    EXPECT_TRUE(recipe.is_baked);

    EXPECT_EQ  (recipe.draw_rule_vec.at(0).draw_class,
                Analysis::Recipe::DrawClass::SKIPPED);
    EXPECT_EQ  (recipe.draw_rule_vec.at(0).signature_key,
                1u);
    EXPECT_TRUE(recipe.draw_rule_vec.at(0).view_matrix_vec.empty() );

    EXPECT_EQ  (recipe.draw_rule_vec.at(1).draw_class,
                Analysis::Recipe::DrawClass::UNAFFECTED);
    ASSERT_EQ  (recipe.draw_rule_vec.at(1).view_matrix_vec.size(),
                2u);
    EXPECT_FLOAT_EQ(recipe.draw_rule_vec.at(1).view_matrix_vec.at(0).at(12),
                    2.5f);
    EXPECT_FLOAT_EQ(recipe.draw_rule_vec.at(1).view_matrix_vec.at(1).at(12),
                    3.0f);

    EXPECT_EQ  (recipe.draw_rule_vec.at(2).draw_class,
                Analysis::Recipe::DrawClass::AFFECTED);
}

TEST_F(RecipeLoaderTest, TheComfortOptionThatLeavesPictureFiltersUnpushedIsReadIsOffByDefaultAndMustBeABoolean)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"leave_picture_filters_unpushed\": true, \"push_unaffected\": true},", ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE(recipe.comfort.leaves_picture_filters_unpushed);

    /* A recipe made before the option existed pushes everything it leaves alone. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"push_unaffected\": true},", ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.comfort.leaves_picture_filters_unpushed);

    expect_refused(get_recipe_text("\"comfort\": {\"leave_picture_filters_unpushed\": 1},", ""),
                   "comfort.leave_picture_filters_unpushed: expected true or false");
}

TEST_F(RecipeLoaderTest, ABakedDrawRuleCanSayThatTheDrawIsPushed)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": ["
                                                                      "{\"signature\": \"0x0000000000000001\", \"class\": \"affected\", \"pushed\": true},"
                                                                      "{\"signature\": \"0x0000000000000002\", \"class\": \"unaffected\"}]},",
                                                                      ""),
                                                           &recipe,
                                                           &error) ) << error;

    ASSERT_EQ(recipe.draw_rule_vec.size(),
              2u);
    EXPECT_TRUE (recipe.draw_rule_vec.at(0).is_pushed);
    EXPECT_FALSE(recipe.draw_rule_vec.at(1).is_pushed);

    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [{\"signature\": \"0x0000000000000001\", \"class\": \"affected\", \"pushed\": 1}]},",
                                   ""),
                   "pushed: expected true or false");
}

TEST_F(RecipeLoaderTest, ARecipeWithoutABakedSectionIsNotBaked)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                      ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FALSE(recipe.is_baked);
    EXPECT_TRUE (recipe.draw_rule_vec.empty() );
}

TEST_F(RecipeLoaderTest, WhatIsWrongInABakedSectionIsRefused)
{
    const std::string rule_part = "{\"signature\": \"0x0000000000000001\", \"class\": \"unaffected\"}";

    expect_refused(get_recipe_text("\"baked\": [],",
                                   ""),
                   "baked: expected an object");
    expect_refused(get_recipe_text("\"baked\": {\"draw_rules\": []},",
                                   ""),
                   "signature_scheme_version is missing");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 99, \"draw_rules\": []},",
                                   ""),
                   "bake the recipe again");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1},",
                                   ""),
                   "draw_rules is missing");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [{\"signature\": \"0x0000000000000001\"}]},",
                                   ""),
                   "class is missing");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [{\"signature\": \"0x0000000000000001\", \"class\": \"half\"}]},",
                                   ""),
                   "expected \"affected\", \"skipped\" or \"unaffected\"");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [{\"class\": \"skipped\"}]},",
                                   ""),
                   "signature is missing");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [{\"signature\": \"0x0000000000000001\", \"class\": \"skipped\", \"pass\": 1}]},",
                                   ""),
                   "unknown field \"pass\"");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [{\"signature\": \"0x0000000000000001\", \"class\": \"skipped\","
                                   " \"when\": {\"constant\": \"projection\", \"equals_any\": [" + get_matrix_text("1") + "]}}]},",
                                   ""),
                   "the only constant a rule can be about");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [{\"signature\": \"0x0000000000000001\", \"class\": \"skipped\","
                                   " \"when\": {\"constant\": \"view_matrix\", \"equals_any\": []}}]},",
                                   ""),
                   "one at least");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [{\"signature\": \"0x0000000000000001\", \"class\": \"skipped\","
                                   " \"when\": {\"constant\": \"view_matrix\", \"equals_any\": [[1, 2]]}}]},",
                                   ""),
                   "expected 16 numbers");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [" + rule_part + "," +
                                   "{\"signature\": \"0x0000000000000001\", \"class\": \"affected\"}]},",
                                   ""),
                   "never reached");
}

TEST_F(RecipeLoaderTest, TheKnownSignaturesOfABakedSectionAreRead)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [],"
                                                                      " \"known_signatures\": [\"0x0000000000000003\", \"0x0000000000000001\"]},",
                                                                      ""),
                                                           &recipe,
                                                           &error) ) << error;

    ASSERT_EQ(recipe.known_signature_key_vec.size(),
              2u);
    EXPECT_EQ(recipe.known_signature_key_vec.at(0),
              3u);
    EXPECT_EQ(recipe.known_signature_key_vec.at(1),
              1u);

    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"known_signatures\": [\"1\"]},",
                                   ""),
                   "known_signatures[0]");
}

TEST_F(RecipeLoaderTest, AnEyeConvergenceTakesNothing)
{
    const std::string call = "\"IDirect3DDevice8::SetTransform\"";
    const std::string when = "{\"state\": \"D3DTS_PROJECTION\", \"matrix\": \"perspective\"}";

    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("", get_rule_text(call, when, "{\"type\": \"eye_convergence\"}") ),
                                                      &recipe,
                                                      &error) ) << error;

    ASSERT_EQ(recipe.rule_vec.size(),
              1u);
    EXPECT_EQ(recipe.rule_vec.at(0).action_kind,
              Analysis::Recipe::ActionKind::EYE_CONVERGENCE);
    EXPECT_EQ(recipe.rule_vec.at(0).matrix_kind,
              Analysis::Recipe::MatrixKind::PERSPECTIVE);

    expect_refused(get_recipe_text("", get_rule_text(call, when, "{\"type\": \"eye_convergence\", \"order\": \"post\"}") ),
                   "eye_convergence takes no order or matrices");
    expect_refused(get_recipe_text("", get_rule_text(call, when, "{\"type\": \"eye_convergence\", \"left\": " + get_matrix_text("0") + "}") ),
                   "eye_convergence takes no order or matrices");
    expect_refused(get_recipe_text("", get_rule_text(call, when, "{\"type\": \"eye_convergence\", \"axis\": \"x\"}") ),
                   "only eye_offset has an axis");
}

TEST_F(RecipeLoaderTest, BakedConvergenceDistancesAreRead)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [],"
                                                                      " \"convergence\": [{\"signature\": \"0x0000000000000001\", \"distance\": 12.5},"
                                                                      " {\"signature\": \"0x0000000000000002\", \"distance\": 3}]},",
                                                                      ""),
                                                           &recipe,
                                                           &error) ) << error;

    ASSERT_EQ(recipe.convergence_vec.size(),
              2u);
    EXPECT_EQ(recipe.convergence_vec.at(0).signature_key,
              1u);
    EXPECT_FLOAT_EQ(recipe.convergence_vec.at(0).distance,
                    12.5f);
    EXPECT_FLOAT_EQ(recipe.convergence_vec.at(1).distance,
                    3.0f);
}

TEST_F(RecipeLoaderTest, WhatIsWrongInTheBakedConvergenceDistancesIsRefused)
{
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"convergence\": {}},",
                                   ""),
                   "baked.convergence: expected an array");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"convergence\": [{\"distance\": 1}]},",
                                   ""),
                   "baked.convergence[0].signature is missing");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"convergence\": [{\"signature\": \"0x0000000000000001\"}]},",
                                   ""),
                   "baked.convergence[0].distance is missing");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"convergence\": [{\"signature\": \"0x0000000000000001\", \"distance\": 0}]},",
                                   ""),
                   "baked.convergence[0].distance: expected a number above zero");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"convergence\": [{\"signature\": \"0x0000000000000001\", \"distance\": -2}]},",
                                   ""),
                   "baked.convergence[0].distance: expected a number above zero");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"convergence\": [{\"signature\": \"0x0000000000000001\", \"distance\": 1},"
                                   " {\"signature\": \"0x0000000000000001\", \"distance\": 2}]},",
                                   ""),
                   "the signature has a distance already");
}

TEST_F(RecipeLoaderTest, BakedSceneConvergenceDistancesAreReadAndWhatIsWrongInThemIsRefused)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [],"
                                                                      " \"scene_convergence\": [{\"shape\": \"0x00000000000000ab\", \"distance\": 7.5}]},",
                                                                      ""),
                                                           &recipe,
                                                           &error) ) << error;

    ASSERT_EQ(recipe.scene_convergence_vec.size(),
              1u);
    EXPECT_EQ(recipe.scene_convergence_vec.at(0).shape_key,
              0xabu);
    EXPECT_FLOAT_EQ(recipe.scene_convergence_vec.at(0).distance,
                    7.5f);
    EXPECT_TRUE(recipe.convergence_vec.empty() );

    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"scene_convergence\": [{\"signature\": \"0x01\", \"distance\": 1}]},",
                                   ""),
                   "baked.scene_convergence[0]: unknown field \"signature\"");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"scene_convergence\": [{\"shape\": \"0x0000000000000001\", \"distance\": 1},"
                                   " {\"shape\": \"0x0000000000000001\", \"distance\": 2}]},",
                                   ""),
                   "the shape has a distance already");
}

TEST_F(RecipeLoaderTest, TheScreenParallaxOfARecipeIsReadAndWhatIsWrongInItIsRefused)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    /* Without it, nothing which no matrix moves is moved. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FALSE(recipe.screen_parallax.is_enabled);

    /* The angle of view is 90 degrees unless it is said. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"screen_parallax\": {\"convergence_distance\": 5},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_TRUE    (recipe.screen_parallax.is_enabled);
    EXPECT_FLOAT_EQ(recipe.screen_parallax.convergence_distance,
                    5.0f);
    EXPECT_FLOAT_EQ(recipe.screen_parallax.field_of_view_degrees,
                    90.0f);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"screen_parallax\": {\"convergence_distance\": 2.5, \"field_of_view_degrees\": 60},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.screen_parallax.convergence_distance,
                    2.5f);
    EXPECT_FLOAT_EQ(recipe.screen_parallax.field_of_view_degrees,
                    60.0f);

    /* The distance cannot be found out, so it must be said. */
    expect_refused(get_recipe_text("\"screen_parallax\": {},",
                                   ""),
                   "screen_parallax.convergence_distance");
    expect_refused(get_recipe_text("\"screen_parallax\": {\"convergence_distance\": 0},",
                                   ""),
                   "screen_parallax.convergence_distance");
    expect_refused(get_recipe_text("\"screen_parallax\": {\"convergence_distance\": \"far\"},",
                                   ""),
                   "screen_parallax.convergence_distance");
    expect_refused(get_recipe_text("\"screen_parallax\": {\"convergence_distance\": 5, \"field_of_view_degrees\": 180},",
                                   ""),
                   "screen_parallax.field_of_view_degrees");
    expect_refused(get_recipe_text("\"screen_parallax\": {\"convergence_distance\": 5, \"field_of_view_degrees\": 0},",
                                   ""),
                   "screen_parallax.field_of_view_degrees");
    expect_refused(get_recipe_text("\"screen_parallax\": {\"convergence_distance\": 5, \"strength\": 1},",
                                   ""),
                   "strength");
    expect_refused(get_recipe_text("\"screen_parallax\": 5,",
                                   ""),
                   "screen_parallax");
}

TEST_F(RecipeLoaderTest, TheViewAnchorShiftOfARecipeIsReadAndWhatIsWrongInItIsRefused)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    /* Without it, no camera is moved by the call that begins it. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FALSE(recipe.view_anchor_shift.is_enabled);

    /* The distance is not needed: a scene says its own. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"view_anchor_shift\": {},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_TRUE    (recipe.view_anchor_shift.is_enabled);
    EXPECT_FLOAT_EQ(recipe.view_anchor_shift.convergence_distance,
                    0.0f);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"view_anchor_shift\": {\"convergence_distance\": 7.5},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.view_anchor_shift.convergence_distance,
                    7.5f);

    expect_refused(get_recipe_text("\"view_anchor_shift\": {\"convergence_distance\": 0},",
                                   ""),
                   "view_anchor_shift.convergence_distance");
    expect_refused(get_recipe_text("\"view_anchor_shift\": {\"convergence_distance\": \"far\"},",
                                   ""),
                   "view_anchor_shift.convergence_distance");
    expect_refused(get_recipe_text("\"view_anchor_shift\": {\"strength\": 1},",
                                   ""),
                   "strength");
    expect_refused(get_recipe_text("\"view_anchor_shift\": 5,",
                                   ""),
                   "view_anchor_shift");
}

TEST_F(RecipeLoaderTest, ADrawWithoutACameraToMoveIsRefusedUnlessTheRecipeSaysItIsLeftAlone)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"view_anchor_shift\": {},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FALSE(recipe.view_anchor_shift.leaves_draws_without_anchor);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"view_anchor_shift\": {\"draws_without_anchor\": \"leave\"},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_TRUE(recipe.view_anchor_shift.leaves_draws_without_anchor);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"view_anchor_shift\": {\"draws_without_anchor\": \"fail\"},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FALSE(recipe.view_anchor_shift.leaves_draws_without_anchor);

    expect_refused(get_recipe_text("\"view_anchor_shift\": {\"draws_without_anchor\": \"ignore\"},",
                                   ""),
                   "view_anchor_shift.draws_without_anchor");
    expect_refused(get_recipe_text("\"view_anchor_shift\": {\"draws_without_anchor\": true},",
                                   ""),
                   "view_anchor_shift.draws_without_anchor");
}

TEST_F(RecipeLoaderTest, TheComfortOfARecipeIsReadAndWhatIsWrongInItIsRefused)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    /* Without it, there is no limit. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.comfort.max_near_parallax,
                    0.0f);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"max_near_parallax\": 0.03},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    const float default_near_fraction = recipe.comfort.near_fraction;

    EXPECT_FLOAT_EQ(recipe.comfort.max_near_parallax,
                    0.03f);
    EXPECT_GT      (default_near_fraction,
                    0.0f);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"max_near_parallax\": 0.05, \"near_fraction\": 0.01},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.comfort.max_near_parallax,
                    0.05f);
    EXPECT_FLOAT_EQ(recipe.comfort.near_fraction,
                    0.01f);

    expect_refused(get_recipe_text("\"comfort\": {\"max_near_parallax\": 0},",
                                   ""),
                   "comfort.max_near_parallax");
    expect_refused(get_recipe_text("\"comfort\": {\"max_near_parallax\": 1.5},",
                                   ""),
                   "comfort.max_near_parallax");
    expect_refused(get_recipe_text("\"comfort\": {\"max_near_parallax\": \"a lot\"},",
                                   ""),
                   "comfort.max_near_parallax");
    expect_refused(get_recipe_text("\"comfort\": {\"near_fraction\": 1},",
                                   ""),
                   "comfort.near_fraction");
    expect_refused(get_recipe_text("\"comfort\": {\"near_fraction\": 0},",
                                   ""),
                   "comfort.near_fraction");
    expect_refused(get_recipe_text("\"comfort\": {\"strength\": 1},",
                                   ""),
                   "unknown field \"strength\"");
    expect_refused(get_recipe_text("\"comfort\": 3,",
                                   ""),
                   "comfort: expected an object");
}

TEST_F(RecipeLoaderTest, TheComfortOfTheRecipeSaysWhetherTheEyesEaseByTimeAndSnapAtCuts)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"ease_by_time\": true, \"snap_at_cuts\": true},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE(recipe.comfort.eases_by_time);
    EXPECT_TRUE(recipe.comfort.snaps_at_cuts);

    /* Neither is on unless the recipe says so. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.comfort.eases_by_time);
    EXPECT_FALSE(recipe.comfort.snaps_at_cuts);

    expect_refused(get_recipe_text("\"comfort\": {\"ease_by_time\": 1},",
                                   ""),
                   "comfort.ease_by_time");
    expect_refused(get_recipe_text("\"comfort\": {\"snap_at_cuts\": \"yes\"},",
                                   ""),
                   "comfort.snap_at_cuts");
}

TEST_F(RecipeLoaderTest, CutsAreDetectedByDepthOnlyIfTheDepthIsMeasuredAndTheEyesDoNotSnapAtCutsAsWell)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"detect_cuts_by_depth\": true, \"measure_depth\": true},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE (recipe.comfort.detects_cuts_by_depth);
    EXPECT_FALSE(recipe.comfort.snaps_at_cuts);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"measure_depth\": true},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.comfort.detects_cuts_by_depth);

    expect_refused(get_recipe_text("\"comfort\": {\"detect_cuts_by_depth\": 1, \"measure_depth\": true},",
                                   ""),
                   "comfort.detect_cuts_by_depth: expected true or false");
    expect_refused(get_recipe_text("\"comfort\": {\"detect_cuts_by_depth\": true},",
                                   ""),
                   "comfort.detect_cuts_by_depth: needs measure_depth");
    expect_refused(get_recipe_text("\"comfort\": {\"detect_cuts_by_depth\": true, \"measure_depth\": true, \"snap_at_cuts\": true},",
                                   ""),
                   "comfort.detect_cuts_by_depth: cannot be used together with snap_at_cuts");
}

TEST_F(RecipeLoaderTest, TheComfortOfTheRecipeHasAFarLimitTheBalanceOfTheConvergenceAndWhatIsSaidOfSingleScenes)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"balance_convergence\": true, \"max_far_parallax\": 0.01, \"max_near_parallax\": 0.015,"
                                                                       " \"scene_overrides\": ["
                                                                       "{\"shape\": \"0x00000000000000a1\", \"convergence_distance\": 300, \"max_separation\": 4},"
                                                                       "{\"shape\": \"0x00000000000000a2\", \"max_far_parallax\": 0.02, \"max_near_parallax\": 0.03}]},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE    (recipe.comfort.balances_convergence);
    EXPECT_FLOAT_EQ(recipe.comfort.max_far_parallax,
                    0.01f);
    EXPECT_FLOAT_EQ(recipe.comfort.max_near_parallax,
                    0.015f);
    ASSERT_EQ      (recipe.comfort.scene_override_vec.size(),
                    2u);
    EXPECT_EQ      (recipe.comfort.scene_override_vec.at(0).shape_key,
                    0xA1u);
    EXPECT_FLOAT_EQ(recipe.comfort.scene_override_vec.at(0).convergence_distance,
                    300.0f);
    EXPECT_FLOAT_EQ(recipe.comfort.scene_override_vec.at(0).max_separation,
                    4.0f);
    EXPECT_FLOAT_EQ(recipe.comfort.scene_override_vec.at(0).max_far_parallax,
                    0.0f);
    EXPECT_FLOAT_EQ(recipe.comfort.scene_override_vec.at(1).max_far_parallax,
                    0.02f);
    EXPECT_FLOAT_EQ(recipe.comfort.scene_override_vec.at(1).max_near_parallax,
                    0.03f);

    /* Without them nothing is balanced, limited at the far side, or said of a scene. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"max_near_parallax\": 0.03},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE   (recipe.comfort.balances_convergence);
    EXPECT_FLOAT_EQ(recipe.comfort.max_far_parallax,
                    0.0f);
    EXPECT_TRUE    (recipe.comfort.scene_override_vec.empty() );

    expect_refused(get_recipe_text("\"comfort\": {\"balance_convergence\": 1},",
                                   ""),
                   "comfort.balance_convergence");
    expect_refused(get_recipe_text("\"comfort\": {\"max_far_parallax\": 0},",
                                   ""),
                   "comfort.max_far_parallax");
    expect_refused(get_recipe_text("\"comfort\": {\"max_far_parallax\": 2},",
                                   ""),
                   "comfort.max_far_parallax");
    expect_refused(get_recipe_text("\"comfort\": {\"scene_overrides\": 3},",
                                   ""),
                   "comfort.scene_overrides: expected an array");
    expect_refused(get_recipe_text("\"comfort\": {\"scene_overrides\": [{\"max_separation\": 1}]},",
                                   ""),
                   "comfort.scene_overrides[0].shape is missing");
    expect_refused(get_recipe_text("\"comfort\": {\"scene_overrides\": [{\"shape\": \"0x0000000000000001\", \"max_separation\": -1}]},",
                                   ""),
                   "comfort.scene_overrides[0].max_separation");
    expect_refused(get_recipe_text("\"comfort\": {\"scene_overrides\": [{\"shape\": \"0x0000000000000001\", \"max_near_parallax\": 3}]},",
                                   ""),
                   "comfort.scene_overrides[0].max_near_parallax");
    expect_refused(get_recipe_text("\"comfort\": {\"scene_overrides\": [{\"shape\": \"0x0000000000000001\"}, {\"shape\": \"0x0000000000000001\"}]},",
                                   ""),
                   "the scene is said twice");
    expect_refused(get_recipe_text("\"comfort\": {\"scene_overrides\": [{\"shape\": \"0x0000000000000001\", \"strength\": 1}]},",
                                   ""),
                   "unknown field \"strength\"");
}

TEST_F(RecipeLoaderTest, ASceneCanBeNamedByWhatIsMeasuredInItInPlaceOfItsShape)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"measure_depth\": true, \"scene_overrides\": [{\"nothing_nearer_than\": 100, \"convergence_distance\": 1.5}]},",
                                                                      ""),
                                                     &recipe,
                                                     &error) ) << error;

    ASSERT_EQ      (recipe.comfort.scene_override_vec.size(),
                    1u);
    EXPECT_FLOAT_EQ(recipe.comfort.scene_override_vec.at(0).convergence_distance,
                    1.5f);
    EXPECT_FLOAT_EQ(recipe.comfort.scene_override_vec.at(0).nothing_nearer_than,
                    100.0f);

    expect_refused(get_recipe_text("\"comfort\": {\"scene_overrides\": [{\"nothing_nearer_than\": 100}]},",
                                   ""),
                   "nothing_nearer_than needs measure_depth");
    expect_refused(get_recipe_text("\"comfort\": {\"measure_depth\": true, \"scene_overrides\": [{\"nothing_nearer_than\": 0}]},",
                                   ""),
                   "comfort.scene_overrides[0].nothing_nearer_than");
    expect_refused(get_recipe_text("\"comfort\": {\"measure_depth\": true, \"scene_overrides\": [{\"nothing_nearer_than\": 100, \"shape\": \"0x0000000000000001\"}]},",
                                   ""),
                   "cannot be used together");
    expect_refused(get_recipe_text("\"comfort\": {\"measure_depth\": true, \"scene_overrides\": [{\"nothing_nearer_than\": 100}, {\"nothing_nearer_than\": 200}]},",
                                   ""),
                   "the scene is said twice");
}

TEST_F(RecipeLoaderTest, ASceneCanBeNamedByWritingNoDepth)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    const auto get_text_func = [&](const std::string& in_comfort,
                                   const std::string& in_overrides)
    {
        const std::string comfort = "\"comfort\": {"          +
                                    in_comfort                +
                                    "\"scene_overrides\": ["  +
                                    in_overrides              +
                                    "]},";

        return get_recipe_text(comfort,
                               "");
    };

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_text_func("\"max_far_parallax\": 0.02, \"measure_depth\": true, ",
                                                                    "{\"unwritten_depth\": true, \"balance_convergence\": true, \"max_near_parallax\": 0.015},"
                                                                    "{\"nothing_nearer_than\": 100, \"convergence_distance\": 1.5}"),
                                                     &recipe,
                                                     &error) ) << error;

    ASSERT_EQ   (recipe.comfort.scene_override_vec.size(), 2u);
    EXPECT_FALSE(recipe.comfort.balances_convergence);
    EXPECT_TRUE (recipe.comfort.scene_override_vec.at(0).balances_convergence);
    EXPECT_TRUE (recipe.comfort.scene_override_vec.at(0).is_depth_unwritten);
    EXPECT_FALSE(recipe.comfort.scene_override_vec.at(1).balances_convergence);
    EXPECT_FALSE(recipe.comfort.scene_override_vec.at(1).is_depth_unwritten);

    expect_refused(get_text_func("",
                                 "{\"unwritten_depth\": true}"),
                   "unwritten_depth needs measure_depth");
    expect_refused(get_text_func("\"measure_depth\": true, ",
                                 "{\"unwritten_depth\": true, \"nothing_nearer_than\": 100}"),
                   "cannot be used together");
    expect_refused(get_text_func("\"measure_depth\": true, ",
                                 "{\"unwritten_depth\": true}, {\"unwritten_depth\": true}"),
                   "the scene is said twice");
    expect_refused(get_text_func("\"measure_depth\": true, ",
                                 "{\"unwritten_depth\": true, \"balance_convergence\": true, \"max_near_parallax\": 0.015}"),
                   "balance_convergence needs max_far_parallax and max_near_parallax");
    expect_refused(get_text_func("\"max_far_parallax\": 0.02, \"max_near_parallax\": 0.02, \"measure_depth\": true, ",
                                 "{\"unwritten_depth\": true, \"balance_convergence\": true, \"convergence_distance\": 2}"),
                   "balance_convergence and convergence_distance cannot be used together");
}

TEST_F(RecipeLoaderTest, TheComfortOfTheRecipeSaysWhatIsAttachedToTheCameraAndWhetherTheDepthIsMeasured)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"camera_attached_depth\": 0.05, \"measure_depth\": true},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.comfort.camera_attached_depth,
                    0.05f);
    EXPECT_TRUE    (recipe.comfort.measures_depth);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"max_near_parallax\": 0.03},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.comfort.camera_attached_depth,
                    0.0f);
    EXPECT_FALSE   (recipe.comfort.measures_depth);

    expect_refused(get_recipe_text("\"comfort\": {\"camera_attached_depth\": 0},",
                                   ""),
                   "comfort.camera_attached_depth");
    expect_refused(get_recipe_text("\"comfort\": {\"camera_attached_depth\": 1},",
                                   ""),
                   "comfort.camera_attached_depth");
    expect_refused(get_recipe_text("\"comfort\": {\"measure_depth\": \"yes\"},",
                                   ""),
                   "comfort.measure_depth");
}

TEST_F(RecipeLoaderTest, TheComfortOfTheRecipeNamesTheDrawsWhoseVerticesAreInTheSpaceOfTheEye)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"eye_space_cover_keys\": [\"0x0000000000000005\", \"0x00000000000000a7\"]},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    ASSERT_EQ(recipe.comfort.eye_space_cover_key_vec.size(),
              2u);
    EXPECT_EQ(recipe.comfort.eye_space_cover_key_vec.at(0),
              0x5u);
    EXPECT_EQ(recipe.comfort.eye_space_cover_key_vec.at(1),
              0xa7u);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"max_near_parallax\": 0.03},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE(recipe.comfort.eye_space_cover_key_vec.empty() );

    expect_refused(get_recipe_text("\"comfort\": {\"eye_space_cover_keys\": 5},",
                                   ""),
                   "comfort.eye_space_cover_keys");
    expect_refused(get_recipe_text("\"comfort\": {\"eye_space_cover_keys\": [\"nope\"]},",
                                   ""),
                   "comfort.eye_space_cover_keys[0]");
}

TEST_F(RecipeLoaderTest, ThePixelReadsOfTheApplicationAreCachedOnlyIfTheRecipeAsksForIt)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    EXPECT_FALSE(recipe.caches_pixel_reads);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.caches_pixel_reads);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"cache_pixel_reads\": true,",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE(recipe.caches_pixel_reads);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"cache_pixel_reads\": false,",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.caches_pixel_reads);

    expect_refused(get_recipe_text("\"cache_pixel_reads\": \"yes\",",
                                   ""),
                   "cache_pixel_reads");
    expect_refused(get_recipe_text("\"cache_pixel_reads\": 1,",
                                   ""),
                   "cache_pixel_reads");
}

TEST_F(RecipeLoaderTest, ARecipeMayAskForTheImmediateModeBlocksToBeRecordedAndNothingElseIsAccepted)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.records_immediate_mode_blocks);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"record_immediate_mode_blocks\": true,",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE(recipe.records_immediate_mode_blocks);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"record_immediate_mode_blocks\": false,",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.records_immediate_mode_blocks);

    expect_refused(get_recipe_text("\"record_immediate_mode_blocks\": \"yes\",",
                                   ""),
                   "record_immediate_mode_blocks");
    expect_refused(get_recipe_text("\"record_immediate_mode_blocks\": 1,",
                                   ""),
                   "record_immediate_mode_blocks");
}

TEST_F(RecipeLoaderTest, ARecipeMayAskForTheRightEyeToBeDrawnAfterTheLeftEyeAndNothingElseIsAccepted)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.renders_left_then_right_eye);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"render_left_then_right_eye\": true,",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE(recipe.renders_left_then_right_eye);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"render_left_then_right_eye\": false,",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.renders_left_then_right_eye);

    expect_refused(get_recipe_text("\"render_left_then_right_eye\": \"yes\",",
                                   ""),
                   "render_left_then_right_eye");
    expect_refused(get_recipe_text("\"render_left_then_right_eye\": 1,",
                                   ""),
                   "render_left_then_right_eye");
}

TEST_F(RecipeLoaderTest, BakedSceneSeparationLimitsAreReadAndWhatIsWrongInThemIsRefused)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [],"
                                                                      " \"scene_max_separation\": [{\"shape\": \"0x00000000000000ab\", \"separation\": 0.25}]},",
                                                                      ""),
                                                           &recipe,
                                                           &error) ) << error;

    ASSERT_EQ(recipe.scene_separation_vec.size(),
              1u);
    EXPECT_EQ(recipe.scene_separation_vec.at(0).shape_key,
              0xabu);
    EXPECT_FLOAT_EQ(recipe.scene_separation_vec.at(0).max_separation,
                    0.25f);
    EXPECT_TRUE(recipe.scene_convergence_vec.empty() );

    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"scene_max_separation\": [{\"shape\": \"0x0000000000000001\", \"distance\": 1}]},",
                                   ""),
                   "baked.scene_max_separation[0]: unknown field \"distance\"");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"scene_max_separation\": [{\"shape\": \"0x0000000000000001\", \"separation\": 1},"
                                   " {\"shape\": \"0x0000000000000001\", \"separation\": 2}]},",
                                   ""),
                   "the shape has a separation already");
}

TEST_F(RecipeLoaderTest, TheParallaxOfTheOverlayIsReadAndZeroSwitchesItOff)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.comfort.overlay_parallax,
                    0.0f);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"overlay_parallax\": 0.04},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.comfort.overlay_parallax,
                    0.04f);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"overlay_parallax\": 0},",
                                                                       ""),
                                                           &recipe,
                                                           &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.comfort.overlay_parallax,
                    0.0f);

    expect_refused(get_recipe_text("\"comfort\": {\"overlay_parallax\": -0.1},",
                                   ""),
                   "comfort.overlay_parallax");
    expect_refused(get_recipe_text("\"comfort\": {\"overlay_parallax\": 0.7},",
                                   ""),
                   "comfort.overlay_parallax");
    expect_refused(get_recipe_text("\"comfort\": {\"overlay_parallax\": true},",
                                   ""),
                   "comfort.overlay_parallax");
}

TEST_F(RecipeLoaderTest, BakedCoveringSignaturesAreRead)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [],"
                                                                      " \"covering_draws\": [\"0x00000000000000ab\", \"0x00000000000000cd\"]},",
                                                                      ""),
                                                           &recipe,
                                                           &error) ) << error;

    ASSERT_EQ(recipe.covering_draw_key_vec.size(),
              2u);
    EXPECT_EQ(recipe.covering_draw_key_vec.at(0),
              0xabu);
    EXPECT_EQ(recipe.covering_draw_key_vec.at(1),
              0xcdu);
}

TEST_F(RecipeLoaderTest, BakedSideReachingDrawsAreReadAndWhatIsWrongInThemIsRefused)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [],"
                                                                      " \"side_reaching_draws\": [\"0x00000000000000ab\", \"0x00000000000000cd\"]},",
                                                                      ""),
                                                      &recipe,
                                                      &error) ) << error;

    ASSERT_EQ(recipe.side_reaching_draw_key_vec.size(),
              2u);
    EXPECT_EQ(recipe.side_reaching_draw_key_vec.at(0),
              0xabu);
    EXPECT_EQ(recipe.side_reaching_draw_key_vec.at(1),
              0xcdu);

    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"side_reaching_draws\": 5},",
                                   ""),
                   "side_reaching_draws");
}

TEST_F(RecipeLoaderTest, TheLayersTheBakerFoundAndTheFlagThatUsesThemAreReadAndWhatIsWrongInThemIsRefused)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"automatic_layers\": true}, \"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [],"
                                                                      " \"eye_space_draws\": [\"0x0000000000000001\"], \"flat_layer_draws\": [\"0x0000000000000002\", \"0x0000000000000003\"],"
                                                                      " \"overlay_draws\": [\"0x0000000000000004\"]},",
                                                                      ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE(recipe.comfort.uses_automatic_layers);
    ASSERT_EQ(recipe.eye_space_draw_key_vec.size(),
              1u);
    EXPECT_EQ(recipe.eye_space_draw_key_vec.at(0),
              1u);
    ASSERT_EQ(recipe.flat_layer_draw_key_vec.size(),
              2u);
    EXPECT_EQ(recipe.flat_layer_draw_key_vec.at(1),
              3u);
    ASSERT_EQ(recipe.overlay_draw_key_vec.size(),
              1u);
    EXPECT_EQ(recipe.overlay_draw_key_vec.at(0),
              4u);

    /* Not asked for: the recipe does not use them. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": []},",
                                                                      ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.comfort.uses_automatic_layers);

    expect_refused(get_recipe_text("\"comfort\": {\"automatic_layers\": 1}, \"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": []},",
                                   ""),
                   "automatic_layers");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"overlay_draws\": 5},",
                                   ""),
                   "overlay_draws");
}

TEST_F(RecipeLoaderTest, PerEyeTexturesAreReadAndWhatIsWrongInThemIsRefused)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [],"
                                                                      " \"per_eye_textures\": [{\"description_key\": \"0x14779f78666e20cb\", \"ordinal\": 1}]},",
                                                                      ""),
                                                           &recipe,
                                                           &error) ) << error;

    ASSERT_EQ(recipe.per_eye_texture_vec.size(),
              1u);
    EXPECT_EQ(recipe.per_eye_texture_vec.at(0).description_key,
              0x14779f78666e20cbull);
    EXPECT_EQ(recipe.per_eye_texture_vec.at(0).ordinal,
              1u);

    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"per_eye_textures\": [{\"description_key\": \"0x1\"}]},",
                                   ""),
                   "baked.per_eye_textures[0]: both the description_key and the ordinal are needed");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"per_eye_textures\": [{\"description_key\": \"0x0000000000000001\", \"ordinal\": 0, \"name\": \"x\"}]},",
                                   ""),
                   "baked.per_eye_textures[0]: unknown field \"name\"");
    expect_refused(get_recipe_text("\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": [], \"per_eye_textures\": [{\"description_key\": \"0x0000000000000001\", \"ordinal\": 0},"
                                   " {\"description_key\": \"0x0000000000000001\", \"ordinal\": 0}]},",
                                   ""),
                   "the texture is in the list already");
}

TEST_F(RecipeLoaderTest, ADrawInOnePassIsNamedByTheKeysOfBoth)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"skipped\": {\"pass_draws\": [{\"pass_key\": \"0x0000000000000012\", \"draw_key\": \"0x0000000000000034\"}]},", ""),
                                                      &recipe,
                                                      &error) ) << error;

    ASSERT_EQ(recipe.skipped.pass_draw_vec.size(),
              1u);
    EXPECT_EQ(recipe.skipped.pass_draw_vec.at(0).pass_key,
              0x12u);
    EXPECT_EQ(recipe.skipped.pass_draw_vec.at(0).draw_key,
              0x34u);
    EXPECT_TRUE(recipe.skipped.draw_key_vec.empty() );
    EXPECT_TRUE(recipe.skipped.pass_key_vec.empty() );

    expect_refused(get_recipe_text("\"skipped\": {\"pass_draws\": []},", ""),
                   "skipped.pass_draws: the list is empty");
    expect_refused(get_recipe_text("\"skipped\": {\"pass_draws\": [{\"pass_key\": \"0x0000000000000012\"}]},", ""),
                   "needs both a pass_key and a draw_key");
    expect_refused(get_recipe_text("\"skipped\": {\"pass_draws\": [{\"pass_key\": \"0x0000000000000012\", \"draw_key\": \"0x0000000000000034\", \"x\": 1}]},", ""),
                   "unknown field \"x\"");
    expect_refused(get_recipe_text("\"skipped\": {\"pass_draws\": [\"0x0000000000000012\"]},", ""),
                   "expected an object with a pass_key and a draw_key");
    expect_refused(get_recipe_text("\"skipped\": {\"pass_draws\": {}},", ""),
                   "expected an array");

    /* The same draw in the same pass cannot be affected and unaffected; in different passes it can. */
    expect_refused(get_recipe_text("\"unaffected\": {\"pass_draws\": [{\"pass_key\": \"0x0000000000000012\", \"draw_key\": \"0x0000000000000034\"}]}, "
                                   "\"affected\": {\"pass_draws\": [{\"pass_key\": \"0x0000000000000012\", \"draw_key\": \"0x0000000000000034\"}]},", ""),
                   "a key is in both");
    EXPECT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"unaffected\": {\"pass_draws\": [{\"pass_key\": \"0x0000000000000012\", \"draw_key\": \"0x0000000000000034\"}]}, "
                                                                      "\"affected\": {\"pass_draws\": [{\"pass_key\": \"0x0000000000000056\", \"draw_key\": \"0x0000000000000034\"}]},", ""),
                                                           &recipe,
                                                           &error) ) << error;
}

TEST_F(RecipeLoaderTest, PassSelectorsThatTheLiveConverterIgnoresAreDescribed)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"unaffected\": {\"draw_keys\": [\"0x0000000000000001\"]},", ""),
                                                      &recipe,
                                                      &error) ) << error;
    EXPECT_TRUE(Analysis::Recipe::RecipeLoader::describe_pass_selectors_live_ignores(recipe).empty() );

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"unaffected\": {\"pass_keys\": [\"0x0000000000000001\", \"0x0000000000000002\"]}, "
                                                                      "\"skipped\": {\"pass_draws\": [{\"pass_key\": \"0x0000000000000012\", \"draw_key\": \"0x0000000000000034\"}]},", ""),
                                                           &recipe,
                                                           &error) ) << error;

    const auto note_vec = Analysis::Recipe::RecipeLoader::describe_pass_selectors_live_ignores(recipe);

    ASSERT_EQ(note_vec.size(),
              2u);
    EXPECT_NE(note_vec.at(0).find("skipped.pass_draws\" names 1 draws"),
              std::string::npos);
    EXPECT_NE(note_vec.at(1).find("unaffected.pass_keys\" names 2 passes"),
              std::string::npos);
}

TEST_F(RecipeLoaderTest, ABakedRecipeIsNotToldThatTheLiveConverterIgnoresItsPassLists)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    /* The baked draw rules say by signature what the lists say by pass. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"unaffected\": {\"pass_keys\": [\"0x0000000000000001\"]}, "
                                                                      "\"baked\": {\"signature_scheme_version\": 1, \"draw_rules\": []},",
                                                                      ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE(Analysis::Recipe::RecipeLoader::describe_pass_selectors_live_ignores(recipe).empty() );
}

TEST_F(RecipeLoaderTest, DrawsThatAreNamedPushedAreNotToldToBeLeftOutByTheLiveConverter)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"pushed\": {\"draw_keys\": [\"0x0000000000000001\"]},", ""),
                                                      &recipe,
                                                      &error) ) << error;

    /* The live converter pushes them, by the signature that the baked rules say. */
    EXPECT_TRUE(Analysis::Recipe::RecipeLoader::describe_pass_selectors_live_ignores(recipe).empty() );
}

TEST_F(RecipeLoaderTest, TheComfortOfTheRecipeSaysWhetherWhatTheRulesLeaveAloneIsPushed)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"push_unaffected\": true},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE(recipe.comfort.pushes_unaffected);
    EXPECT_FALSE(recipe.comfort.pushes_by_default);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"push_by_default\": true},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_TRUE(recipe.comfort.pushes_by_default);

    expect_refused(get_recipe_text("\"comfort\": {\"push_by_default\": 1},",
                                   ""),
                   "comfort.push_by_default");

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"push_unaffected\": true},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    /* It is off unless the recipe says so. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FALSE(recipe.comfort.pushes_unaffected);

    expect_refused(get_recipe_text("\"comfort\": {\"push_unaffected\": 1},",
                                   ""),
                   "comfort.push_unaffected");
}

TEST_F(RecipeLoaderTest, TheFramePacingSaysHowToKeepTimeWhenNoScreenDoes)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    /* Without the field the application is held to 60 frames a second. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_EQ(recipe.frame_pacing.mode,
              Analysis::Recipe::FramePacingMode::HOLD_TO_RATE);
    EXPECT_FLOAT_EQ(recipe.frame_pacing.frames_per_second,
                    60.0f);
    EXPECT_FLOAT_EQ(recipe.frame_pacing.max_frames_per_second,
                    0.0f);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"frame_pacing\": {\"mode\": \"hold_to_rate\", \"frames_per_second\": 30},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_EQ(recipe.frame_pacing.mode,
              Analysis::Recipe::FramePacingMode::HOLD_TO_RATE);
    EXPECT_FLOAT_EQ(recipe.frame_pacing.frames_per_second,
                    30.0f);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"frame_pacing\": {\"mode\": \"screen_only\"},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_EQ(recipe.frame_pacing.mode,
              Analysis::Recipe::FramePacingMode::SCREEN_ONLY);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"frame_pacing\": {\"max_frames_per_second\": 72},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.frame_pacing.max_frames_per_second,
                    72.0f);

    expect_refused(get_recipe_text("\"frame_pacing\": {\"max_frames_per_second\": 0},",
                                   ""),
                   "frame_pacing.max_frames_per_second");
    expect_refused(get_recipe_text("\"frame_pacing\": {\"mode\": \"fast\"},",
                                   ""),
                   "frame_pacing.mode");
    expect_refused(get_recipe_text("\"frame_pacing\": {\"frames_per_second\": 0},",
                                   ""),
                   "frame_pacing.frames_per_second");
    expect_refused(get_recipe_text("\"frame_pacing\": {\"rate\": 60},",
                                   ""),
                   "frame_pacing");
}

TEST_F(RecipeLoaderTest, TheRecipesOfTheRepositoryKeepTimeAsEachAppAlwaysDid)
{
    struct Expected
    {
        const char*                             filename;
        float                                   frames_per_second;
        Analysis::Recipe::FramePacingMode       mode;
        float                                   max_frames_per_second;
    };

    /* Direct3D 8 and OpenGL were never held; Direct3D 7 was held to 60 frames a second. Tesla, Propaganda and Chaos Theory (OpenGL) are new: their music is tied to time.
     * Tesla alone has a ceiling: it draws wrongly far above the rate it was made for.
     */
    const Expected expected_array[] =
    {
        {"ceasefire.json",    60.0f, Analysis::Recipe::FramePacingMode::SCREEN_ONLY,   0.0f },
        {"chaos_theory.json", 60.0f, Analysis::Recipe::FramePacingMode::HOLD_TO_RATE,  0.0f },
        {"fr08.json",         60.0f, Analysis::Recipe::FramePacingMode::SCREEN_ONLY,   0.0f },
        {"gerbera.json",      60.0f, Analysis::Recipe::FramePacingMode::SCREEN_ONLY,   0.0f },
        {"kasparov.json",     60.0f, Analysis::Recipe::FramePacingMode::HOLD_TO_RATE,  0.0f },
        {"propaganda.json",   60.0f, Analysis::Recipe::FramePacingMode::HOLD_TO_RATE,  0.0f },
        {"tesla.json",        60.0f, Analysis::Recipe::FramePacingMode::HOLD_TO_RATE, 72.0f },
        {"we_cell.json",      60.0f, Analysis::Recipe::FramePacingMode::HOLD_TO_RATE,  0.0f }
    };

    for (const auto& expected : expected_array)
    {
        std::string              error;
        Analysis::Recipe::Recipe recipe;

        ASSERT_TRUE(Analysis::Recipe::RecipeLoader::load(std::string(DEMOVRPLAYER_APPS_DIR) + "/recipes/" + expected.filename,
                                                         &recipe,
                                                         &error) ) << expected.filename << ": " << error;

        EXPECT_EQ(recipe.frame_pacing.mode,
                  expected.mode) << expected.filename;
        EXPECT_FLOAT_EQ(recipe.frame_pacing.frames_per_second,
                        expected.frames_per_second) << expected.filename;
        EXPECT_FLOAT_EQ(recipe.frame_pacing.max_frames_per_second,
                        expected.max_frames_per_second) << expected.filename;

        /* Only the OpenGL apps are pushed with no VR player to say so. */
        EXPECT_EQ(recipe.comfort.pushes_by_default,
                  (std::string(expected.filename) == "chaos_theory.json" ||
                   std::string(expected.filename) == "gerbera.json"      ||
                   std::string(expected.filename) == "propaganda.json"   ||
                   std::string(expected.filename) == "tesla.json"        ||
                   std::string(expected.filename) == "we_cell.json") ) << expected.filename;
    }
}

TEST_F(RecipeLoaderTest, OnlyThePropagandaAndChaosTheoryRecipesOfTheRepositoryAskForTheImmediateModeBlocksToBeRecorded)
{
    const char* const filename_array[] = {"chaos_theory.json", "fr08.json", "gerbera.json", "kasparov.json", "propaganda.json", "tesla.json", "we_cell.json"};

    for (const char* filename : filename_array)
    {
        std::string              error;
        Analysis::Recipe::Recipe recipe;

        ASSERT_TRUE(Analysis::Recipe::RecipeLoader::load(std::string(DEMOVRPLAYER_APPS_DIR) + "/recipes/" + filename,
                                                         &recipe,
                                                         &error) ) << filename << ": " << error;

        /* Propaganda and Chaos Theory give thousands of blocks a frame, and are the apps that have been checked with the recording. Gerbera is fast enough, and a recipe that serves
         * pixel reads from one picture is never recorded. Only Propaganda draws the left eye first.
         */
        EXPECT_EQ(recipe.records_immediate_mode_blocks,
                  (std::string(filename) == "chaos_theory.json" ||
                   std::string(filename) == "propaganda.json") ) << filename;
        EXPECT_EQ(recipe.renders_left_then_right_eye,
                  std::string(filename) == "propaganda.json") << filename;
    }
}

TEST_F(RecipeLoaderTest, TheComfortOfTheRecipeSaysHowMuchOfMoreStrengthRaisesTheLimits)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {\"limits_follow_strength\": 0.5},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.comfort.limits_follow_strength,
                    0.5f);

    /* The limits are a ceiling that no strength passes unless the recipe says so. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"comfort\": {},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;

    EXPECT_FLOAT_EQ(recipe.comfort.limits_follow_strength,
                    0.0f);

    expect_refused(get_recipe_text("\"comfort\": {\"limits_follow_strength\": 1.5},",
                                   ""),
                   "comfort.limits_follow_strength");
    expect_refused(get_recipe_text("\"comfort\": {\"limits_follow_strength\": -0.1},",
                                   ""),
                   "comfort.limits_follow_strength");
    expect_refused(get_recipe_text("\"comfort\": {\"limits_follow_strength\": true},",
                                   ""),
                   "comfort.limits_follow_strength");
}

TEST_F(RecipeLoaderTest, DrawsHeldAtAFixedDepthAreReadAndWhatIsWrongInThemIsRefused)
{
    const std::string shapes    = "\"shapes\": [\"0x0000000000000007\"]";
    const std::string signature = "\"signature\": \"0x0000000000000003\"";

    const auto make_text_func = [](const std::string& in_entries)
    {
        return get_recipe_text("\"fixed_depth_draws\": [" + in_entries + "],",
                               "");
    };

    std::string              error;
    Analysis::Recipe::Recipe recipe;
    const std::string        text = make_text_func("{" + signature + ", " + shapes + ", \"parallax\": -0.01}");

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(text,
                                                      &recipe,
                                                      &error) ) << error;
    ASSERT_EQ(recipe.fixed_depth_draw_vec.size(),
              1u);
    EXPECT_FLOAT_EQ(recipe.fixed_depth_draw_vec.at(0).parallax,
                    -0.01f);
    EXPECT_EQ(recipe.fixed_depth_draw_vec.at(0).signature_key,
              3u);
    EXPECT_EQ(recipe.fixed_depth_draw_vec.at(0).shape_key_vec,
              std::vector<uint64_t>{7});

    expect_refused(make_text_func("{" + signature + ", " + shapes + "}"),
                   "all needed");
    expect_refused(make_text_func("{" + signature + ", \"shapes\": [], \"parallax\": 0}"),
                   "shapes");
    expect_refused(make_text_func("{" + signature + ", " + shapes + ", \"parallax\": 2}"),
                   "parallax");
    expect_refused(make_text_func("{" + signature + ", " + shapes + ", \"parallax\": 0},"
                                  "{" + signature + ", " + shapes + ", \"parallax\": 0.01}"),
                   "already");
}

TEST_F(RecipeLoaderTest, TheWeCellRecipeOfTheRepositoryHoldsTheLayersAtFixedDepthsFromTheFadeInThroughTheCellsScene)
{
    /* The fade-in shows the backdrop of the cells scene, so a layer held in one of them only would jump when the other begins. */
    const std::vector<uint64_t> expected_shape_key_vec = {0xdf301bc82a405b57ULL, 0x066e45493761c521ULL};

    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::load(std::string(DEMOVRPLAYER_APPS_DIR) + "/recipes/we_cell.json",
                                                     &recipe,
                                                     &error) ) << error;
    ASSERT_EQ(recipe.fixed_depth_draw_vec.size(),
              4u);

    for (const auto& draw : recipe.fixed_depth_draw_vec)
    {
        EXPECT_EQ(draw.shape_key_vec,
                  expected_shape_key_vec);

        /* Behind the screen, as far as the recipe allows, or on it. */
        EXPECT_TRUE(draw.parallax ==  0.0f ||
                    draw.parallax == -recipe.comfort.max_far_parallax);
    }
}

TEST_F(RecipeLoaderTest, TheDebrisRecipeOfTheRepositorySaysHowEveryVertexShaderIsShifted)
{
    std::string                                           error;
    std::map<Analysis::Recipe::ShaderShiftMode, uint32_t> n_shaders_map;
    Analysis::Recipe::Recipe                              recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::load(std::string(DEMOVRPLAYER_APPS_DIR) + "/recipes/debris.json",
                                                     &recipe,
                                                     &error) ) << error;

    for (const auto& shader : recipe.shader_edit_set.shader_vec)
    {
        ++n_shaders_map[shader.shift_mode];
    }

    EXPECT_EQ(n_shaders_map[Analysis::Recipe::ShaderShiftMode::ALWAYS],
              74u);
    EXPECT_EQ(n_shaders_map[Analysis::Recipe::ShaderShiftMode::BY_PIXEL_SHADER],
              2u);
    EXPECT_EQ(n_shaders_map[Analysis::Recipe::ShaderShiftMode::NEVER],
              3u);

    /* All but the two that make shadow volumes. */
    EXPECT_EQ(recipe.shader_edit_set.position_matrix_map.size(),
              77u);
}

TEST_F(RecipeLoaderTest, TheShaderEditsAreRead)
{
    const std::string        text = get_recipe_text("\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255}, \"shaders\": ["
                                                    "{\"hash\": \"0x0123456789abcdef\", \"shift\": \"by_pixel_shader\", \"note\": \"lit objects\", \"pixel_shaders\": ["
                                                    "{\"hash\": \"0x00000000000000a1\", \"shift\": \"always\"}, {\"hash\": \"0x00000000000000a2\", \"shift\": \"never\", \"note\": \"glow\"}], \"edits\": ["
                                                    "{\"op\": \"replace\", \"at_word\": 8, \"expect\": [\"C00F0000\"], \"words\": [\"800F000B\"], \"note\": \"oPos -> r11\"},"
                                                    "{\"op\": \"insert\", \"at_word\": 14, \"words\": [\"02000001\", \"c00f0000\"], \"note\": \"a move\"}]},"
                                                    "{\"hash\": \"0x0123456789abcdee\", \"shift\": \"never\", \"edits\": []}]},",
                                                    "");
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(text,
                                                     &recipe,
                                                     &error) ) << error;

    const auto& edit_set = recipe.shader_edit_set;

    EXPECT_TRUE(edit_set.is_enabled);
    EXPECT_EQ  (edit_set.format,
                Analysis::Recipe::ShaderFormat::D3D9_BYTECODE);
    EXPECT_EQ  (edit_set.eye_shift_binding.kind,
                Analysis::Recipe::ShaderBindingKind::VS_FLOAT_CONSTANT);
    EXPECT_EQ  (edit_set.eye_shift_binding.index,
                255u);
    ASSERT_EQ  (edit_set.shader_vec.size(),
                2u);

    const auto& shader = edit_set.shader_vec.at(0);

    EXPECT_EQ(shader.code_hash,
              0x0123456789abcdefull);
    EXPECT_EQ(shader.shift_mode,
              Analysis::Recipe::ShaderShiftMode::BY_PIXEL_SHADER);
    EXPECT_EQ(shader.pixel_shader_shift_map,
              (std::map<uint64_t, bool>{{0xa1u, true}, {0xa2u, false} }) );
    ASSERT_EQ(shader.edit_vec.size(),
              2u);
    EXPECT_EQ(shader.edit_vec.at(0).kind,
              Analysis::Recipe::ShaderEditKind::REPLACE);
    EXPECT_EQ(shader.edit_vec.at(0).position,
              8u);
    EXPECT_EQ(shader.edit_vec.at(0).expected_word_vec,
              (std::vector<uint32_t>{0xC00F0000u}) );
    EXPECT_EQ(shader.edit_vec.at(0).word_vec,
              (std::vector<uint32_t>{0x800F000Bu}) );
    EXPECT_EQ(shader.edit_vec.at(1).kind,
              Analysis::Recipe::ShaderEditKind::INSERT);
    EXPECT_EQ(shader.edit_vec.at(1).position,
              14u);
    EXPECT_EQ(shader.edit_vec.at(1).word_vec,
              (std::vector<uint32_t>{0x02000001u, 0xC00F0000u}) );
    EXPECT_EQ(edit_set.shader_vec.at(1).shift_mode,
              Analysis::Recipe::ShaderShiftMode::NEVER);
}

TEST_F(RecipeLoaderTest, ShadersWithoutADepthCanBeHeldToALimitAndMeasured)
{
    const std::string good_limit = "\"near_parallax_limit\": {\"binding\": \"vs_float_constant\", \"register\": 254, \"parallax\": 0.02},";
    const std::string good_marks = "\"limit_near_parallax\": true, \"measure_unwritten_depth\": true,";

    const auto get_text_func = [&](const std::string& in_limit,
                                   const std::string& in_marks)
    {
        const std::string section = "\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255}, " +
                                    in_limit                                                                                                                     +
                                    "\"pixel_shaders\": [{\"hash\": \"0x00000000000000a1\", \"drawn\": \"each_eye\"}],"
                                    "\"shaders\": [{\"hash\": \"0x0123456789abcdef\", "                                                                         +
                                    in_marks                                                                                                                     +
                                    "\"edits\": [{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"00000001\"], \"note\": \"n\"}]}]},";

        return get_recipe_text(section,
                               "");
    };

    const std::string        always = "\"shift\": \"always\",";
    std::string              error;
    const std::string        matrix = "\"camera_matrix\": {\"binding\": \"vs_float_constant\", \"register\": 7, \"layout\": \"rows\"},";
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_text_func(good_limit,
                                                                    always + matrix + good_marks),
                                                     &recipe,
                                                     &error) ) << error;

    EXPECT_TRUE    (recipe.shader_edit_set.near_parallax_limit.is_enabled);
    EXPECT_EQ      (recipe.shader_edit_set.near_parallax_limit.binding.index, 254u);
    EXPECT_FLOAT_EQ(recipe.shader_edit_set.near_parallax_limit.parallax,      0.02f);
    EXPECT_TRUE    (recipe.shader_edit_set.shader_vec.at(0).limits_near_parallax);
    EXPECT_TRUE    (recipe.shader_edit_set.shader_vec.at(0).measures_unwritten_depth);

    /* A recipe that does not name them has neither. */
    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_text_func("",
                                                                    always),
                                                     &recipe,
                                                     &error) ) << error;

    EXPECT_FALSE(recipe.shader_edit_set.near_parallax_limit.is_enabled);
    EXPECT_FALSE(recipe.shader_edit_set.shader_vec.at(0).limits_near_parallax);
    EXPECT_FALSE(recipe.shader_edit_set.shader_vec.at(0).measures_unwritten_depth);

    expect_refused(get_text_func("",
                                 always + matrix + good_marks),
                   "limit_near_parallax: it needs near_parallax_limit");
    expect_refused(get_text_func(good_limit,
                                 always + good_marks),
                   "measure_unwritten_depth: it needs a camera_matrix");
    expect_refused(get_text_func(good_limit,
                                 always + matrix + "\"limit_near_parallax\": 1,"),
                   "limit_near_parallax: expected true or false");
    expect_refused(get_text_func("\"near_parallax_limit\": {\"binding\": \"vs_float_constant\", \"register\": 255, \"parallax\": 0.02},",
                                 always),
                   "the limit has the register of the eye shift");
    expect_refused(get_text_func("\"near_parallax_limit\": {\"binding\": \"vs_float_constant\", \"register\": 254, \"parallax\": 0},",
                                 always),
                   "near_parallax_limit.parallax: expected a number from");
    expect_refused(get_text_func("\"near_parallax_limit\": {\"binding\": \"vs_float_constant\", \"register\": 254},",
                                 always),
                   "binding, parallax and register are all needed");
}

TEST_F(RecipeLoaderTest, ARecipeWithoutShaderEditsHasNone)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;
    const std::string        text = get_recipe_text("",
                                                    "");

    ASSERT_TRUE (Analysis::Recipe::RecipeLoader::parse(text,
                                                      &recipe,
                                                      &error) ) << error;
    EXPECT_FALSE(recipe.shader_edit_set.is_enabled);
}

TEST_F(RecipeLoaderTest, TheMatrixForThePositionIsRead)
{
    const std::string        text = get_recipe_text("\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255}, \"shaders\": ["
                                                    "{\"hash\": \"0x0123456789abcdef\", \"shift\": \"never\", \"edits\": [], \"position_matrix\": {\"binding\": \"vs_float_constant\", \"register\": 4, \"layout\": \"rows\"}},"
                                                    "{\"hash\": \"0x0123456789abcdee\", \"shift\": \"never\", \"edits\": []}]},",
                                                    "");
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(text,
                                                     &recipe,
                                                     &error) ) << error;

    const auto& matrix_map = recipe.shader_edit_set.position_matrix_map;

    ASSERT_EQ(matrix_map.size(),
              1u);
    EXPECT_EQ(matrix_map.begin()->first,
              0x0123456789abcdefull);
    EXPECT_EQ(matrix_map.begin()->second.first_constant,
              4u);
    EXPECT_EQ(matrix_map.begin()->second.layout,
              Analysis::APIDumpAnalysis::ShaderMatrixLayout::ROWS);
}

TEST_F(RecipeLoaderTest, AMatrixForThePositionThatCannotBeUsedIsRefused)
{
    const auto expect_matrix_refused_func = [&](const std::string& in_matrix,
                                                const std::string& in_message_part)
    {
        const std::string section = "\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 20}, \"shaders\": ["
                                    "{\"hash\": \"0x0123456789abcdef\", \"shift\": \"never\", \"edits\": [], \"position_matrix\": " +
                                    in_matrix                                                                                     +
                                    "}]},";
        const std::string text    = get_recipe_text(section,
                                                    "");

        expect_refused(text,
                       in_message_part);
    };

    expect_matrix_refused_func("4",                                                                              "position_matrix: expected an object");
    expect_matrix_refused_func("{\"binding\": \"vs_float_constant\", \"register\": 4}",                          "binding, layout and register are all needed");
    expect_matrix_refused_func("{\"binding\": \"vs_float_constant\", \"register\": 4, \"layout\": \"diagonal\"}", "position_matrix.layout: expected");
    expect_matrix_refused_func("{\"binding\": \"vs_float_constant\", \"register\": 253, \"layout\": \"rows\"}",   "position_matrix.register: a vertex shader has");
    expect_matrix_refused_func("{\"binding\": \"vs_float_constant\", \"register\": 17, \"layout\": \"rows\"}",    "the matrix has the register of the eye shift");
}

TEST_F(RecipeLoaderTest, ShaderEditsThatCannotBeUsedAreRefused)
{
    const std::string good_binding = "{\"binding\": \"vs_float_constant\", \"register\": 255}";
    const std::string good_edit    = "{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"00000001\"], \"note\": \"n\"}";
    const std::string good_replace = "{\"op\": \"replace\", \"at_word\": 4, \"expect\": [\"00000001\", \"00000002\"], \"words\": [], \"note\": \"n\"}";

    const auto expect_set_refused_func = [&](const std::string& in_format,
                                             const std::string& in_binding,
                                             const std::string& in_shaders,
                                             const std::string& in_message_part)
    {
        const std::string section = "\"shader_edits\": {\"format\": " + in_format + ", \"eye_shift\": " + in_binding + ", \"shaders\": [" + in_shaders + "]},";
        const std::string text    = get_recipe_text(section,
                                                    "");

        expect_refused(text,
                       in_message_part);
    };
    const auto expect_edits_refused_func = [&](const std::string& in_shift,
                                               const std::string& in_edits,
                                               const std::string& in_message_part)
    {
        const std::string shader = "{\"hash\": \"0x0123456789abcdef\", \"shift\": \"" + in_shift + "\", \"edits\": [" + in_edits + "]}";

        expect_set_refused_func("\"d3d9_bytecode\"",
                                good_binding,
                                shader,
                                in_message_part);
    };

    const auto expect_pixel_shaders_refused_func = [&](const std::string& in_shift,
                                                       const std::string& in_pixel_shaders,
                                                       const std::string& in_message_part)
    {
        const std::string shader = "{\"hash\": \"0x0123456789abcdef\", \"shift\": \"" + in_shift + "\", \"pixel_shaders\": " + in_pixel_shaders + ", \"edits\": [" + good_edit + "]}";

        expect_set_refused_func("\"d3d9_bytecode\"",
                                good_binding,
                                shader,
                                in_message_part);
    };

    const std::string good_shader = "{\"hash\": \"0x0123456789abcdef\", \"shift\": \"always\", \"edits\": [" + good_edit + "]}";

    expect_set_refused_func("\"glsl\"",          good_binding,                                                    good_shader,                    "shader_edits.format: expected");
    expect_set_refused_func("\"d3d9_bytecode\"", "{\"binding\": \"push_constant\", \"register\": 1}",               good_shader,                    "eye_shift.binding: expected");
    expect_set_refused_func("\"d3d9_bytecode\"", "{\"binding\": \"vs_float_constant\", \"register\": 256}",         good_shader,                    "eye_shift.register: a vertex shader has");
    expect_set_refused_func("\"d3d9_bytecode\"", "{\"binding\": \"vs_float_constant\"}",                          good_shader,                    "binding and register are both needed");
    expect_set_refused_func("\"d3d9_bytecode\"", good_binding,                                                    "",                             "at least one shader");
    expect_set_refused_func("\"d3d9_bytecode\"", good_binding,                                                    good_shader + "," + good_shader, "shaders[1].hash: the shader is in the list already");

    expect_edits_refused_func("sometimes", good_edit,                                                                                   "shaders[0].shift: expected");
    expect_edits_refused_func("always",    "",                                                                                          "edits: the list is empty");
    expect_edits_refused_func("never",     good_edit,                                                                                   "has no edits");
    expect_edits_refused_func("always",    "{\"op\": \"move\", \"at_word\": 4, \"words\": [], \"note\": \"n\"}",                            "edits[0].op: expected");
    expect_edits_refused_func("always",    "{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"00000001\"], \"note\": \"\"}",                 "edits[0].note: expected");
    expect_edits_refused_func("always",    "{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"00000001\"]}",                               "at_word, note, op and words are all needed");
    expect_edits_refused_func("always",    "{\"op\": \"insert\", \"at_word\": 4, \"words\": [], \"note\": \"n\"}",                          "nothing would be inserted");
    expect_edits_refused_func("always",    "{\"op\": \"insert\", \"at_word\": 4, \"expect\": [], \"words\": [\"00000001\"], \"note\": \"n\"}", "only replace has it");
    expect_edits_refused_func("always",    "{\"op\": \"replace\", \"at_word\": 4, \"words\": [], \"note\": \"n\"}",                         "expect is missing");
    expect_edits_refused_func("always",    "{\"op\": \"replace\", \"at_word\": 4, \"expect\": [], \"words\": [], \"note\": \"n\"}",         "nothing would be replaced");
    expect_edits_refused_func("always",    "{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"0x000001\"], \"note\": \"n\"}",                "words[0]: expected a word");
    expect_edits_refused_func("always",    "{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"1\"], \"note\": \"n\"}",                       "words[0]: expected a word");
    expect_edits_refused_func("always",    good_edit + "," + good_edit,                                                                 "edits[1].at_word: the edits must be in ascending order");
    expect_edits_refused_func("always",    good_replace + ",{\"op\": \"insert\", \"at_word\": 5, \"words\": [\"00000001\"], \"note\": \"n\"}", "edits[1].at_word: the edits must be in ascending order");

    const std::string flat_shader    = "{\"hash\": \"0x00000000000000a2\", \"shift\": \"never\"}";
    const std::string shifted_shader = "{\"hash\": \"0x00000000000000a1\", \"shift\": \"always\"}";

    expect_edits_refused_func        ("by_pixel_shader", good_edit,                                                             "pixel_shaders: a shader with the shift");
    expect_pixel_shaders_refused_func("always",          "[" + shifted_shader + "," + flat_shader + "]",                        "pixel_shaders: a shader with the shift");
    expect_pixel_shaders_refused_func("by_pixel_shader", "{}",                                                                  "pixel_shaders: expected an array");
    expect_pixel_shaders_refused_func("by_pixel_shader", "[]",                                                                  "one that is not");
    expect_pixel_shaders_refused_func("by_pixel_shader", "[" + shifted_shader + "]",                                            "one that is not");
    expect_pixel_shaders_refused_func("by_pixel_shader", "[4]",                                                                 "pixel_shaders[0]: expected an object");
    expect_pixel_shaders_refused_func("by_pixel_shader", "[{\"hash\": \"0x00000000000000a1\"}]",                                "hash and shift are both needed");
    expect_pixel_shaders_refused_func("by_pixel_shader", "[{\"hash\": \"0x00000000000000a1\", \"shift\": \"by_pixel_shader\"}]", "pixel_shaders[0].shift: expected");
    expect_pixel_shaders_refused_func("by_pixel_shader", "[" + shifted_shader + "," + shifted_shader + "]",                     "pixel_shaders[1].hash: the pixel shader is in the list already");
}

TEST_F(RecipeLoaderTest, ThePixelShadersAreRead)
{
    const std::string        text = get_recipe_text("\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255},"
                                                    "\"pixel_eye_shift\": {\"binding\": \"ps_float_constant\", \"register\": 223}, \"pixel_shaders\": ["
                                                    "{\"hash\": \"0x00000000000000a1\", \"drawn\": \"once\", \"fills_target\": true, \"note\": \"a step of the simulation\"},"
                                                    "{\"hash\": \"0x00000000000000a3\", \"drawn\": \"each_eye\", \"target_size\": \"fixed\", \"note\": \"the glow\","
                                                    "\"target_exceptions\": [{\"width\": 1280, \"height\": 720, \"format\": 21, \"depth_format\": 0, \"drawn\": \"once\", \"target_size\": \"follows_picture\"}]},"
                                                    "{\"hash\": \"0x00000000000000a2\", \"drawn\": \"each_eye\", \"edits\": [{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"00000001\"], \"note\": \"n\"}],"
                                                    "\"target_exceptions\": [{\"width\": 512, \"height\": 256, \"format\": 21, \"depth_format\": 75, \"drawn\": \"once\", \"shift\": \"never\", \"note\": \"a card\"}]}],"
                                                    "\"shaders\": [{\"hash\": \"0x0123456789abcdef\", \"shift\": \"never\", \"edits\": []}]},",
                                                    "");
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(text,
                                                     &recipe,
                                                     &error) ) << error;

    const auto& edit_set = recipe.shader_edit_set;

    EXPECT_EQ(edit_set.pixel_eye_shift_binding.index,
              223u);
    EXPECT_EQ(edit_set.pixel_eye_shift_binding.kind,
              Analysis::Recipe::ShaderBindingKind::PS_FLOAT_CONSTANT);
    ASSERT_EQ(edit_set.pixel_shader_vec.size(),
              3u);

    const auto& simulation_shader = edit_set.pixel_shader_vec.at(0);
    const auto& glow_shader       = edit_set.pixel_shader_vec.at(1);
    const auto& edited_shader     = edit_set.pixel_shader_vec.at(2);

    /* Without a size, what is made once keeps its own, and what is made for each eye is a part of the picture. */
    EXPECT_EQ(simulation_shader.resolution_mode,
              Analysis::Recipe::ResolutionMode::FIXED);
    EXPECT_EQ(edited_shader.resolution_mode,
              Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    EXPECT_EQ(edited_shader.target_exception_vec.at(0).resolution_mode,
              Analysis::Recipe::ResolutionMode::FIXED);
    EXPECT_EQ(glow_shader.resolution_mode,
              Analysis::Recipe::ResolutionMode::FIXED);
    EXPECT_EQ(glow_shader.target_exception_vec.at(0).resolution_mode,
              Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);

    EXPECT_EQ  (simulation_shader.code_hash,
                0xa1u);
    EXPECT_EQ  (simulation_shader.draw_mode,
                Analysis::Recipe::EyeDrawMode::ONCE);
    EXPECT_TRUE(simulation_shader.edit_vec.empty() );
    EXPECT_TRUE(simulation_shader.is_target_filled);
    EXPECT_TRUE(simulation_shader.target_exception_vec.empty() );

    EXPECT_EQ  (edited_shader.draw_mode,
                Analysis::Recipe::EyeDrawMode::EACH_EYE);
    EXPECT_EQ  (edited_shader.edit_vec.size(),
                1u);
    EXPECT_FALSE(edited_shader.is_target_filled);
    ASSERT_EQ   (edited_shader.target_exception_vec.size(),
                 1u);

    const auto& target_exception = edited_shader.target_exception_vec.at(0);

    EXPECT_EQ  (target_exception.draw_mode,
                Analysis::Recipe::EyeDrawMode::ONCE);
    EXPECT_TRUE(target_exception.is_shift_suppressed);
    EXPECT_EQ  (target_exception.target.depth_format,
                75u);
    EXPECT_EQ  (target_exception.target.format,
                21u);
    EXPECT_EQ  (target_exception.target.height,
                256u);
    EXPECT_EQ  (target_exception.target.width,
                512u);
}

TEST_F(RecipeLoaderTest, PixelShadersThatCannotBeUsedAreRefused)
{
    const std::string binding   = "\"pixel_eye_shift\": {\"binding\": \"ps_float_constant\", \"register\": 100},";
    const std::string edited    = "{\"hash\": \"0x00000000000000a2\", \"drawn\": \"each_eye\", \"edits\": [{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"00000001\"], \"note\": \"n\"}]}";
    const std::string exception = "{\"width\": 512, \"height\": 256, \"format\": 21, \"depth_format\": 75, \"drawn\": \"each_eye\"}";
    const std::string once      = "{\"hash\": \"0x00000000000000a1\", \"drawn\": \"once\"}";

    const auto expect_list_refused_func = [&](const std::string& in_binding,
                                              const std::string& in_pixel_shaders,
                                              const std::string& in_message_part)
    {
        const std::string section = "\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255}," +
                                    in_binding                                                                                                                  +
                                    "\"pixel_shaders\": "                                                                                                       +
                                    in_pixel_shaders                                                                                                            +
                                    ", \"shaders\": [{\"hash\": \"0x0123456789abcdef\", \"shift\": \"by_pixel_shader\", \"pixel_shaders\": ["                   +
                                    "{\"hash\": \"0x00000000000000a1\", \"shift\": \"never\"}, {\"hash\": \"0x00000000000000a2\", \"shift\": \"always\"}],"     +
                                    "\"edits\": [{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"00000001\"], \"note\": \"n\"}]}]},";
        const std::string text    = get_recipe_text(section,
                                                    "");

        expect_refused(text,
                       in_message_part);
    };
    const auto expect_exceptions_refused_func = [&](const std::string& in_exceptions,
                                                    const std::string& in_message_part)
    {
        const std::string pixel_shaders = "[{\"hash\": \"0x00000000000000a1\", \"drawn\": \"once\", \"target_exceptions\": " +
                                          in_exceptions                                                                      +
                                          "}]";

        expect_list_refused_func("",
                                 pixel_shaders,
                                 in_message_part);
    };

    expect_list_refused_func("",      "[]",                                                        "at least one pixel shader");
    expect_list_refused_func("",      "[4]",                                                       "pixel_shaders[0]: expected an object");
    expect_list_refused_func("",      "[{\"drawn\": \"once\"}]",                                   "hash is missing");
    expect_list_refused_func("",      "[{\"hash\": \"0x00000000000000a1\"}]",                      "drawn is missing");
    expect_list_refused_func("",      "[{\"hash\": \"0x00000000000000a1\", \"drawn\": \"twice\"}]", "drawn: expected");
    expect_list_refused_func("",      "[{\"hash\": \"0x00000000000000a1\", \"drawn\": \"once\", \"fills_target\": 1}]", "fills_target: expected true or false");
    expect_list_refused_func("",      "[" + once + "," + once + "]",                               "pixel_shaders[1].hash: the pixel shader is in the list already");
    expect_list_refused_func("",      "[" + once + "]",                                            "a pixel shader is not in the list");
    expect_list_refused_func("",      "[" + once + "," + edited + "]",                             "pixel_eye_shift: a list with an edited pixel shader needs it");
    expect_list_refused_func(binding, "[" + once + "]",                                            "pixel_eye_shift: a list with an edited pixel shader needs it");

    expect_list_refused_func("\"pixel_eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 100},", "[" + once + "," + edited + "]", "pixel_eye_shift.binding: expected \"ps_float_constant\"");
    expect_list_refused_func("\"pixel_eye_shift\": {\"binding\": \"ps_float_constant\", \"register\": 224},", "[" + once + "," + edited + "]", "pixel_eye_shift.register: a pixel shader has");

    expect_list_refused_func("", "[{\"hash\": \"0x00000000000000a1\", \"drawn\": \"once\", \"target_size\": \"larger\"}]", "pixel_shaders[0].target_size: expected");

    expect_exceptions_refused_func("[{\"width\": 512, \"height\": 256, \"format\": 21, \"depth_format\": 75, \"drawn\": \"once\", \"target_size\": \"fixed\"}]", "nothing is different");
    expect_exceptions_refused_func("[{\"width\": 512, \"height\": 256, \"format\": 21, \"depth_format\": 75, \"drawn\": \"once\", \"target_size\": 2}]",         "target_exceptions[0].target_size: expected");
    expect_exceptions_refused_func("{}",                                                                                                                "target_exceptions: expected an array");
    expect_exceptions_refused_func("[{\"width\": 512, \"height\": 256, \"format\": 21, \"drawn\": \"each_eye\"}]",                                      "target_exceptions[0].depth_format is missing");
    expect_exceptions_refused_func("[{\"width\": 512, \"height\": 256, \"format\": 21, \"depth_format\": 75, \"drawn\": \"once\"}]",                    "nothing is different");
    expect_exceptions_refused_func("[{\"width\": 512, \"height\": 256, \"format\": 21, \"depth_format\": 75, \"drawn\": \"once\", \"shift\": \"always\"}]", "target_exceptions[0].shift: expected");
    expect_exceptions_refused_func("[" + exception + "," + exception + "]",                                                                             "target_exceptions[1]: the target is in the list already");
}

TEST_F(RecipeLoaderTest, WhatAPixelShaderGetsItsShiftByIsRead)
{
    const std::string        text = get_shader_edits_text("{\"binding\": \"vs_float_constant\", \"register\": 16, \"layout\": \"rows\"}",
                                                          "{\"from_shader\": \"0x00000000000000a1\", \"binding\": \"ps_float_constant\", \"register\": 8, \"components\": [\"w\", \"x\"]}",
                                                          "[{\"binding\": \"ps_float_constant\", \"register\": 14, \"component\": \"y\", \"below\": -0.5, \"note\": \"swaps\"}]");
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(text,
                                                     &recipe,
                                                     &error) ) << error;

    const auto& edit_set = recipe.shader_edit_set;

    EXPECT_TRUE(edit_set.position_matrix_map.empty() );
    ASSERT_EQ  (edit_set.camera_matrix_map.count(0x0123456789abcdefull),                 1u);
    EXPECT_EQ  (edit_set.camera_matrix_map.at   (0x0123456789abcdefull).first_constant, 16u);
    ASSERT_EQ  (edit_set.pixel_shader_vec.size(),                                        2u);

    const auto& pixel_shader = edit_set.pixel_shader_vec.at(1);

    EXPECT_FALSE(edit_set.pixel_shader_vec.at(0).flat_depth.is_enabled);
    EXPECT_TRUE (pixel_shader.flat_depth.is_enabled);
    EXPECT_EQ   (pixel_shader.flat_depth.binding.index,      8u);
    EXPECT_EQ   (pixel_shader.flat_depth.component_vec,      (std::vector<uint32_t>{3, 0}) );
    EXPECT_EQ   (pixel_shader.flat_depth.source_shader_hash, 0xa1u);

    ASSERT_EQ(pixel_shader.same_picture_condition_vec.size(),                       1u);
    EXPECT_EQ(pixel_shader.same_picture_condition_vec.at(0).component.binding.index, 14u);
    EXPECT_EQ(pixel_shader.same_picture_condition_vec.at(0).component.component,     1u);
    EXPECT_EQ(pixel_shader.same_picture_condition_vec.at(0).limit,                   -0.5f);
}

TEST_F(RecipeLoaderTest, WhatAPixelShaderCannotGetItsShiftByIsRefused)
{
    const std::string good_condition = "[{\"binding\": \"ps_float_constant\", \"register\": 14, \"component\": \"y\", \"below\": 0}]";
    const std::string good_depth     = "{\"from_shader\": \"0x00000000000000a1\", \"binding\": \"ps_float_constant\", \"register\": 8, \"components\": [\"w\"]}";
    const std::string good_matrix    = "{\"binding\": \"vs_float_constant\", \"register\": 16, \"layout\": \"rows\"}";

    const auto expect_condition_refused_func = [&](const std::string& in_condition,
                                                   const std::string& in_message_part)
    {
        expect_refused(get_shader_edits_text(good_matrix, good_depth, in_condition),
                       in_message_part);
    };
    const auto expect_depth_refused_func     = [&](const std::string& in_depth,
                                                   const std::string& in_message_part)
    {
        expect_refused(get_shader_edits_text(good_matrix, in_depth, good_condition),
                       in_message_part);
    };

    expect_refused(get_shader_edits_text("{\"binding\": \"vs_float_constant\", \"register\": 252, \"layout\": \"rows\"}", good_depth, good_condition),
                   "camera_matrix.register: the matrix has the register of the eye shift");

    expect_condition_refused_func("[]",                                                                                                     "at least one condition");
    expect_condition_refused_func("[4]",                                                                                                    "same_picture_when[0]: expected an object");
    expect_condition_refused_func("[{\"binding\": \"ps_float_constant\", \"register\": 14, \"component\": \"y\"}]",                         "all needed");
    expect_condition_refused_func("[{\"binding\": \"ps_float_constant\", \"register\": 14, \"component\": \"xy\", \"below\": 0}]",          "component: expected");
    expect_condition_refused_func("[{\"binding\": \"ps_float_constant\", \"register\": 14, \"component\": \"y\", \"below\": \"0\"}]",       "below: expected a number");
    expect_condition_refused_func("[{\"binding\": \"ps_float_constant\", \"register\": 224, \"component\": \"y\", \"below\": 0}]",          "a pixel shader has");

    expect_depth_refused_func("4",                                                                                                                                      "flat_depth: expected an object");
    expect_depth_refused_func("{\"binding\": \"ps_float_constant\", \"register\": 8, \"components\": [\"w\"]}",                                                         "all needed");
    expect_depth_refused_func("{\"from_shader\": \"0x00000000000000a9\", \"binding\": \"ps_float_constant\", \"register\": 8, \"components\": [\"w\"]}",                "from_shader of a flat_depth is not in the list");
    expect_depth_refused_func("{\"from_shader\": \"0x00000000000000a1\", \"binding\": \"ps_float_constant\", \"register\": 8, \"components\": []}",                     "at least one component");
}

TEST_F(RecipeLoaderTest, WhatDependsOnTheSizeOfThePictureIsRead)
{
    const auto parse_func = [&](const std::string& in_pixel_shader_part,
                                const std::string& in_vertex_shader_part)
    {
        const std::string section = "\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255}, \"pixel_shaders\": [" +
                                    std::string("{\"hash\": \"0x00000000000000a1\", ")                                                                                             +
                                    in_pixel_shader_part                                                                                                                           +
                                    "}], \"shaders\": [{\"hash\": \"0x0123456789abcdef\", \"shift\": \"never\", \"edits\": []"                                                     +
                                    in_vertex_shader_part                                                                                                                          +
                                    "}]},";

        return get_recipe_text(section,
                               "");
    };
    const auto pixel_inputs_func = [&](const std::string& in_inputs)
    {
        return parse_func("\"drawn\": \"each_eye\", \"resolution_inputs\": " + in_inputs,
                          "");
    };

    const std::string pixel_input  = "{\"binding\": \"ps_float_constant\", \"register\": 7, \"components\": [\"x\", \"y\"], \"change\": \"divide\", \"note\": \"half a pixel\"}";
    const std::string vertex_input = "{\"binding\": \"vs_float_constant\", \"register\": 10, \"components\": [\"x\"], \"change\": \"multiply\"}";

    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(parse_func("\"drawn\": \"each_eye\", \"resolution_inputs\": [" + pixel_input + "]",
                                                                 ", \"resolution_inputs\": [" + vertex_input + "]"),
                                                     &recipe,
                                                     &error) ) << error;

    const auto& pixel_input_vec  = recipe.shader_edit_set.pixel_shader_vec.at(0).resolution_input_vec;
    const auto& vertex_input_vec = recipe.shader_edit_set.shader_vec.at      (0).resolution_input_vec;

    ASSERT_EQ(pixel_input_vec.size(),               1u);
    EXPECT_EQ(pixel_input_vec.at(0).binding.index,  7u);
    EXPECT_EQ(pixel_input_vec.at(0).binding.kind,   Analysis::Recipe::ShaderBindingKind::PS_FLOAT_CONSTANT);
    EXPECT_EQ(pixel_input_vec.at(0).component_vec,  (std::vector<uint32_t>{0, 1}) );
    EXPECT_EQ(pixel_input_vec.at(0).scaling,        Analysis::Recipe::ResolutionScaling::DIVIDED);
    ASSERT_EQ(vertex_input_vec.size(),              1u);
    EXPECT_EQ(vertex_input_vec.at(0).binding.index, 10u);
    EXPECT_EQ(vertex_input_vec.at(0).binding.kind,  Analysis::Recipe::ShaderBindingKind::VS_FLOAT_CONSTANT);
    EXPECT_EQ(vertex_input_vec.at(0).scaling,       Analysis::Recipe::ResolutionScaling::MULTIPLIED);

    expect_refused(pixel_inputs_func("[]"),                                                                                                      "at least one input");
    expect_refused(pixel_inputs_func("[4]"),                                                                                                     "resolution_inputs[0]: expected an object");
    expect_refused(pixel_inputs_func("[" + vertex_input + "]"),                                                                                  "binding: expected \"ps_float_constant\"");
    expect_refused(pixel_inputs_func("[" + pixel_input + "," + pixel_input + "]"),                                                               "resolution_inputs[1].components: a component of the register is in the list already");
    expect_refused(pixel_inputs_func("[{\"binding\": \"ps_float_constant\", \"register\": 7, \"components\": [\"x\"]}]"),                        "all needed");
    expect_refused(pixel_inputs_func("[{\"binding\": \"ps_float_constant\", \"register\": 7, \"components\": [\"x\"], \"change\": \"add\"}]"),   "change: expected");
    expect_refused(pixel_inputs_func("[{\"binding\": \"ps_float_constant\", \"register\": 7, \"components\": [], \"change\": \"divide\"}]"),     "at least one component");
    expect_refused(pixel_inputs_func("[{\"binding\": \"ps_float_constant\", \"register\": 7, \"components\": [\"x\", \"x\"], \"change\": \"divide\"}]"), "is in the list already");

    expect_refused(parse_func("\"drawn\": \"once\", \"resolution_inputs\": [" + pixel_input + "]",
                              ""),
                   "never made larger");
    expect_refused(parse_func("\"drawn\": \"each_eye\"",
                              ", \"resolution_inputs\": [{\"binding\": \"vs_float_constant\", \"register\": 255, \"components\": [\"x\"], \"change\": \"divide\"}]"),
                   "the register that the shift is in");

    /* Without the list of pixel shaders, nothing says which draws are larger. */
    expect_refused(get_recipe_text("\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255}, \"shaders\": ["
                                   "{\"hash\": \"0x0123456789abcdef\", \"shift\": \"never\", \"edits\": [], \"resolution_inputs\": [" + vertex_input + "]}]},",
                                   ""),
                   "needs the list pixel_shaders");
}

TEST_F(RecipeLoaderTest, TheResolutionSectionIsRead)
{
    const std::string        text = get_recipe_text("\"resolution\": {\"asked_width\": 1024, \"asked_height\": 768, \"picture_areas\": ["
                                                    "{\"x\": 1, \"y\": 2, \"width\": 3, \"height\": 4, \"mode\": \"fixed\", \"note\": \"a corner\"}], \"render_textures\": ["
                                                    "{\"width\": 5, \"height\": 6, \"format\": 21, \"mode\": \"follows_picture\"}]},",
                                                    "");
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(text,
                                                     &recipe,
                                                     &error) ) << error;

    const auto& resolution = recipe.picture_resolution;

    EXPECT_TRUE(resolution.is_enabled);
    EXPECT_EQ  (resolution.asked_height, 768u);
    EXPECT_EQ  (resolution.asked_width,  1024u);

    ASSERT_EQ(resolution.area_vec.size(),              1u);
    EXPECT_EQ(resolution.area_vec.at(0).height,        4u);
    EXPECT_EQ(resolution.area_vec.at(0).mode,          Analysis::Recipe::ResolutionMode::FIXED);
    EXPECT_EQ(resolution.area_vec.at(0).width,         3u);
    EXPECT_EQ(resolution.area_vec.at(0).x,             1u);
    EXPECT_EQ(resolution.area_vec.at(0).y,             2u);

    ASSERT_EQ(resolution.render_texture_vec.size(),       1u);
    EXPECT_EQ(resolution.render_texture_vec.at(0).format, 21u);
    EXPECT_EQ(resolution.render_texture_vec.at(0).height, 6u);
    EXPECT_EQ(resolution.render_texture_vec.at(0).mode,   Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    EXPECT_EQ(resolution.render_texture_vec.at(0).width,  5u);
}

TEST_F(RecipeLoaderTest, AResolutionSectionThatCannotBeUsedIsRefused)
{
    const std::string good_area    = "{\"x\": 1, \"y\": 2, \"width\": 3, \"height\": 4, \"mode\": \"fixed\"}";
    const std::string good_texture = "{\"width\": 5, \"height\": 6, \"format\": 21, \"mode\": \"fixed\"}";

    const auto expect_section_refused_func = [&](const std::string& in_width,
                                                 const std::string& in_areas,
                                                 const std::string& in_textures,
                                                 const std::string& in_message_part)
    {
        const std::string section = "\"resolution\": {\"asked_width\": " + in_width + ", \"asked_height\": 768, \"picture_areas\": [" + in_areas + "], \"render_textures\": [" + in_textures + "]},";
        const std::string text    = get_recipe_text(section,
                                                    "");

        expect_refused(text,
                       in_message_part);
    };

    expect_section_refused_func("0",    good_area,                                                                      good_texture,                                                   "must not be 0");
    expect_section_refused_func("1024", good_area + "," + good_area,                                                    good_texture,                                                   "picture_areas[1]: the area is in the list already");
    expect_section_refused_func("1024", "{\"x\": 1, \"y\": 2, \"width\": 3, \"mode\": \"fixed\"}",                      good_texture,                                                   "picture_areas[0].height is missing");
    expect_section_refused_func("1024", "{\"x\": 1, \"y\": 2, \"width\": 3, \"height\": 4, \"mode\": \"larger\"}",      good_texture,                                                   "picture_areas[0].mode: expected");
    expect_section_refused_func("1024", good_area,                                                                      good_texture + "," + good_texture,                              "render_textures[1]: the texture is in the list already");
    expect_section_refused_func("1024", good_area,                                                                      "{\"width\": 5, \"height\": 6, \"mode\": \"fixed\"}",           "render_textures[0].format is missing");
}

TEST_F(RecipeLoaderTest, AShaderThatIsNeverShiftedCanHaveEditsForThePixelAlignment)
{
    const auto get_text_func = [&](const std::string& in_mode)
    {
        const std::string shader  = "{\"hash\": \"0x0123456789abcdef\", \"shift\": \"never\", \"pixel_alignment\": \"" + in_mode + "\", \"edits\": [{\"op\": \"insert\", \"at_word\": 4, \"words\": [\"00000001\"], \"note\": \"n\"}]}";
        const std::string section = "\"shader_edits\": {\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255}, \"shaders\": [" + shader + "]},";

        return get_recipe_text(section,
                               "");
    };

    std::string              error;
    const std::string        good_text = get_text_func("every_draw");
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(good_text,
                                                     &recipe,
                                                     &error) ) << error;
    EXPECT_EQ  (recipe.shader_edit_set.shader_vec.at(0).pixel_alignment_mode,
                Analysis::Recipe::PixelAlignmentMode::EVERY_DRAW);
    EXPECT_EQ  (recipe.shader_edit_set.shader_vec.at(0).edit_vec.size(),
                1u);

    expect_refused(get_text_func("sometimes"),
                   "pixel_alignment: expected");
}


TEST_F(RecipeLoaderTest, TheChangeThatAProgramNeedsIsRead)
{
    const std::string        first_hash = std::string(64,
                                                      'a');
    const std::string        last_hash  = std::string(64,
                                                      'b');
    const std::string        hash_text  = "\"sha256\": \""         +
                                          first_hash               +
                                          "\", \"patched_sha256\": \"" +
                                          last_hash                +
                                          "\"";
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    const auto get_text_func = [this, hash_text](const std::string& in_edits)
    {
        return get_recipe_text("\"executable_patch\": {" + hash_text + ", \"edits\": " + in_edits + "},",
                               "");
    };

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;
    EXPECT_TRUE(recipe.executable_patch.edit_vec.empty() );

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_text_func("[{\"at_byte\": 278, \"expect\": [\"0F\", \"01\"], \"bytes\": [\"2f\", \"FF\"], \"note\": \"why\"}]"),
                                                      &recipe,
                                                      &error) ) << error;
    ASSERT_EQ  (recipe.executable_patch.edit_vec.size(),
                1u);
    EXPECT_EQ  (recipe.executable_patch.edit_vec.at(0).n_first_byte,
                278u);
    EXPECT_EQ  (recipe.executable_patch.edit_vec.at(0).expected_u8_vec,
                (std::vector<uint8_t>{0x0F, 0x01}) );
    EXPECT_EQ  (recipe.executable_patch.edit_vec.at(0).new_u8_vec,
                (std::vector<uint8_t>{0x2F, 0xFF}) );
    EXPECT_EQ  (recipe.executable_patch.original_sha256_hex,
                first_hash);
    EXPECT_EQ  (recipe.executable_patch.patched_sha256_hex,
                last_hash);

    expect_refused(get_text_func("[]"),
                   "executable_patch.edits");
    expect_refused(get_text_func("[{\"expect\": [\"0F\"], \"bytes\": [\"2F\"]}]"),
                   "executable_patch.edits[0].at_byte");
    expect_refused(get_text_func("[{\"at_byte\": 1, \"bytes\": [\"2F\"]}]"),
                   "executable_patch.edits[0].expect");
    expect_refused(get_text_func("[{\"at_byte\": 1, \"expect\": [\"0F\"], \"bytes\": [\"2G\"]}]"),
                   "executable_patch.edits[0].bytes");
    expect_refused(get_text_func("[{\"at_byte\": 1, \"expect\": [\"0F\"], \"bytes\": [47]}]"),
                   "executable_patch.edits[0].bytes");
    expect_refused(get_text_func("[{\"at_byte\": 1, \"expect\": [\"0F\"], \"bytes\": [\"2F\", \"00\"]}]"),
                   "as many bytes");
    expect_refused(get_text_func("[{\"at_byte\": 1, \"expect\": [\"0F\"], \"bytes\": [\"2F\"], \"size\": 1}]"),
                   "executable_patch.edits[0]");
    expect_refused(get_recipe_text("\"executable_patch\": {\"sha256\": \"" + first_hash + "\", \"edits\": []},",
                                   ""),
                   "executable_patch.patched_sha256");
    expect_refused(get_recipe_text("\"executable_patch\": {\"sha256\": \"ABC\"},",
                                   ""),
                   "executable_patch.sha256");
}

TEST_F(RecipeLoaderTest, TheEndOfAnApplicationThatNeverClosesIsRead)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;
    EXPECT_EQ  (recipe.finish_condition.for_n_seconds,
                0u);

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"finished_when\": {\"most_draws\": 1, \"for_seconds\": 3},",
                                                                       ""),
                                                      &recipe,
                                                      &error) ) << error;
    EXPECT_EQ  (recipe.finish_condition.for_n_seconds,
                3u);
    EXPECT_EQ  (recipe.finish_condition.n_draws_max,
                1u);

    expect_refused(get_recipe_text("\"finished_when\": {\"most_draws\": 1},",
                                   ""),
                   "finished_when.for_seconds");
    expect_refused(get_recipe_text("\"finished_when\": {\"for_seconds\": 3},",
                                   ""),
                   "finished_when.most_draws");
    expect_refused(get_recipe_text("\"finished_when\": {\"most_draws\": 1, \"for_seconds\": 0},",
                                   ""),
                   "finished_when.for_seconds");
    expect_refused(get_recipe_text("\"finished_when\": {\"most_draws\": 1, \"for_seconds\": 3, \"frames\": 2},",
                                   ""),
                   "finished_when");
}

TEST_F(RecipeLoaderTest, TheDependenciesAreNamesOfFiles)
{
    Analysis::Recipe::Recipe recipe;
    std::string              error;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(get_recipe_text("\"dependencies\": [\"a.dll\", \"b.dll\"],",
                                                                      ""),
                                                     &recipe,
                                                     &error) ) << error;
    EXPECT_EQ  (recipe.dependency_vec,
                (std::vector<std::string>{"a.dll", "b.dll"}) );

    for (const char* dependencies : {"[]", "[\"\"]", "[1]", "\"a.dll\"", "[\"x/a.dll\"]"})
    {
        const std::string section = "\"dependencies\": " +
                                    std::string(dependencies) +
                                    ",";

        expect_refused(get_recipe_text(section,
                                       ""),
                       "names of files");
    }
}
