/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Collects what the front ends report about textures (see ITextureSink) for the timeline of a .textures file: the events in the order they
 * arrive, and for each upload that carries data, the place of its content in the table of blobs.
 */
#ifndef APIDUMPTEXTURES_TEXTURE_COLLECTOR_H
#define APIDUMPTEXTURES_TEXTURE_COLLECTOR_H

#include "analysis/api_dump_textures/i_texture_sink.h"
#include "analysis/api_dump_textures/texture_blob_table.h"
#include <vector>

namespace Analysis
{
    namespace APIDumpTextures
    {
        class TextureCollector : public ITextureSink
        {
        public:
            /* The collector does not own the table. The table must outlive the collector. */
            explicit TextureCollector(TextureBlobTable* in_blob_table_ptr);

            /* The events so far, in call order. */
            const std::vector<TextureEvent>& get_event_vec() const;

            void on_texture_event(const TextureEvent& in_event,
                                  const uint8_t*      in_data_ptr,
                                  const size_t&       in_n_data_bytes,
                                  const uint32_t&     in_data_chunk_id) override;

        private:
            TextureBlobTable*         m_blob_table_ptr;
            std::vector<TextureEvent> m_event_vec;
        };
    }
}

#endif /* APIDUMPTEXTURES_TEXTURE_COLLECTOR_H */
