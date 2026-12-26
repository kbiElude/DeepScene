/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/target_size_tracker.h"

void Stereo::Core::TargetSizeTracker::clear()
{
    m_target_state_map.clear();
}

Analysis::Recipe::ResolutionMode Stereo::Core::TargetSizeTracker::find_read_version(const Analysis::Recipe::ResolutionMode& in_draw_mode,
                                                                                    const void*                             in_target_ptr) const
{
    Analysis::Recipe::ResolutionMode result         = Analysis::Recipe::ResolutionMode::FIXED;
    const auto                       state_iterator = m_target_state_map.find(in_target_ptr);

    if (state_iterator != m_target_state_map.end() )
    {
        const TargetState& state = state_iterator->second;

        if (state.is_fixed_version_current &&
            state.is_larger_version_current)
        {
            result = in_draw_mode;
        }
        else
        if (state.is_larger_version_current)
        {
            result = Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE;
        }
    }

    return result;
}

void Stereo::Core::TargetSizeTracker::forget(const void* in_target_ptr)
{
    m_target_state_map.erase(in_target_ptr);
}

void Stereo::Core::TargetSizeTracker::on_larger_version_made(const void* in_target_ptr)
{
    m_target_state_map[in_target_ptr].has_larger_version = true;
}

Stereo::Core::SizeWritePlan Stereo::Core::TargetSizeTracker::plan_clear(const std::vector<WrittenTarget>& in_target_vec)
{
    SizeWritePlan result;

    for (const auto& target : in_target_vec)
    {
        const TargetState& state = m_target_state_map[target.target_ptr];

        result.is_fixed_version_written  |= (target.is_replaced) ? true
                                                                 : state.is_fixed_version_current;
        result.is_larger_version_written |= (target.is_replaced) ? state.has_larger_version
                                                                 : state.is_larger_version_current;
    }

    /* The call can reach a version that does not hold the picture, because another target needs it. If only a part of that is filled, it still does not hold the picture. */
    for (const auto& target : in_target_vec)
    {
        TargetState& state = m_target_state_map.at(target.target_ptr);

        if (target.is_replaced)
        {
            state.is_fixed_version_current  = result.is_fixed_version_written;
            state.is_larger_version_current = result.is_larger_version_written;
        }

        state.has_larger_version |= result.is_larger_version_written;
    }

    return result;
}

Stereo::Core::SizeWritePlan Stereo::Core::TargetSizeTracker::plan_copy(const void*          in_source_ptr,
                                                                       const WrittenTarget& in_destination)
{
    /* If the source has its picture in both versions, the larger one is copied, which loses nothing. */
    const auto copied_version = find_read_version(Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE,
                                                  in_source_ptr);

    return plan_draw(copied_version,
                     {in_destination},
                     {} /* in_unwritten_target_vec */);
}

Stereo::Core::SizeWritePlan Stereo::Core::TargetSizeTracker::plan_draw(const Analysis::Recipe::ResolutionMode& in_draw_mode,
                                                                       const std::vector<WrittenTarget>&       in_written_target_vec,
                                                                       const std::vector<const void*>&         in_unwritten_target_vec)
{
    const bool    is_larger = (in_draw_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    SizeWritePlan result;

    result.is_fixed_version_written  = (is_larger == false);
    result.is_larger_version_written = is_larger;

    for (const auto& target : in_written_target_vec)
    {
        TargetState& state = m_target_state_map[target.target_ptr];

        if (target.is_replaced == false)
        {
            require_version(target.target_ptr,
                            in_draw_mode,
                           &state,
                           &result);
        }

        state.has_larger_version        |= is_larger;
        state.is_fixed_version_current   = result.is_fixed_version_written;
        state.is_larger_version_current  = result.is_larger_version_written;
    }

    for (const void* const target_ptr : in_unwritten_target_vec)
    {
        TargetState& state = m_target_state_map[target_ptr];

        require_version(target_ptr,
                        in_draw_mode,
                       &state,
                       &result);
    }

    return result;
}

void Stereo::Core::TargetSizeTracker::require_version(const void*                             in_target_ptr,
                                                      const Analysis::Recipe::ResolutionMode& in_mode,
                                                      TargetState*                            inout_state_ptr,
                                                      SizeWritePlan*                          inout_plan_ptr)
{
    const bool is_larger   = (in_mode == Analysis::Recipe::ResolutionMode::FOLLOWS_PICTURE);
    bool&      current_ref = (is_larger) ? inout_state_ptr->is_larger_version_current
                                         : inout_state_ptr->is_fixed_version_current;

    if (current_ref == false)
    {
        inout_plan_ptr->converted_target_vec.push_back(in_target_ptr);

        current_ref = true;
    }

    inout_state_ptr->has_larger_version |= is_larger;
}
