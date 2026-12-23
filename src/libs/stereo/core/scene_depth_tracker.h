/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CORE_SCENE_DEPTH_TRACKER_H
#define STEREO_CORE_SCENE_DEPTH_TRACKER_H

#include "analysis/recipe/recipe_applier.h"
#include "stereo/core/convergence_model.h"
#include "stereo/core/depth_range_measurer.h"
#include <stdint.h>

namespace Stereo
{
    namespace Core
    {
        /* Follows, frame by frame, how deep the scene of a program is: the eyes of a ConvergenceModel move toward the distance and the limit
         * that the recipe gives for the scene of a completed frame, or that its comfort settings give for the measured depth of one. The
         * live converter and the replay use it, so that both put the eyes in the same places.
         *
         * Not thread-safe.
         */
        class SceneDepthTracker
        {
        public:
            /* The applier must outlive the tracker. */
            explicit SceneDepthTracker(const Analysis::Recipe::RecipeApplier& in_applier);

            const ConvergenceModel& get_model    () const;
            ConvergenceModel*       get_model_ptr();

            /* How many completed frames had a shape for which the recipe has no distance. */
            uint64_t get_n_unknown_frames() const;

            /* The shape of the last completed frame: the scene the draws are in; 0 before the first one. */
            uint64_t get_scene_shape_key() const;

            /* Reports that the just-presented frame had the shape in_shape_key (see CompletedFrame::shape_key). If the recipe has a
             * convergence distance for it (see Recipe::scene_convergence_vec), the eyes ease toward it over several frames (by time with
             * comfort.ease_by_time). The first distance, and a far one with comfort.snap_at_cuts, is taken at once. For an unknown shape
             * the limit and distance stay, except a distance above the recipe's default for draws (see ViewAnchorShift) comes down to it.
             */
            void on_frame_completed(const uint64_t& in_shape_key);

            /* Reports the depth of a frame of the shape in_shape_key, measured from its depth buffer, with the x scale of its projection.
             * The eyes follow the convergence distance and maximum separation that the recipe's comfort settings give for it (see
             * RecipeApplier::get_comfort_limits()); comfort settings for the frame shape win over baked values. Easing as in
             * on_frame_completed(); comfort.detect_cuts_by_depth replaces it at a cut (see is_depth_cut()) and for a limit that falls.
             * Returns false and does nothing if the range has no depth.
             */
            bool on_frame_depth(const uint64_t&   in_shape_key,
                                const DepthRange& in_depth_range,
                                const float&      in_projection_scale);

            /* What happens at the end of a frame of the shape in_shape_key, for a program whose depth may be measured. If a depth is given,
             * it belongs to this frame (in_depth_lag 0) or to the one before it (1), and the eyes follow it; otherwise they follow the
             * recipe's values for this frame. Either way the draws that follow are in the scene of this frame. Returns true if the depth was
             * followed.
             */
            bool on_frame_ended(const uint64_t&   in_shape_key,
                                const bool&       in_has_depth,
                                const DepthRange& in_depth_range,
                                const float&      in_projection_scale,
                                const uint32_t&   in_depth_lag);

            /* Sets the time since the previous frame, used for easing (see ConvergenceModel::get_fraction_of_the_way()). Set it before
             * a frame is reported. Until set, it is a 72 Hz frame.
             */
            void set_frame_interval_seconds(const float& in_frame_interval_seconds);

            /* Sets the scene that the draws are in. on_frame_depth() does not set it. */
            void set_scene_shape_key(const uint64_t& in_shape_key);

        private:
            /* Fraction of the way to a scene's distance and limit the eyes go per frame: by frame time with comfort.ease_by_time, else fixed. */
            float get_fraction_of_the_way() const;

            /* True if in_depth_range is of another scene than the measured range before it: the middle distance changes as at a cut, and the
             * nearest or the farthest depth changes with it. An object that passes the camera moves only one of them.
             */
            bool is_depth_cut(const DepthRange& in_depth_range) const;

            const Analysis::Recipe::RecipeApplier& m_applier;
            float                                  m_frame_interval_seconds; /* the duration of the last completed frame */
            ConvergenceModel                       m_model;
            uint64_t                               m_n_unknown_frames;
            DepthRange                             m_previous_depth_range;   /* the last one that had a depth */
            uint64_t                               m_previous_shape_key;     /* of the frame before the last one that ended */
            uint64_t                               m_scene_shape_key;
        };
    }
}

#endif /* STEREO_CORE_SCENE_DEPTH_TRACKER_H */
