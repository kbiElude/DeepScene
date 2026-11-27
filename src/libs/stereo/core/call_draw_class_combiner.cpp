/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/core/call_draw_class_combiner.h"

Stereo::Core::CallDrawClassCombiner::CallDrawClassCombiner()
    :m_class_bits          (0),
     m_is_every_draw_pushed(true)
{
    /* Stub */
}

void Stereo::Core::CallDrawClassCombiner::add(const Analysis::Recipe::DrawClass& in_draw_class,
                                              const bool&                        in_is_pushed)
{
    m_class_bits          |= 1u << static_cast<uint32_t>(in_draw_class);
    m_is_every_draw_pushed = m_is_every_draw_pushed &&
                             in_is_pushed;
}

Analysis::Recipe::DrawClass Stereo::Core::CallDrawClassCombiner::get_draw_class() const
{
    constexpr uint32_t AFFECTED_BIT   = 1u << static_cast<uint32_t>(Analysis::Recipe::DrawClass::AFFECTED);
    constexpr uint32_t UNAFFECTED_BIT = 1u << static_cast<uint32_t>(Analysis::Recipe::DrawClass::UNAFFECTED);

    Analysis::Recipe::DrawClass result = Analysis::Recipe::DrawClass::SKIPPED;

    if ( (m_class_bits & AFFECTED_BIT) != 0)
    {
        result = Analysis::Recipe::DrawClass::AFFECTED;
    }
    else
    if ( (m_class_bits & UNAFFECTED_BIT) != 0)
    {
        result = Analysis::Recipe::DrawClass::UNAFFECTED;
    }

    return result;
}

bool Stereo::Core::CallDrawClassCombiner::has_draws() const
{
    return (m_class_bits != 0);
}

bool Stereo::Core::CallDrawClassCombiner::has_many_classes() const
{
    /* More than one bit is set. */
    return ( (m_class_bits & (m_class_bits - 1) ) != 0);
}

bool Stereo::Core::CallDrawClassCombiner::is_pushed() const
{
    return (has_draws()            &&
            m_is_every_draw_pushed);
}
