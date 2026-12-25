/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CORE_EYE_CONTENT_TRACKER_H
#define STEREO_CORE_EYE_CONTENT_TRACKER_H

#include "analysis/recipe/types.h"
#include "stereo/core/types.h"
#include <unordered_map>
#include <vector>

namespace Stereo
{
    namespace Core
    {
        /* Knows, for each render target and depth buffer of an application, whether it holds one picture that both eyes use or a picture for each eye, and plans the
         * calls that write to them. An application can use a texture for a step of a simulation and then for a part of the scene, all in one frame, so this is known only
         * while the calls are made, in their order.
         *
         * Every target has a left copy, which is the application's own, and a right one, which the caller makes when a call is first made twice with it. A target that the class was
         * not told about holds one picture.
         */
        class EyeContentTracker
        {
        public:
            /* Forgets all targets, for example when the device is reset. */
            void clear();

            /* To be called when a target is released: a new one can be at its address. */
            void forget(const void* in_target_ptr);

            EyeContent get_content(const void* in_target_ptr) const;

            /* Whether a draw for the right eye reads the right copy of the texture. If not, it reads the left one. A draw that is made once reads the left copies, also where it is
             * made twice because of its targets: both eyes use its result.
             */
            bool is_right_copy_read(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                                    const void*                          in_target_ptr) const;

            /* To be called when a right copy is made before a call needs it. A clear then goes to both copies from the start, so that a draw for each eye which follows it needs no copy:
             * a depth buffer cannot be copied on every device.
             */
            void on_right_copy_made(const void* in_target_ptr);

            /* Each of these plans a call, and takes it as made. A target must be in the list of a call only once. */

            /* Fills the targets with a value (a clear). */
            EyeWritePlan plan_clear(const std::vector<WrittenTarget>& in_target_vec);

            /* Copies from one target to another. If the plan has the call made twice, is_right_copy_read() says what the second one copies from, given the mode of the copy: EACH_EYE if the
             * source has a picture for each eye, else ONCE.
             */
            EyeWritePlan plan_copy(const void*          in_source_ptr,
                                   const WrittenTarget& in_destination);

            /* A target that the draw only tests against, or whose writes are masked, is not a written one. */
            EyeWritePlan plan_draw(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                                   const std::vector<WrittenTarget>&    in_target_vec);

        private:
            struct TargetState
            {
                EyeContent content        = EyeContent::LEFT_ONLY;
                bool       has_right_copy = false;                 /* a call was made twice with it, or the caller said so */
            };

            typedef std::unordered_map<const void*, TargetState> TargetStateMap;

            TargetStateMap m_target_state_map; /* by target */
        };
    }
}

#endif /* STEREO_CORE_EYE_CONTENT_TRACKER_H */
