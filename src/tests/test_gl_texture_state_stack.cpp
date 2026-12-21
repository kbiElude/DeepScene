/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * What glPopAttrib does to the active texture unit and the bound textures, which no call of the application shows.
 */
#include <gtest/gtest.h>
#include "OpenGL/gl_texture_state_stack.h"
#include <array>

namespace
{
    constexpr uint32_t ALL_ATTRIBUTE_BITS = 0x000FFFFF;
    constexpr uint32_t LIGHTING_BIT       = 0x00000040;
    constexpr uint32_t N_UNITS            = 4;
    constexpr uint32_t TEXTURE_BIT        = 0x00040000;
}

TEST(GLTextureStateStack, APopWithNothingPushedGivesNothing)
{
    Stereo::ConverterDLL::GLTextureStateStack stack;
    Stereo::ConverterDLL::TextureStateEntry   entry;

    EXPECT_FALSE(stack.pop(&entry) );
}

TEST(GLTextureStateStack, APopGivesBackTheUnitAndTheTexturesOfItsPush)
{
    Stereo::ConverterDLL::GLTextureStateStack stack;
    Stereo::ConverterDLL::TextureStateEntry   entry;
    const std::array<uint32_t, N_UNITS>       textures = {7, 8, 9, 10};

    stack.push(ALL_ATTRIBUTE_BITS,
               1,
               textures.data(),
               N_UNITS);

    ASSERT_TRUE(stack.pop(&entry) );
    ASSERT_TRUE(entry.has_texture);
    EXPECT_EQ  (entry.active_unit,
                1u);
    ASSERT_EQ  (entry.bound_texture_vec.size(),
                static_cast<size_t>(N_UNITS) );
    EXPECT_EQ  (entry.bound_texture_vec.at(0),
                7u);
    EXPECT_EQ  (entry.bound_texture_vec.at(3),
                10u);
}

TEST(GLTextureStateStack, APushWithoutTheTextureBitSavesNoTextures)
{
    Stereo::ConverterDLL::GLTextureStateStack stack;
    Stereo::ConverterDLL::TextureStateEntry   entry;
    const std::array<uint32_t, N_UNITS>       textures = {7, 8, 9, 10};

    stack.push(LIGHTING_BIT,
               1,
               textures.data(),
               N_UNITS);

    ASSERT_TRUE (stack.pop(&entry) );
    EXPECT_FALSE(entry.has_texture);
}

TEST(GLTextureStateStack, PopsGoBackThroughThePushesInReverse)
{
    Stereo::ConverterDLL::GLTextureStateStack stack;
    Stereo::ConverterDLL::TextureStateEntry   entry;
    const std::array<uint32_t, N_UNITS>       first_textures  = {1, 2, 3, 4};
    const std::array<uint32_t, N_UNITS>       second_textures = {5, 6, 7, 8};

    stack.push(TEXTURE_BIT,
               0,
               first_textures.data(),
               N_UNITS);
    stack.push(LIGHTING_BIT,
               2,
               first_textures.data(),
               N_UNITS);
    stack.push(ALL_ATTRIBUTE_BITS,
               3,
               second_textures.data(),
               N_UNITS);

    ASSERT_TRUE (stack.pop(&entry) );
    EXPECT_EQ   (entry.active_unit,
                 3u);
    EXPECT_EQ   (entry.bound_texture_vec.at(0),
                 5u);

    ASSERT_TRUE (stack.pop(&entry) );
    EXPECT_FALSE(entry.has_texture);

    ASSERT_TRUE (stack.pop(&entry) );
    EXPECT_EQ   (entry.active_unit,
                 0u);
    EXPECT_EQ   (entry.bound_texture_vec.at(0),
                 1u);

    EXPECT_FALSE(stack.pop(&entry) );
}

TEST(GLTextureStateStack, TheEveryAttributeMaskSavesTheTextures)
{
    EXPECT_TRUE (Stereo::ConverterDLL::GLTextureStateStack::is_texture_saved(0xFFFFFFFF) );
    EXPECT_TRUE (Stereo::ConverterDLL::GLTextureStateStack::is_texture_saved(ALL_ATTRIBUTE_BITS) );
    EXPECT_TRUE (Stereo::ConverterDLL::GLTextureStateStack::is_texture_saved(TEXTURE_BIT) );
    EXPECT_FALSE(Stereo::ConverterDLL::GLTextureStateStack::is_texture_saved(LIGHTING_BIT) );
    EXPECT_FALSE(Stereo::ConverterDLL::GLTextureStateStack::is_texture_saved(0) );
}
