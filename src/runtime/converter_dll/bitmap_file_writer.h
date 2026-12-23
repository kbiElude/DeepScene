/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_BITMAP_FILE_WRITER_H
#define STEREO_CONVERTERDLL_BITMAP_FILE_WRITER_H

#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Writes an image to a BMP file, for the debugging aids of the converter. Each pixel has 8 bits for each of B, G, R and A, and no bytes are between the rows. */
        class BitmapFileWriter
        {
        public:
            /* Returns false if the file cannot be written. */
            static bool write(const std::string& in_path,
                              const uint32_t&    in_width,
                              const uint32_t&    in_height,
                              const bool&        in_is_top_row_first,
                              const uint8_t*     in_pixels_ptr);
        };
    }
}

#endif /* STEREO_CONVERTERDLL_BITMAP_FILE_WRITER_H */
