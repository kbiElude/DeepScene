/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "modelview_keeper.h"

Stereo::Replay::EngineDLL::ModelviewKeeper::ModelviewKeeper()
    :m_has_modelview   (false),
     m_modelview_f32mat({}),
     m_thread_id       (0)
{
    /* Stub */
}

void Stereo::Replay::EngineDLL::ModelviewKeeper::forget()
{
    m_has_modelview = false;
}

bool Stereo::Replay::EngineDLL::ModelviewKeeper::get(const uint32_t&        in_thread_id,
                                                     std::array<float, 16>* out_modelview_f32mat_ptr) const
{
    const bool result = (m_has_modelview                 &&
                         m_thread_id     == in_thread_id);

    if (result)
    {
        *out_modelview_f32mat_ptr = m_modelview_f32mat;
    }

    return result;
}

void Stereo::Replay::EngineDLL::ModelviewKeeper::keep(const uint32_t&              in_thread_id,
                                                      const std::array<float, 16>& in_modelview_f32mat)
{
    m_has_modelview    = true;
    m_modelview_f32mat = in_modelview_f32mat;
    m_thread_id        = in_thread_id;
}

void Stereo::Replay::EngineDLL::ModelviewKeeper::on_call_made(const APIInterceptor::APIFunction& in_function)
{
    if (in_function != APIInterceptor::APIFUNCTION_GL_GLBEGIN &&
        in_function != APIInterceptor::APIFUNCTION_GL_GLEND)
    {
        m_has_modelview = false;
    }
}
