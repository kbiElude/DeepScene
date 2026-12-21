/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "gl_list_texture_tracker.h"
#include "common/macros.h"

Stereo::ConverterDLL::GLListTextureTracker::GLListTextureTracker()
    :m_is_open  (false),
     m_open_list(0)
{
    /* Stub */
}

void Stereo::ConverterDLL::GLListTextureTracker::add_call(const uint32_t& in_nested_list)
{
    AI_ASSERT_ALWAYS(m_is_open,
                     "A call is added to a list that is compiled");

    ListTextureItem item;

    item.is_call = true;
    item.value   = in_nested_list;

    m_list_map[m_open_list].push_back(item);
}

void Stereo::ConverterDLL::GLListTextureTracker::add_texture(const uint32_t& in_texture)
{
    AI_ASSERT_ALWAYS(m_is_open,
                     "A texture is added to a list that is compiled");

    ListTextureItem item;

    item.is_call = false;
    item.value   = in_texture;

    m_list_map[m_open_list].push_back(item);
}

void Stereo::ConverterDLL::GLListTextureTracker::begin_list(const uint32_t& in_list)
{
    AI_ASSERT_ALWAYS(m_is_open == false,
                     "A list is not compiled inside another one");

    m_is_open   = true;
    m_open_list = in_list;

    m_list_map.erase(in_list);
    m_scope_vec.clear();
}

void Stereo::ConverterDLL::GLListTextureTracker::begin_scope(const bool& in_has_texture)
{
    AI_ASSERT_ALWAYS(m_is_open,
                     "A glPushAttrib is added to a list that is compiled");

    ListAttributeScope scope;

    scope.has_texture = in_has_texture;
    scope.n_items     = m_list_map[m_open_list].size();

    m_scope_vec.push_back(scope);
}

bool Stereo::ConverterDLL::GLListTextureTracker::end_list()
{
    const bool result = m_scope_vec.empty();

    m_is_open = false;

    m_scope_vec.clear();

    return result;
}

bool Stereo::ConverterDLL::GLListTextureTracker::end_scope()
{
    AI_ASSERT_ALWAYS(m_is_open,
                     "A glPopAttrib is added to a list that is compiled");

    const bool result = (m_scope_vec.empty() == false);

    if (result)
    {
        const ListAttributeScope scope = m_scope_vec.back();

        m_scope_vec.pop_back();

        if (scope.has_texture)
        {
            m_list_map[m_open_list].resize(scope.n_items);
        }
    }

    return result;
}

void Stereo::ConverterDLL::GLListTextureTracker::erase(const uint32_t& in_first_list,
                                                       const uint32_t& in_n_lists)
{
    for (uint32_t n_list = 0;
                  n_list < in_n_lists;
                ++n_list)
    {
        m_list_map.erase(in_first_list + n_list);
    }
}

bool Stereo::ConverterDLL::GLListTextureTracker::find_bound_texture(const uint32_t& in_list,
                                                                    uint32_t*       out_texture_ptr) const
{
    return find_bound_texture_in(in_list,
                                 0,
                                 out_texture_ptr);
}

bool Stereo::ConverterDLL::GLListTextureTracker::find_bound_texture_in(const uint32_t& in_list,
                                                                       const uint32_t& in_depth,
                                                                       uint32_t*       out_texture_ptr) const
{
    /* OpenGL guarantees 64 levels of lists that call lists; a call beyond the limit the driver does not make. */
    constexpr uint32_t MAX_DEPTH = 64;

    bool       result   = false;
    const auto iterator = m_list_map.find(in_list);

    if (in_depth <  MAX_DEPTH            &&
        iterator != m_list_map.end() )
    {
        const auto& item_vec = iterator->second;

        for (auto item_iterator = item_vec.rbegin();
                  item_iterator != item_vec.rend() && result == false;
                ++item_iterator)
        {
            if (item_iterator->is_call)
            {
                result = find_bound_texture_in(item_iterator->value,
                                               in_depth + 1,
                                               out_texture_ptr);
            }
            else
            {
                *out_texture_ptr = item_iterator->value;
                result           = true;
            }
        }
    }

    return result;
}

bool Stereo::ConverterDLL::GLListTextureTracker::has_items() const
{
    bool result = false;

    for (const auto& entry : m_list_map)
    {
        result = result || (entry.second.empty() == false);
    }

    return result;
}
