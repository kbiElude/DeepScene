/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_GL_TEXTURE_SELECTION_BINDER_H
#define STEREO_CONVERTERDLL_GL_TEXTURE_SELECTION_BINDER_H

#include "gl_extension_functions.h"
#include <stdint.h>
#include "types.h"

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Binds the textures of a draw for one eye: the textures of the application, or their twins for the right eye. The draw is made by the left eye with the textures
         * that the application bound, so the left eye is the state to return to.
         */
        class GLTextureSelectionBinder
        {
        public:
            /* The texture of the active unit is bound with no change of the active unit. A texture of another unit needs the active unit changed to its unit and back, so
             * the active unit is the one that the application has made active. The caller holds an OwnCallScope.
             */
            static void bind(const TextureSelection&     in_selection,
                             const bool&                 in_are_twins,
                             const uint32_t&             in_active_unit,
                             const GLExtensionFunctions& in_functions);
        };
    }
}

#endif /* STEREO_CONVERTERDLL_GL_TEXTURE_SELECTION_BINDER_H */
