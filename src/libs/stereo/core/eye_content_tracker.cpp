/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/eye_content_tracker.h"

void Stereo::Core::EyeContentTracker::clear()
{
    m_target_state_map.clear();
}

void Stereo::Core::EyeContentTracker::forget(const void* in_target_ptr)
{
    m_target_state_map.erase(in_target_ptr);
}

Stereo::Core::EyeContent Stereo::Core::EyeContentTracker::get_content(const void* in_target_ptr) const
{
    EyeContent result         = EyeContent::LEFT_ONLY;
    const auto state_iterator = m_target_state_map.find(in_target_ptr);

    if (state_iterator != m_target_state_map.end() )
    {
        result = state_iterator->second.content;
    }

    return result;
}

bool Stereo::Core::EyeContentTracker::is_right_copy_read(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                                                         const void*                          in_target_ptr) const
{
    const EyeContent content = get_content(in_target_ptr);

    return (in_draw_mode == Analysis::Recipe::EyeDrawMode::EACH_EYE &&
            content      == EyeContent::OWN_PICTURES);
}

void Stereo::Core::EyeContentTracker::on_right_copy_made(const void* in_target_ptr)
{
    m_target_state_map[in_target_ptr].has_right_copy = true;
}

Stereo::Core::EyeWritePlan Stereo::Core::EyeContentTracker::plan_clear(const std::vector<WrittenTarget>& in_target_vec)
{
    EyeWritePlan result;

    /* Where there is a right copy, it is cleared, too: a draw for each eye then finds the same picture in both, and nothing has to be copied. */
    for (const auto& target : in_target_vec)
    {
        const TargetState& state                 = m_target_state_map[target.target_ptr];
        const bool         is_right_copy_cleared = (target.is_replaced) ? state.has_right_copy
                                                                        : (state.content != EyeContent::LEFT_ONLY);

        result.is_made_twice |= is_right_copy_cleared;
    }

    for (const auto& target : in_target_vec)
    {
        TargetState& state = m_target_state_map.at(target.target_ptr);

        if (target.is_replaced)
        {
            state.content = (result.is_made_twice) ? EyeContent::SAME_PICTURE
                                                   : EyeContent::LEFT_ONLY;
        }

        state.has_right_copy |= result.is_made_twice;
    }

    return result;
}

Stereo::Core::EyeWritePlan Stereo::Core::EyeContentTracker::plan_copy(const void*          in_source_ptr,
                                                                      const WrittenTarget& in_destination)
{
    const EyeContent source_content = get_content(in_source_ptr);
    const auto       draw_mode      = (source_content == EyeContent::OWN_PICTURES) ? Analysis::Recipe::EyeDrawMode::EACH_EYE
                                                                                   : Analysis::Recipe::EyeDrawMode::ONCE;

    return plan_draw(draw_mode,
                     {in_destination});
}

Stereo::Core::EyeWritePlan Stereo::Core::EyeContentTracker::plan_draw(const Analysis::Recipe::EyeDrawMode& in_draw_mode,
                                                                      const std::vector<WrittenTarget>&    in_target_vec)
{
    EyeWritePlan result;

    result.is_made_twice = (in_draw_mode == Analysis::Recipe::EyeDrawMode::EACH_EYE);

    /* What each eye has of its own stays, so a draw that is the same for both is added to both. */
    for (const auto& target : in_target_vec)
    {
        const EyeContent content               = get_content(target.target_ptr);
        const bool       are_own_pictures_kept = (target.is_replaced == false                    &&
                                                  content            == EyeContent::OWN_PICTURES);

        result.is_made_twice |= are_own_pictures_kept;
    }

    for (const auto& target : in_target_vec)
    {
        TargetState& state = m_target_state_map[target.target_ptr];

        if (result.is_made_twice)
        {
            const bool is_copied = (target.is_replaced == false                 &&
                                    state.content      == EyeContent::LEFT_ONLY);

            if (is_copied)
            {
                result.copied_target_vec.push_back(target.target_ptr);
            }

            state.has_right_copy = true;
        }

        /* A draw that is the same for both eyes can still leave a different picture for each in all its targets, because it is tested against the depth of each. */
        state.content = (result.is_made_twice) ? EyeContent::OWN_PICTURES
                                               : EyeContent::LEFT_ONLY;
    }

    return result;
}
