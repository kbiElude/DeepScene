/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "draw_start_list.h"

#include <algorithm>

Stereo::Replay::EngineDLL::DrawStartList::DrawStartList()
    :m_n_next(0)
{
    /* Stub */
}

void Stereo::Replay::EngineDLL::DrawStartList::add(const uint64_t& in_first_call_index,
                                                   const size_t&   in_n_draw)
{
    const DrawStart draw_start(in_first_call_index,
                               in_n_draw);

    if (m_draw_start_vec.empty()                                  ||
        m_draw_start_vec.back().first      < in_first_call_index)
    {
        m_draw_start_vec.push_back(draw_start);
    }
    else
    {
        /* The last entry is at or after the call, so there is an entry at the position. */
        const size_t n_position = find_position(in_first_call_index);

        if (m_draw_start_vec.at(n_position).first == in_first_call_index)
        {
            m_draw_start_vec.at(n_position) = draw_start;
        }
        else
        {
            m_draw_start_vec.insert(m_draw_start_vec.begin() + n_position,
                                    draw_start);
        }
    }

    m_n_next = 0;
}

void Stereo::Replay::EngineDLL::DrawStartList::clear()
{
    m_draw_start_vec.clear();

    m_n_next = 0;
}

bool Stereo::Replay::EngineDLL::DrawStartList::find(const uint64_t& in_call_index,
                                                    size_t*         out_n_draw_ptr)
{
    bool result = false;

    /* The frame is executed again, or the call was put off to the end of the frame. */
    if (m_n_next                                  >  0              &&
        m_draw_start_vec.at(m_n_next - 1).first   >= in_call_index)
    {
        m_n_next = find_position(in_call_index);
    }

    while (m_n_next                             < m_draw_start_vec.size() &&
           m_draw_start_vec.at(m_n_next).first  < in_call_index)
    {
        m_n_next++;
    }

    if (m_n_next < m_draw_start_vec.size() )
    {
        const auto& draw_start = m_draw_start_vec.at(m_n_next);

        if (draw_start.first == in_call_index)
        {
            *out_n_draw_ptr = draw_start.second;
            result          = true;
        }
    }

    return result;
}

size_t Stereo::Replay::EngineDLL::DrawStartList::find_position(const uint64_t& in_call_index) const
{
    const auto is_before_call_func = [](const DrawStart& in_draw_start,
                                        const uint64_t&  in_index)
    {
        return (in_draw_start.first < in_index);
    };

    const auto iterator = std::lower_bound(m_draw_start_vec.begin(),
                                           m_draw_start_vec.end  (),
                                           in_call_index,
                                           is_before_call_func);

    return static_cast<size_t>(iterator - m_draw_start_vec.begin() );
}
