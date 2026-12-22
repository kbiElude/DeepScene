/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "capture/api_dump_loader/api_info.h"
#include "present_skipper.h"

Stereo::Replay::EngineDLL::PresentSkipper::PresentSkipper(const HurriedFrameSelector* in_hurry_ptr)
    :m_hurry_ptr(in_hurry_ptr)
{
    /* Stub */
}

std::vector<Capture::APIDumpLoader::APIGroup> Stereo::Replay::EngineDLL::PresentSkipper::get_api_groups() const
{
    return std::vector<Capture::APIDumpLoader::APIGroup>({Capture::APIDumpLoader::APIGroup::D3D7,
                                                          Capture::APIDumpLoader::APIGroup::D3D8,
                                                          Capture::APIDumpLoader::APIGroup::D3D9,
                                                          Capture::APIDumpLoader::APIGroup::GDI32});
}

bool Stereo::Replay::EngineDLL::PresentSkipper::needs_vertex_calls() const
{
    return false;
}

void Stereo::Replay::EngineDLL::PresentSkipper::on_call_replayed(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                 const uint32_t&                              in_n_frame,
                                                                 const bool&                                  in_was_executed)
{
    (void) in_call;
    (void) in_n_frame;
    (void) in_was_executed;
}

bool Stereo::Replay::EngineDLL::PresentSkipper::should_execute_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                                                    const uint32_t&                              in_n_frame)
{
    const bool is_hurrying = m_hurry_ptr->is_hurrying(in_n_frame);
    bool       result      = true;

    if (is_hurrying)
    {
        const bool is_boundary = Capture::APIDumpLoader::is_frame_boundary(in_call);

        result = (is_boundary == false);
    }

    return result;
}
