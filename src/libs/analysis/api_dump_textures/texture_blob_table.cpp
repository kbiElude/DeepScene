/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_textures/texture_blob_table.h"

#include "utils/hashing/stable_hasher.h"

uint32_t Analysis::APIDumpTextures::TextureBlobTable::add(const void*     in_data_ptr,
                                                          const size_t&   in_n_bytes,
                                                          const uint32_t& in_data_chunk_id)
{
    const auto found_iterator = m_index_by_chunk_map.find(in_data_chunk_id);
    uint32_t   result         = 0;

    if (found_iterator != m_index_by_chunk_map.end() )
    {
        result = found_iterator->second;
    }
    else
    {
        BlobEntry entry;

        compute_hashes(in_data_ptr,
                       in_n_bytes,
                      &entry.content_hash,
                      &entry.length_hash);

        entry.data_chunk_id = in_data_chunk_id;
        entry.n_raw_bytes   = in_n_bytes;

        result = static_cast<uint32_t>(m_blob_vec.size() );

        m_index_by_chunk_map[in_data_chunk_id] = result;

        m_blob_vec.push_back(entry);
    }

    return result;
}

const std::vector<Analysis::APIDumpTextures::BlobEntry>& Analysis::APIDumpTextures::TextureBlobTable::get_blob_vec() const
{
    return m_blob_vec;
}

void Analysis::APIDumpTextures::TextureBlobTable::compute_hashes(const void*   in_data_ptr,
                                                                 const size_t& in_n_bytes,
                                                                 uint64_t*     out_content_hash_ptr,
                                                                 uint64_t*     out_length_hash_ptr)
{
    Utils::Hashing::StableHasher length_hasher;

    *out_content_hash_ptr = Utils::Hashing::StableHasher::hash_bytes(in_data_ptr,
                                                                     in_n_bytes);

    length_hasher.add_u64  (in_n_bytes);
    length_hasher.add_bytes(in_data_ptr,
                            in_n_bytes);

    *out_length_hash_ptr = length_hasher.get_digest();
}
