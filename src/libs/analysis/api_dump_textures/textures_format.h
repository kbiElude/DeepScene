/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Layout of a .textures file. Integers are little-endian.
 *
 *   file := FileHeader section*   (an AnalysisFileHeader: magic, file version, analysis version; SectionedFile sections, in this order, once each)
 *
 *   META  the workload (name, size, hashes of start, middle and end)
 *   RSRC  the resources, as in a .passes file (see PassesSerializer::serialize_resources)
 *   BLOB  the contents of the uploads: data chunk, size, hashes
 *   EVNT  the texture events, in call order
 *
 * Upload bytes are already in the workload and are not copied: the table names the data chunk and records its size and hashes for verification.
 * Rendered content is not in the workload: a SNAPSHOT event marks the first read of a changed level, and says nothing of its bytes. The window
 * (swap chain) has no content.
 */
#ifndef APIDUMPTEXTURES_TEXTURES_FORMAT_H
#define APIDUMPTEXTURES_TEXTURES_FORMAT_H

#include "analysis/api_dump_analysis/sectioned_file.h"
#include <stdint.h>

namespace Analysis
{
    namespace APIDumpTextures
    {
        namespace TexturesFormat
        {
            constexpr uint32_t ANALYSIS_VERSION = 1;
            constexpr uint32_t FILE_VERSION     = 2;
            constexpr char     MAGIC[8]         = {'A', 'P', 'I', 'D', 'T', 'E', 'X', 'F'};

            constexpr uint32_t TAG_BLOB = Analysis::APIDumpAnalysis::make_section_tag('B', 'L', 'O', 'B');
            constexpr uint32_t TAG_EVNT = Analysis::APIDumpAnalysis::make_section_tag('E', 'V', 'N', 'T');
            constexpr uint32_t TAG_META = Analysis::APIDumpAnalysis::make_section_tag('M', 'E', 'T', 'A');
            constexpr uint32_t TAG_RSRC = Analysis::APIDumpAnalysis::make_section_tag('R', 'S', 'R', 'C');

            typedef Analysis::APIDumpAnalysis::AnalysisFileHeader FileHeader;
        }
    }
}

#endif /* APIDUMPTEXTURES_TEXTURES_FORMAT_H */
