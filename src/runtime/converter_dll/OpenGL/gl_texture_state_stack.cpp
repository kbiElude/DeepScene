/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "gl_texture_state_stack.h"
#include <utility>

Stereo::ConverterDLL::GLTextureStateStack::GLTextureStateStack()
{
    /* Stub */
}

bool Stereo::ConverterDLL::GLTextureStateStack::pop(TextureStateEntry* out_entry_ptr)
{
    const bool result = (m_entry_vec.empty() == false);

    if (result)
    {
        *out_entry_ptr = std::move(m_entry_vec.back() );

        m_entry_vec.pop_back();
    }

    return result;
}

void Stereo::ConverterDLL::GLTextureStateStack::push(const uint32_t& in_mask,
                                                     const uint32_t& in_active_unit,
                                                     const uint32_t* in_bound_texture_ptr,
                                                     const uint32_t& in_n_units)
{
    TextureStateEntry entry;

    entry.has_texture = is_texture_saved(in_mask);

    if (entry.has_texture)
    {
        entry.active_unit = in_active_unit;

        entry.bound_texture_vec.assign(in_bound_texture_ptr,
                                       in_bound_texture_ptr + in_n_units);
    }

    m_entry_vec.push_back(std::move(entry) );
}

bool Stereo::ConverterDLL::GLTextureStateStack::is_texture_saved(const uint32_t& in_mask)
{
    constexpr uint32_t TEXTURE_BIT = 0x00040000; /* GL_TEXTURE_BIT */

    return ((in_mask & TEXTURE_BIT) != 0);
}
