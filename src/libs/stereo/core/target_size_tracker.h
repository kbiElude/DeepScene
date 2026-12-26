/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CORE_TARGET_SIZE_TRACKER_H
#define STEREO_CORE_TARGET_SIZE_TRACKER_H

#include "analysis/recipe/types.h"
#include "stereo/core/types.h"
#include <unordered_map>
#include <vector>

namespace Stereo
{
    namespace Core
    {
        /* Knows, for each render target and depth buffer of an application whose picture is enlarged, which version of it holds its picture, and plans the calls that write to them. The
         * fixed version has the size that the application gave it, the larger one is as many times larger as the picture. A texture can serve a simulation, which keeps its size, and then
         * the picture, all in one frame, so the size belongs to a pass and not to a texture.
         *
         * Every target has a fixed version. The caller makes the larger one when a plan first asks for it. A target that the class was not told about has its picture in the fixed one.
         *
         * Which eye a picture is for is another question, which EyeContentTracker answers: each version can have a copy for each eye. The plan of this class comes first. The picture of
         * each eye that has a copy then (see EyeContent) is converted, and only after that is the plan for the eyes made and followed, with the versions that this class says.
         */
        class TargetSizeTracker
        {
        public:
            /* Forgets all targets, for example when the device is reset. */
            void clear();

            /* The version that a draw reads a texture from. If both have the picture, it is the one of the size that the draw has. A texture is read by coordinates from 0 to 1, so either
             * can be read by any draw.
             */
            Analysis::Recipe::ResolutionMode find_read_version(const Analysis::Recipe::ResolutionMode& in_draw_mode,
                                                               const void*                             in_target_ptr) const;

            /* To be called when a target is released: a new one can be at its address. */
            void forget(const void* in_target_ptr);

            /* To be called when the larger version is made before a call needs it. A clear then goes to both from the start, so that a draw of either size which follows it needs no conversion:
             * a depth buffer cannot be converted on every device.
             */
            void on_larger_version_made(const void* in_target_ptr);

            /* Each of these plans a call, and takes it as made. A target must be in the lists of a call only once. */

            /* Fills the targets, or parts of them, with a value (a clear). It is the same at every size, so it goes to all versions that have the picture, and nothing is converted. */
            SizeWritePlan plan_clear(const std::vector<WrittenTarget>& in_target_vec);

            /* Copies from one target to another. The destination gets the size of what is copied: the version that is written is also the one to read from. */
            SizeWritePlan plan_copy(const void*          in_source_ptr,
                                    const WrittenTarget& in_destination);

            /* The draw needs all its targets at one size, also those that it writes nothing to, such as a depth buffer that it only tests against. */
            SizeWritePlan plan_draw(const Analysis::Recipe::ResolutionMode& in_draw_mode,
                                    const std::vector<WrittenTarget>&       in_written_target_vec,
                                    const std::vector<const void*>&         in_unwritten_target_vec);

        private:
            struct TargetState
            {
                bool has_larger_version        = false; /* a call was made with it, or the caller said so */
                bool is_fixed_version_current  = true;  /* it holds the picture; at least one always does */
                bool is_larger_version_current = false;
            };

            typedef std::unordered_map<const void*, TargetState> TargetStateMap;

            /* Has the picture of the target converted, if the version of that size does not hold it. Both do afterwards. */
            static void require_version(const void*                             in_target_ptr,
                                        const Analysis::Recipe::ResolutionMode& in_mode,
                                        TargetState*                            inout_state_ptr,
                                        SizeWritePlan*                          inout_plan_ptr);

            TargetStateMap m_target_state_map; /* by target */
        };
    }
}

#endif /* STEREO_CORE_TARGET_SIZE_TRACKER_H */
