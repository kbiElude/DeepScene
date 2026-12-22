/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "overlay_chunk_source.h"

Stereo::Replay::EngineDLL::OverlayChunkSource::OverlayChunkSource(const ::Replay::ReplayEngineDLL::IChunkSource& in_base)
    :m_base(in_base)
{
    /* Stub */
}

const Capture::APIDumpLoader::DataChunk* Stereo::Replay::EngineDLL::OverlayChunkSource::get_data_chunk_ptr(const uint32_t& in_data_chunk_id) const
{
    const Capture::APIDumpLoader::DataChunk* result_ptr = nullptr;

    if (m_chunk_map_ptr != nullptr)
    {
        const auto chunk_iterator = m_chunk_map_ptr->find(in_data_chunk_id);

        if (chunk_iterator != m_chunk_map_ptr->end() )
        {
            result_ptr = &chunk_iterator->second;
        }
    }

    if (result_ptr == nullptr)
    {
        result_ptr = m_base.get_data_chunk_ptr(in_data_chunk_id);
    }

    return result_ptr;
}

uint32_t Stereo::Replay::EngineDLL::OverlayChunkSource::get_pointer_n_bytes() const
{
    return m_base.get_pointer_n_bytes();
}

void Stereo::Replay::EngineDLL::OverlayChunkSource::set_chunk(const uint32_t&                          in_data_chunk_id,
                                                              const Capture::APIDumpLoader::DataChunk& in_chunk)
{
    if (m_chunk_map_ptr == nullptr)
    {
        m_chunk_map_ptr.reset(new ChunkMap() );
    }

    (*m_chunk_map_ptr)[in_data_chunk_id] = in_chunk;
}
