/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/scene_depth_tracker.h"

#include <math.h>

Stereo::Core::SceneDepthTracker::SceneDepthTracker(const Analysis::Recipe::RecipeApplier& in_applier)
    :m_applier               (in_applier),
     m_frame_interval_seconds(ConvergenceModel::get_reference_frame_seconds() ),
     m_n_unknown_frames      (0),
     m_previous_shape_key    (0),
     m_scene_shape_key       (0)
{
    m_model.set_limits_follow_strength(in_applier.get_comfort().limits_follow_strength);
    m_model.set_snaps_at_cuts         (in_applier.get_comfort().snaps_at_cuts);
}

const Stereo::Core::ConvergenceModel& Stereo::Core::SceneDepthTracker::get_model() const
{
    return m_model;
}

Stereo::Core::ConvergenceModel* Stereo::Core::SceneDepthTracker::get_model_ptr()
{
    return &m_model;
}

uint64_t Stereo::Core::SceneDepthTracker::get_n_unknown_frames() const
{
    return m_n_unknown_frames;
}

uint64_t Stereo::Core::SceneDepthTracker::get_scene_shape_key() const
{
    return m_scene_shape_key;
}

void Stereo::Core::SceneDepthTracker::on_frame_completed(const uint64_t& in_shape_key)
{
    const float fraction_of_the_way = get_fraction_of_the_way();
    const float scene_distance      = m_applier.get_scene_convergence_distance (in_shape_key);

    m_scene_shape_key = in_shape_key;

    if (m_model.follow_scene_convergence_distance(scene_distance,
                                                  fraction_of_the_way) == false)
    {
        /* Unknown scene: the previous limit stays (lifting it could over-separate). A distance above the recipe's default for draws
         * comes down to it, with the natural separation; a lower one stays.
         */
        const float anchor_distance  = m_applier.get_view_anchor_shift().convergence_distance;
        const float current_distance = m_model.get_scene_convergence_distance();
        const bool  has_anchor       = m_applier.has_view_anchor_shift();

        if (has_anchor                    &&
            anchor_distance  >  0.0f      &&
            current_distance >  anchor_distance)
        {
            m_model.follow_scene_convergence_distance(anchor_distance,
                                                      fraction_of_the_way);
        }

        m_n_unknown_frames++;
    }
    else
    {
        const float scene_max_separation = m_applier.get_scene_max_separation(in_shape_key);

        m_model.follow_scene_max_separation(scene_max_separation,
                                            fraction_of_the_way);
    }
}

bool Stereo::Core::SceneDepthTracker::on_frame_depth(const uint64_t&   in_shape_key,
                                                     const DepthRange& in_depth_range,
                                                     const float&      in_projection_scale)
{
    const bool result = in_depth_range.has_depth;

    if (result)
    {
        const auto* scene_comfort_ptr = m_applier.find_measured_scene_comfort_ptr(in_shape_key,
                                                                                  in_depth_range.near_depth,
                                                                                  in_depth_range.is_depth_unwritten);

        const auto limits = Analysis::Recipe::RecipeApplier::get_comfort_limits(m_applier.get_comfort(),
                                                                                scene_comfort_ptr,
                                                                                in_depth_range.median_depth,
                                                                                in_depth_range.near_depth,
                                                                                in_depth_range.far_depth,
                                                                                in_projection_scale);

        const float fraction_of_the_way = get_fraction_of_the_way();

        float distance_fraction = fraction_of_the_way;
        float limit_fraction    = fraction_of_the_way;

        if (m_applier.get_comfort().detects_cuts_by_depth)
        {
            /* A limit that falls covers in one frame what one that rises covers in this many: too much depth hurts, too little does not. */
            constexpr float FALL_SPEED = 5.0f;

            const float current_limit = m_model.get_scene_max_separation();

            if (is_depth_cut(in_depth_range) )
            {
                distance_fraction = 1.0f;
                limit_fraction    = 1.0f;
            }
            else
            if (limits.max_separation < current_limit)
            {
                limit_fraction = 1.0f - ::powf(1.0f - fraction_of_the_way,
                                               FALL_SPEED);
            }
        }

        m_model.follow_scene_convergence_distance(limits.distance,
                                                  distance_fraction);
        m_model.follow_scene_max_separation      (limits.max_separation,
                                                  limit_fraction);

        m_previous_depth_range = in_depth_range;
    }

    return result;
}

bool Stereo::Core::SceneDepthTracker::on_frame_ended(const uint64_t&   in_shape_key,
                                                     const bool&       in_has_depth,
                                                     const DepthRange& in_depth_range,
                                                     const float&      in_projection_scale,
                                                     const uint32_t&   in_depth_lag)
{
    const uint64_t depth_shape_key = (in_depth_lag == 0) ? in_shape_key
                                                         : m_previous_shape_key;
    bool           result          = false;

    if (in_has_depth)
    {
        result = on_frame_depth(depth_shape_key,
                                in_depth_range,
                                in_projection_scale);
    }

    m_previous_shape_key = in_shape_key;

    if (result)
    {
        /* Also set the scene: the clamp of a part is the limit of its scene. */
        set_scene_shape_key(in_shape_key);
    }
    else
    {
        on_frame_completed(in_shape_key);
    }

    return result;
}

void Stereo::Core::SceneDepthTracker::set_frame_interval_seconds(const float& in_frame_interval_seconds)
{
    m_frame_interval_seconds = in_frame_interval_seconds;
}

void Stereo::Core::SceneDepthTracker::set_scene_shape_key(const uint64_t& in_shape_key)
{
    m_scene_shape_key = in_shape_key;
}

float Stereo::Core::SceneDepthTracker::get_fraction_of_the_way() const
{
    return (m_applier.get_comfort().eases_by_time) ? ConvergenceModel::get_fraction_of_the_way(m_frame_interval_seconds)
                                                   : ConvergenceModel::get_fraction_per_frame();
}

bool Stereo::Core::SceneDepthTracker::is_depth_cut(const DepthRange& in_depth_range) const
{
    /* The nearest and farthest depths of one scene change by less than this from frame to frame. */
    constexpr float SAME_DEPTH_RATIO = 1.1f;

    const bool has_far_changed    = ConvergenceModel::has_ratio_above(m_previous_depth_range.far_depth,
                                                                      in_depth_range.far_depth,
                                                                      SAME_DEPTH_RATIO);
    const bool has_median_changed = ConvergenceModel::is_cut         (m_previous_depth_range.median_depth,
                                                                      in_depth_range.median_depth);
    const bool has_near_changed   = ConvergenceModel::has_ratio_above(m_previous_depth_range.near_depth,
                                                                      in_depth_range.near_depth,
                                                                      SAME_DEPTH_RATIO);

    return has_median_changed &&
           (has_far_changed   ||
            has_near_changed);
}
