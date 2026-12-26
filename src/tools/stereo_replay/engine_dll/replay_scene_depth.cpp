/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "replay_scene_depth.h"

Stereo::Replay::EngineDLL::ReplaySceneDepth::ReplaySceneDepth(const Analysis::Recipe::RecipeApplier& in_applier)
    :m_applier           (in_applier),
     m_depth_strength    (0.0f),
     m_last_timestamp_qpc(0)
{
    reset();
}

void Stereo::Replay::EngineDLL::ReplaySceneDepth::add_pass_depths(const float*  in_depth_ptr,
                                                                  const size_t& in_n_depths,
                                                                  const bool&   in_is_depth_unwritten)
{
    m_measurer_ptr->add_result_now(in_depth_ptr,
                                   in_n_depths,
                                   in_is_depth_unwritten);
}

bool Stereo::Replay::EngineDLL::ReplaySceneDepth::end_pass()
{
    return m_measurer_ptr->end_pass();
}

Stereo::Replay::EngineDLL::DrawDepth Stereo::Replay::EngineDLL::ReplaySceneDepth::get_draw_depth() const
{
    const auto& model = m_tracker_ptr->get_model();
    DrawDepth   result;

    result.convergence_distance = model.get_effective_convergence_distance();
    result.eye_separation       = model.get_effective_eye_separation      ();

    /* The effective separation is already within the limit of the scene, and the shift of a camera is that of every other draw. */
    result.anchor_distance      = result.convergence_distance;
    result.anchor_separation    = result.eye_separation;
    result.separation_limit     = 0.0f;

    return result;
}

bool Stereo::Replay::EngineDLL::ReplaySceneDepth::needs_projection() const
{
    return m_measurer_ptr->needs_projection();
}

void Stereo::Replay::EngineDLL::ReplaySceneDepth::on_affected_draw(const std::array<float, 16>& in_projection_f32mat)
{
    m_measurer_ptr->on_affected_draw(in_projection_f32mat);
}

void Stereo::Replay::EngineDLL::ReplaySceneDepth::on_draw(const uint64_t& in_signature_key)
{
    m_tracker_ptr->get_model_ptr()->set_draw_convergence_distance(m_applier.get_convergence_distance(in_signature_key) );
}

void Stereo::Replay::EngineDLL::ReplaySceneDepth::on_frame_ended(const uint64_t& in_shape_key,
                                                                 const uint64_t& in_timestamp_qpc,
                                                                 const uint64_t& in_qpc_frequency)
{
    /* Live playback reads the depth without waiting for it, so that the depth of a frame arrives when the next one ends. */
    constexpr uint32_t DEPTH_LAG = 1;

    Stereo::Core::DepthRange range;
    float                    x_scale = 0.0f;

    if (m_last_timestamp_qpc != 0                    &&
        in_timestamp_qpc     >  m_last_timestamp_qpc &&
        in_qpc_frequency     >  0)
    {
        const double frame_seconds = static_cast<double>(in_timestamp_qpc - m_last_timestamp_qpc) / static_cast<double>(in_qpc_frequency);

        m_tracker_ptr->set_frame_interval_seconds(static_cast<float>(frame_seconds) );
    }

    m_last_timestamp_qpc = in_timestamp_qpc;

    m_measurer_ptr->end_frame(DEPTH_LAG);

    const bool has_depth = m_measurer_ptr->take_ready(&range,
                                                      &x_scale);

    m_tracker_ptr->on_frame_ended(in_shape_key,
                                  has_depth,
                                  range,
                                  x_scale,
                                  DEPTH_LAG);
}

void Stereo::Replay::EngineDLL::ReplaySceneDepth::reset()
{
    const auto& comfort = m_applier.get_comfort();

    m_last_timestamp_qpc = 0;

    m_measurer_ptr.reset(new Stereo::Core::PassDepthMeasurer(comfort.measures_depth,
                                                             comfort.near_fraction) );
    m_tracker_ptr.reset (new Stereo::Core::SceneDepthTracker(m_applier) );

    set_depth_strength(m_depth_strength);
}

void Stereo::Replay::EngineDLL::ReplaySceneDepth::set_depth_strength(const float& in_depth_strength)
{
    if (m_tracker_ptr->get_model_ptr()->set_depth_strength(in_depth_strength) )
    {
        m_depth_strength = in_depth_strength;
    }
}
