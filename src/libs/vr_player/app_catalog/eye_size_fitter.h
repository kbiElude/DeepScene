/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef APPCATALOG_EYE_SIZE_FITTER_H
#define APPCATALOG_EYE_SIZE_FITTER_H

#include "vr_player/app_catalog/types.h"
#include <stdint.h>

namespace VRPlayer
{
    namespace AppCatalog
    {
        /* Makes the size that an eye is rendered at fit the shape that the catalog gives for an application (see EyeAspect), so that the picture of a
         * program which has to fill its image (one whose vertices are in pixels cannot be moved by black bars around it) fills it.
         */
        class EyeSizeFitter
        {
        public:
            /* Replaces the size by the largest one of the shape that is within it. The size and the shape are left alone if the shape is not given (0) or the size is 0
             * (the program renders at the size it asks for).
             */
            static void fit(const EyeAspect& in_aspect,
                            uint32_t*        inout_width_ptr,
                            uint32_t*        inout_height_ptr);
        };
    }
}

#endif /* APPCATALOG_EYE_SIZE_FITTER_H */
