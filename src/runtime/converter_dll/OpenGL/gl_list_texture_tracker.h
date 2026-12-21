/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_GL_LIST_TEXTURE_TRACKER_H
#define STEREO_CONVERTERDLL_GL_LIST_TEXTURE_TRACKER_H

#include <stdint.h>
#include "types.h"
#include <unordered_map>
#include <vector>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Which texture a display list of the application leaves bound. A list that binds a texture changes the texture of the active unit when it is called, which no
         * call of the application shows: the converter's view of the bound textures has to be given what the list does. Only the textures are followed: a list that
         * changes the active unit is not (the caller must not give it).
         */
        class GLListTextureTracker
        {
        public:
            GLListTextureTracker();

            /* The list that is compiled calls another list. */
            void add_call(const uint32_t& in_nested_list);

            /* The list that is compiled binds a 2D texture. */
            void add_texture(const uint32_t& in_texture);

            /* The list is compiled from now on, and what it held before is forgotten. A list is not compiled inside another one. */
            void begin_list(const uint32_t& in_list);

            /* The list that is compiled pushes attributes (glPushAttrib). If the push saves the texture state, the pop takes back the binds the list made after it. */
            void begin_scope(const bool& in_has_texture);

            /* The list ends. Returns false if it left a glPushAttrib without its glPopAttrib: the converter cannot follow what the list does to the textures then. */
            bool end_list();

            /* The list that is compiled pops attributes (glPopAttrib). Returns false if it pops what was pushed outside it, which the tracker cannot follow. */
            bool end_scope();

            /* The lists in_first_list to in_first_list + in_n_lists - 1 are deleted. */
            void erase(const uint32_t& in_first_list,
                       const uint32_t& in_n_lists);

            /* True, and the texture that the list leaves bound, if the list (or a list that it calls) binds one. The last bind counts. */
            bool find_bound_texture(const uint32_t& in_list,
                                    uint32_t*       out_texture_ptr) const;

            /* True if some list binds a texture or calls a list. */
            bool has_items() const;

        private:
            bool find_bound_texture_in(const uint32_t& in_list,
                                       const uint32_t& in_depth,
                                       uint32_t*       out_texture_ptr) const;

            typedef std::unordered_map<uint32_t, std::vector<ListTextureItem> > ListItemMap;

            bool                            m_is_open;
            ListItemMap                     m_list_map;
            uint32_t                        m_open_list;
            std::vector<ListAttributeScope> m_scope_vec;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_GL_LIST_TEXTURE_TRACKER_H */
