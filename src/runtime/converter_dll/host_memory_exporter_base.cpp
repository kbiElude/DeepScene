/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "host_memory_exporter_base.h"
#include <windows.h>
#include <mmsystem.h>

Stereo::ConverterDLL::HostMemoryExporterBase::HostMemoryExporterBase(Stereo::Transport::FrameChannel*     inout_channel_ptr,
                                                                     const Analysis::Recipe::FramePacing& in_frame_pacing)
    :m_channel_ptr    (inout_channel_ptr),
     m_frame_pacing   (in_frame_pacing),
     m_last_frame_qpc (0),
     m_uses_fine_timer(in_frame_pacing.mode                  == Analysis::Recipe::FramePacingMode::HOLD_TO_RATE ||
                       in_frame_pacing.max_frames_per_second >  0.0f)
{
    m_channel_ptr->set_offered_kinds(get_offered_kinds() );

    if (m_uses_fine_timer)
    {
        /* The default timer tick is about 15 ms, which is longer than a frame, so a sleep of one frame would last a whole tick. Without a 1 ms
         * timer period the application would be held to about half its intended rate.
         */
        ::timeBeginPeriod(1);
    }
}

Stereo::ConverterDLL::HostMemoryExporterBase::~HostMemoryExporterBase()
{
    if (m_uses_fine_timer)
    {
        ::timeEndPeriod(1);
    }
}

Stereo::Transport::FrameChannel* Stereo::ConverterDLL::HostMemoryExporterBase::get_channel_ptr() const
{
    return m_channel_ptr;
}

float Stereo::ConverterDLL::HostMemoryExporterBase::get_held_frame_rate(const bool& in_is_paced_by_screen) const
{
    const bool  is_held_for_want_of_screen = (in_is_paced_by_screen == false &&
                                              m_frame_pacing.mode   == Analysis::Recipe::FramePacingMode::HOLD_TO_RATE);
    const float ceiling                     = m_frame_pacing.max_frames_per_second;
    float       result                      = (is_held_for_want_of_screen) ? m_frame_pacing.frames_per_second
                                                                           : 0.0f;

    if (ceiling >  0.0f    &&
        (result == 0.0f    ||
         result >  ceiling) )
    {
        result = ceiling;
    }

    return result;
}

Stereo::Transport::TransportKindMask Stereo::ConverterDLL::HostMemoryExporterBase::get_offered_kinds() const
{
    return static_cast<Stereo::Transport::TransportKindMask>(Stereo::Transport::TransportKind::HOST_MEMORY);
}

void Stereo::ConverterDLL::HostMemoryExporterBase::hold_to_frame_rate(const int64_t& in_n_frames_per_second)
{
    constexpr LONGLONG N_MILLISECONDS_PER_SECOND = 1000;

    LARGE_INTEGER frequency;
    LARGE_INTEGER now;

    ::QueryPerformanceFrequency(&frequency);
    ::QueryPerformanceCounter  (&now);

    const LONGLONG frame_n_ticks = frequency.QuadPart / in_n_frames_per_second;
    const LONGLONG due_qpc       = m_last_frame_qpc + frame_n_ticks;

    if (m_last_frame_qpc != 0       &&
        now.QuadPart     <  due_qpc)
    {
        ::Sleep(static_cast<DWORD>( (due_qpc - now.QuadPart) * N_MILLISECONDS_PER_SECOND / frequency.QuadPart) );
    }

    ::QueryPerformanceCounter(&now);

    m_last_frame_qpc = now.QuadPart;
}

bool Stereo::ConverterDLL::HostMemoryExporterBase::is_host_memory_negotiated() const
{
    /* A consumer which takes a better kind takes host memory too, for the frames that cannot go the better way. */
    return ((m_channel_ptr->get_accepted_kinds() & static_cast<Stereo::Transport::TransportKindMask>(Stereo::Transport::TransportKind::HOST_MEMORY) ) != 0);
}

void Stereo::ConverterDLL::HostMemoryExporterBase::restart_frame_rate_clock()
{
    LARGE_INTEGER now;

    ::QueryPerformanceCounter(&now);

    m_last_frame_qpc = now.QuadPart;
}

bool Stereo::ConverterDLL::HostMemoryExporterBase::pace()
{
    /* If the program that shows the images keeps time, it says when the next frame is due. Otherwise there is nothing to keep time by: no program
     * shows the images, or it does not say when (a window shows frames as they arrive), or the window is not flipped. The recipe then says whether
     * the application is held to a rate, because otherwise the timing of its music would differ from what is shown. A ceiling of the recipe holds
     * the application with a screen too.
     */
    const bool is_negotiated      = is_host_memory_negotiated();
    bool       is_paced_by_screen = false;

    if (is_negotiated)
    {
        is_paced_by_screen = wait_for_screen();
    }

    const float held_frame_rate = get_held_frame_rate(is_paced_by_screen);

    if (held_frame_rate > 0.0f)
    {
        hold_to_frame_rate(static_cast<int64_t>(held_frame_rate) );
    }
    else
    {
        /* If a screen stops keeping time, the limiter counts the next frame from this one. */
        restart_frame_rate_clock();
    }

    return is_paced_by_screen;
}

bool Stereo::ConverterDLL::HostMemoryExporterBase::wait_for_screen()
{
    /* The screen asks for a frame about every 14 ms. A wait much longer than a few of those intervals means that the screen is not asking. */
    constexpr uint32_t TIMEOUT_N_MILLISECONDS = 100;

    return m_channel_ptr->wait_for_pace(TIMEOUT_N_MILLISECONDS);
}
