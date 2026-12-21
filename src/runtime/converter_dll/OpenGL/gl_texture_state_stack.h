/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_GL_TEXTURE_STATE_STACK_H
#define STEREO_CONVERTERDLL_GL_TEXTURE_STATE_STACK_H

#include <stdint.h>
#include "types.h"
#include <vector>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The attribute stack of the application, as far as the textures go. glPopAttrib sets the active texture unit and the texture of every unit back to what they were at the
         * glPushAttrib that it matches (when the push saved the texture state), without any call that the converter would see. The converter keeps the same state the driver
         * has by doing what the driver does.
         */
        class GLTextureStateStack
        {
        public:
            GLTextureStateStack();

            /* A glPopAttrib: true, and the entry that its glPushAttrib kept, if there is one. The driver ignores a pop with nothing to pop. */
            bool pop(TextureStateEntry* out_entry_ptr);

            /* A glPushAttrib with the mask. If the mask saves the texture state, the entry keeps the active unit and the textures of the in_n_units units. */
            void push(const uint32_t& in_mask,
                      const uint32_t& in_active_unit,
                      const uint32_t* in_bound_texture_ptr,
                      const uint32_t& in_n_units);

            /* True if a glPushAttrib with the mask saves the texture state: the mask has GL_TEXTURE_BIT (GL_ALL_ATTRIB_BITS has it). */
            static bool is_texture_saved(const uint32_t& in_mask);

        private:
            std::vector<TextureStateEntry> m_entry_vec;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_GL_TEXTURE_STATE_STACK_H */
