/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_VERTEX_SPAN_READER_H
#define STEREO_REPLAY_ENGINEDLL_VERTEX_SPAN_READER_H

#include "capture/api_dump_loader/api_dump_loader.h"
#include "i_chunk_source.h"
#include <stdint.h>
#include "stereo/OpenGL/types.h"

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* Finds the calls of a frame that can be kept in a vertex span (see FrameItem): those of an open glBegin..glEnd block that only give a vertex, a color, a
             * normal or a texture coordinate as floats. Every other call is an ordinary one.
             */
            class VertexSpanReader
            {
            public:
                VertexSpanReader();

                /* No block is open from now on. */
                void close();

                /* Follows an ordinary call. in_opens_block: the call is a glBegin that opened a block whose vertices can be counted
                 * (see AnalysisSession::can_count_block_vertices).
                 */
                void on_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                             const bool&                                  in_opens_block);

                /* Reads a call that can be kept in a span. Returns false if the call is an ordinary one. */
                bool read(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                          const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                          Stereo::OpenGL::RecordedCall*                  out_call_ptr) const;

            private:
                bool     m_is_open;
                uint32_t m_thread_id; /* the thread that opened the block */
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_VERTEX_SPAN_READER_H */
