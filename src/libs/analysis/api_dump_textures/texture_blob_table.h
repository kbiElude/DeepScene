/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Builds the table of the contents of the uploads. The bytes stay in the workload: an entry names the data chunk that holds them, and records
 * their size and hashes, so that a reader can verify that the chunk it reads is the right one. Not thread-safe: use it from one thread at a time.
 */
#ifndef APIDUMPTEXTURES_TEXTURE_BLOB_TABLE_H
#define APIDUMPTEXTURES_TEXTURE_BLOB_TABLE_H

#include "analysis/api_dump_textures/types.h"
#include <map>
#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace Analysis
{
    namespace APIDumpTextures
    {
        class TextureBlobTable
        {
        public:
            /* Adds the content of a data chunk of the workload, and returns its index in the table. Adding the same chunk again returns the same index. */
            uint32_t add(const void*     in_data_ptr,
                         const size_t&   in_n_bytes,
                         const uint32_t& in_data_chunk_id);

            const std::vector<BlobEntry>& get_blob_vec() const;

            /* Computes the two hashes that identify a content (see BlobEntry): the hash of the bytes, and the hash of the length followed by the bytes. */
            static void compute_hashes(const void*   in_data_ptr,
                                       const size_t& in_n_bytes,
                                       uint64_t*     out_content_hash_ptr,
                                       uint64_t*     out_length_hash_ptr);

        private:
            std::vector<BlobEntry>       m_blob_vec;
            std::map<uint32_t, uint32_t> m_index_by_chunk_map;
        };
    }
}

#endif /* APIDUMPTEXTURES_TEXTURE_BLOB_TABLE_H */
