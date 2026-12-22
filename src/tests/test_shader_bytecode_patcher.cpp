/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Tests for ShaderBytecodePatcher: the edits land where they say, positions are those of the code before any edit, and code that is not what the edits expect
 * is refused.
 */
#include <gtest/gtest.h>
#include "analysis/recipe/recipe_loader.h"
#include "analysis/recipe/shader_bytecode_patcher.h"

namespace
{
    typedef std::vector<uint32_t> WordVector;

    /* vs_2_0; dcl_position v0; m4x4 oPos, v0, c0 */
    const WordVector CODE_WORD_VEC =
    {
        0xFFFE0200u,
        0x0200001Fu, 0x80000000u, 0x900F0000u,
        0x03000014u, 0xC00F0000u, 0x90E40000u, 0xA0E40000u,
        0x0000FFFFu
    };

    Analysis::Recipe::ShaderEdit make_insert(const uint32_t&   in_position,
                                             const WordVector& in_word_vec)
    {
        Analysis::Recipe::ShaderEdit result;

        result.kind     = Analysis::Recipe::ShaderEditKind::INSERT;
        result.position = in_position;
        result.word_vec = in_word_vec;

        return result;
    }

    Analysis::Recipe::ShaderEdit make_replace(const uint32_t&   in_position,
                                              const WordVector& in_expected_word_vec,
                                              const WordVector& in_word_vec)
    {
        Analysis::Recipe::ShaderEdit result;

        result.expected_word_vec = in_expected_word_vec;
        result.kind              = Analysis::Recipe::ShaderEditKind::REPLACE;
        result.position          = in_position;
        result.word_vec          = in_word_vec;

        return result;
    }

    void expect_refused(const std::vector<Analysis::Recipe::ShaderEdit>& in_edit_vec,
                        const std::string&                               in_message_part)
    {
        std::string error;
        WordVector  patched_word_vec;

        EXPECT_FALSE(Analysis::Recipe::ShaderBytecodePatcher::patch(CODE_WORD_VEC,
                                                                    in_edit_vec,
                                                                   &patched_word_vec,
                                                                   &error) );
        EXPECT_NE   (error.find(in_message_part),
                     std::string::npos) << error;
    }
}

TEST(ShaderBytecodePatcher, WithoutEditsTheCodeStaysAsItIs)
{
    std::string error;
    WordVector  patched_word_vec = {1, 2, 3};

    ASSERT_TRUE(Analysis::Recipe::ShaderBytecodePatcher::patch(CODE_WORD_VEC,
                                                               {},
                                                              &patched_word_vec,
                                                              &error) ) << error;
    EXPECT_EQ  (patched_word_vec,
                CODE_WORD_VEC);
}

TEST(ShaderBytecodePatcher, PositionsAreThoseOfTheCodeBeforeAnyEdit)
{
    std::string error;
    WordVector  patched_word_vec;

    ASSERT_TRUE(Analysis::Recipe::ShaderBytecodePatcher::patch(CODE_WORD_VEC,
                                                               {make_insert (1, {0xAAAAAAAAu, 0xBBBBBBBBu}),
                                                                make_replace(5, {0xC00F0000u}, {0x800F000Bu}),
                                                                make_insert (8, {0xCCCCCCCCu})},
                                                              &patched_word_vec,
                                                              &error) ) << error;
    EXPECT_EQ  (patched_word_vec,
                (WordVector{0xFFFE0200u,
                            0xAAAAAAAAu, 0xBBBBBBBBu,
                            0x0200001Fu, 0x80000000u, 0x900F0000u,
                            0x03000014u, 0x800F000Bu, 0x90E40000u, 0xA0E40000u,
                            0xCCCCCCCCu,
                            0x0000FFFFu}) );
}

TEST(ShaderBytecodePatcher, WordsCanBeReplacedByMoreByFewerAndByNone)
{
    std::string error;
    WordVector  patched_word_vec;

    ASSERT_TRUE(Analysis::Recipe::ShaderBytecodePatcher::patch(CODE_WORD_VEC,
                                                               {make_replace(0, {0xFFFE0200u}, {1, 2, 3}),
                                                                make_replace(1, {0x0200001Fu, 0x80000000u, 0x900F0000u}, {}),
                                                                make_replace(4, {0x03000014u, 0xC00F0000u, 0x90E40000u, 0xA0E40000u, 0x0000FFFFu}, {4})},
                                                              &patched_word_vec,
                                                              &error) ) << error;
    EXPECT_EQ  (patched_word_vec,
                (WordVector{1, 2, 3, 4}) );
}

TEST(ShaderBytecodePatcher, WordsCanBeInsertedAtTheVeryStartAndTheVeryEnd)
{
    std::string error;
    WordVector  expected_word_vec = CODE_WORD_VEC;
    WordVector  patched_word_vec;

    expected_word_vec.insert   (expected_word_vec.begin(),
                                7);
    expected_word_vec.push_back(8);

    ASSERT_TRUE(Analysis::Recipe::ShaderBytecodePatcher::patch(CODE_WORD_VEC,
                                                               {make_insert(0, {7}),
                                                                make_insert(static_cast<uint32_t>(CODE_WORD_VEC.size() ), {8})},
                                                              &patched_word_vec,
                                                              &error) ) << error;
    EXPECT_EQ  (patched_word_vec,
                expected_word_vec);
}

TEST(ShaderBytecodePatcher, CodeThatIsNotWhatTheEditsExpectIsRefused)
{
    expect_refused({make_replace(4, {0xC00F0000u}, {0x800F000Bu})},
                   "does not have the words that the edit at word 4 expects");
    expect_refused({make_replace(5, {0xC00F0000u, 0x90E40001u}, {0x800F000Bu})},
                   "does not have the words that the edit at word 5 expects");
}

TEST(ShaderBytecodePatcher, AnEditPastTheEndOfTheCodeIsRefused)
{
    expect_refused({make_insert(10, {1})},
                   "word 10 is past the end of code of 9 words");
    expect_refused({make_replace(8, {0x0000FFFFu, 0x00000000u}, {1})},
                   "word 8 is past the end");
}

TEST(ShaderBytecodePatcher, EditsThatOverlapOrAreOutOfOrderAreRefused)
{
    expect_refused({make_replace(4, {0x03000014u, 0xC00F0000u}, {1}),
                    make_insert (5, {2})},
                   "edit at word 5 starts before the end");
    expect_refused({make_replace(5, {0xC00F0000u}, {1}),
                    make_insert (1, {2})},
                   "edit at word 1 starts before the end");
}

TEST(ShaderBytecodePatcher, TheHashNamesTheWholeCode)
{
    WordVector other_word_vec = CODE_WORD_VEC;

    const uint64_t code_hash = Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(CODE_WORD_VEC);

    EXPECT_EQ(Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(other_word_vec),
              code_hash);

    other_word_vec.back() ^= 1u;

    EXPECT_NE(Analysis::Recipe::ShaderBytecodePatcher::compute_code_hash(other_word_vec),
              code_hash);

    /* A recipe stores the hash, so it must never change. */
    EXPECT_EQ(code_hash,
              0x808CF535A85E40A7ull);
}

TEST(ShaderBytecodePatcher, TheEditsOfARecipeAreApplied)
{
    const std::string        text = "{\"recipe_version\": 0, \"key_scheme_version\": 1, \"rules\": [], \"shader_edits\": {"
                                    "\"format\": \"d3d9_bytecode\", \"eye_shift\": {\"binding\": \"vs_float_constant\", \"register\": 255}, \"shaders\": ["
                                    "{\"hash\": \"0x0123456789abcdef\", \"shift\": \"always\", \"edits\": ["
                                    "{\"op\": \"replace\", \"at_word\": 5, \"expect\": [\"C00F0000\"], \"words\": [\"800f000b\"], \"note\": \"oPos -> r11\"},"
                                    "{\"op\": \"insert\", \"at_word\": 8, \"words\": [\"02000001\", \"C00F0000\", \"80E4000B\"], \"note\": \"mov oPos, r11\"}]}]}}";
    std::string              error;
    WordVector               patched_word_vec;
    Analysis::Recipe::Recipe recipe;

    ASSERT_TRUE(Analysis::Recipe::RecipeLoader::parse(text,
                                                     &recipe,
                                                     &error) ) << error;
    ASSERT_TRUE(Analysis::Recipe::ShaderBytecodePatcher::patch(CODE_WORD_VEC,
                                                               recipe.shader_edit_set.shader_vec.at(0).edit_vec,
                                                              &patched_word_vec,
                                                              &error) ) << error;
    EXPECT_EQ  (patched_word_vec,
                (WordVector{0xFFFE0200u,
                            0x0200001Fu, 0x80000000u, 0x900F0000u,
                            0x03000014u, 0x800F000Bu, 0x90E40000u, 0xA0E40000u,
                            0x02000001u, 0xC00F0000u, 0x80E4000Bu,
                            0x0000FFFFu}) );
}
