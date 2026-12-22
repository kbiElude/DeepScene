/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_MODELVIEW_KEEPER_H
#define STEREO_REPLAY_ENGINEDLL_MODELVIEW_KEEPER_H

#include "common/types.h"
#include <array>
#include <stdint.h>

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* Keeps the model-view matrix that was read from the device for the draws that follow, because asking the driver for it before each of thousands of small
             * blocks is slow. The matrix is kept only over glBegin, glEnd and the vertex spans between them, which cannot change it.
             */
            class ModelviewKeeper
            {
            public:
                ModelviewKeeper();

                /* Whoever changes the matrix other than with a call that on_call_made() is told of has to say so. */
                void forget      ();

                /* False if the matrix has to be read. in_thread_id: of the call that needs it. Another thread may have another context. */
                bool get         (const uint32_t&                    in_thread_id,
                                  std::array<float, 16>*             out_modelview_f32mat_ptr) const;
                void keep        (const uint32_t&                    in_thread_id,
                                  const std::array<float, 16>&       in_modelview_f32mat);

                /* For every call of the frame that is not in a vertex span, after it was made. */
                void on_call_made(const APIInterceptor::APIFunction& in_function);

            private:
                bool                  m_has_modelview;
                std::array<float, 16> m_modelview_f32mat;
                uint32_t              m_thread_id;
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_MODELVIEW_KEEPER_H */
