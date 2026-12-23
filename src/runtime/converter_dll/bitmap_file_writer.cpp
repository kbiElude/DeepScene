/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "bitmap_file_writer.h"

#include <stdio.h>
#include <string.h>

bool Stereo::ConverterDLL::BitmapFileWriter::write(const std::string& in_path,
                                                   const uint32_t&    in_width,
                                                   const uint32_t&    in_height,
                                                   const bool&        in_is_top_row_first,
                                                   const uint8_t*     in_pixels_ptr)
{
    constexpr uint32_t HEADER_N_BYTES   = 54;
    constexpr uint32_t INFO_N_BYTES     = 40;
    constexpr uint16_t N_BITS_PER_PIXEL = 32;
    constexpr uint16_t N_PLANES         = 1;

    FILE*          file_ptr      = nullptr;
    const uint32_t n_pixel_bytes = in_width * in_height * static_cast<uint32_t>(sizeof(uint32_t) );
    bool           result        = false;

    ::fopen_s(&file_ptr,
               in_path.c_str(),
               "wb");

    if (file_ptr != nullptr)
    {
        uint8_t        header_u8vec54[HEADER_N_BYTES] = {'B', 'M'};
        const uint32_t file_n_bytes                   = HEADER_N_BYTES + n_pixel_bytes;
        const int32_t  signed_height                  = static_cast<int32_t>(in_height);
        const int32_t  bitmap_height                  = (in_is_top_row_first) ? -signed_height /* the bottom row is first unless the height is negative */
                                                                              :  signed_height;

        ::memcpy(header_u8vec54 + 2,  &file_n_bytes,     sizeof(file_n_bytes) );
        ::memcpy(header_u8vec54 + 10, &HEADER_N_BYTES,   sizeof(HEADER_N_BYTES) );
        ::memcpy(header_u8vec54 + 14, &INFO_N_BYTES,     sizeof(INFO_N_BYTES) );
        ::memcpy(header_u8vec54 + 18, &in_width,         sizeof(in_width) );
        ::memcpy(header_u8vec54 + 22, &bitmap_height,    sizeof(bitmap_height) );
        ::memcpy(header_u8vec54 + 26, &N_PLANES,         sizeof(N_PLANES) );
        ::memcpy(header_u8vec54 + 28, &N_BITS_PER_PIXEL, sizeof(N_BITS_PER_PIXEL) );

        const size_t n_header_bytes_written = ::fwrite(header_u8vec54,
                                                       1, /* size of an element */
                                                       HEADER_N_BYTES,
                                                       file_ptr);
        const size_t n_pixel_bytes_written  = ::fwrite(in_pixels_ptr,
                                                       1, /* size of an element */
                                                       n_pixel_bytes,
                                                       file_ptr);

        result = (n_header_bytes_written == HEADER_N_BYTES &&
                  n_pixel_bytes_written  == n_pixel_bytes);

        ::fclose(file_ptr);
    }

    return result;
}
