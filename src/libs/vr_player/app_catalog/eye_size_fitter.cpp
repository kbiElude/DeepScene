/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "vr_player/app_catalog/eye_size_fitter.h"

void VRPlayer::AppCatalog::EyeSizeFitter::fit(const EyeAspect& in_aspect,
                                              uint32_t*        inout_width_ptr,
                                              uint32_t*        inout_height_ptr)
{
    if (in_aspect.width      != 0 &&
        in_aspect.height     != 0 &&
        *inout_width_ptr     != 0 &&
        *inout_height_ptr    != 0)
    {
        /* The height that the shape has at the whole width, and the width that it has at the whole height: whichever is within the size. */
        const uint64_t width_at_whole_height = static_cast<uint64_t>(*inout_height_ptr) * in_aspect.width  / in_aspect.height;
        const uint64_t height_at_whole_width = static_cast<uint64_t>(*inout_width_ptr)  * in_aspect.height / in_aspect.width;

        if (width_at_whole_height <= *inout_width_ptr)
        {
            *inout_width_ptr = static_cast<uint32_t>((width_at_whole_height > 0) ? width_at_whole_height
                                                                                  : 1);
        }
        else
        {
            *inout_height_ptr = static_cast<uint32_t>((height_at_whole_width > 0) ? height_at_whole_width
                                                                                   : 1);
        }
    }
}
