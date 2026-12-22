/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Texture content events of a workload, in call order, and where in the workload the bytes of the uploads are.
 * Uses analysis vocabulary (resources, mip levels, layers), not API terms.
 */
#ifndef APIDUMPTEXTURES_TYPES_H
#define APIDUMPTEXTURES_TYPES_H

#include "analysis/api_dump_analysis/types.h"
#include "utils/graphics/texture_format.h"
#include <stdint.h>
#include <vector>

namespace Analysis
{
    namespace APIDumpTextures
    {
        /* What an event does to a texture. Values are stored in files. */
        enum class TextureEventKind : uint8_t
        {
            UPLOAD        = 0, /* application bytes become the content of a level region (the blob)                    */
            RENDER_WRITE  = 1, /* content comes from rendering (framebuffer or target copy); no bytes                       */
            GENERATE_MIPS = 2, /* levels below generated_from_level are generated from that level                      */
            SNAPSHOT      = 3  /* first read of a rendered level since it changed; no bytes                            */
        };

        /* The content of an upload, which stays in the workload. Hashes and size describe the bytes, so a reader can verify them. */
        struct BlobEntry
        {
            uint64_t content_hash  = 0;
            uint32_t data_chunk_id = 0; /* chunk number in the dump */
            uint64_t length_hash   = 0; /* hash of length and bytes: contents are equal only if both hashes and the length match */
            uint64_t n_raw_bytes   = 0;
        };

        /* Upload byte layout, as recorded by the front end. api_format and api_type are meaningful to that front end only.
         * Row pitch is in bytes between rows of pieces (a texel, or a block for compressed formats; see TextureFormatInfo).
         */
        struct SourceLayout
        {
            uint32_t api_format         = 0;
            uint32_t api_type           = 0;
            uint32_t row_pitch_n_bytes  = 0; /* 0 means that the rows follow each other without padding */
        };

        /* Selects every sample of a multisampled texture; the content holds the samples one after another, each as large as the region with
         * its layers. A texture that is not multisampled has only sample 0.
         */
        constexpr uint32_t ALL_SAMPLES = UINT32_MAX;
        constexpr uint32_t NO_BLOB     = UINT32_MAX;

        /* Something that happens to part of a texture. A layer is an array slice, a volume slice or a cube face (order +X, -X, +Y, -Y, +Z, -Z;
         * a cube array has six layers per cube).
         * Covers layer_count layers from destination.layer, each over the region x, y, width, height. The blob lists layers one after another,
         * row by row as the layout says.
         * Extents (region, level size) are in texels; Utils::Graphics::TextureFormats::get_n_bytes gives bytes. A level smaller than a block
         * takes one block. For compressed formats the region starts on a block and ends on a block or the level edge.
         */
        struct TextureEvent
        {
            uint32_t                                blob_index           = NO_BLOB;
            uint64_t                                call_index           = 0;
            Analysis::APIDumpAnalysis::ResourceView destination;
            uint64_t                                frame_index          = 0;
            uint32_t                                generated_from_level = 0;     /* GENERATE_MIPS only: levels below this one, in every layer */
            uint32_t                                height               = 0;
            TextureEventKind                        kind                 = TextureEventKind::UPLOAD;
            uint32_t                                layer_count          = 1;     /* counted from destination.layer; at least 1 */
            SourceLayout                            layout;

            /* The level as it is after the event: its size and format are those of the last event that names it. A volume's depth halves with
             * each level; an array has the same layer count in every level.
             */
            uint32_t                                level_api_format     = 0;     /* meaningful to the front end only */
            uint32_t                                level_depth_or_layer_count = 1;
            Utils::Graphics::TextureFormat          level_format         = Utils::Graphics::TextureFormat::UNKNOWN;
            uint32_t                                level_height         = 0;
            uint32_t                                level_width          = 0;

            /* RENDER_WRITE and SNAPSHOT of a multisampled texture: the sample, or ALL_SAMPLES. */
            uint32_t                                sample_index         = 0;
            Analysis::APIDumpAnalysis::ResourceView source;                       /* RENDER_WRITE only; no resource = the window (never stored) */
            uint32_t                                width                = 0;
            uint32_t                                x                    = 0;
            uint32_t                                y                    = 0;
        };

        /* No limit: as last frame or call, counts all events. */
        constexpr uint64_t NO_LIMIT = UINT64_MAX;

        /* Events are counted up to and including last_frame_index and last_call_index. */
        struct LevelCut
        {
            uint64_t last_call_index  = NO_LIMIT;
            uint64_t last_frame_index = NO_LIMIT;
        };

        /* A texel rectangle of a layer run of a level, provided by one event and not overwritten by a later one. */
        struct LevelPiece
        {
            uint32_t event_index = 0; /* in TextureTimeline::event_vec */
            uint32_t first_layer = 0;
            uint32_t height      = 0;
            uint32_t layer_count = 1;
            uint32_t width       = 0;
            uint32_t x           = 0;
            uint32_t y           = 0;
        };

        /* Which event made each part of a level at a point of the timeline. Uncovered parts were never written. RENDER_WRITE pieces have
         * no bytes; they mark where a snapshot has to be read.
         */
        struct LevelContent
        {
            bool                    has_level                  = false; /* an event sized the level, at or before the cut */
            bool                    has_snapshot               = false;
            uint32_t                level_depth_or_layer_count = 1;
            Utils::Graphics::TextureFormat level_format        = Utils::Graphics::TextureFormat::UNKNOWN;
            uint32_t                level_height               = 0;
            uint32_t                level_width                = 0;
            std::vector<LevelPiece> piece_vec;
            uint32_t                snapshot_event_index       = 0;     /* last SNAPSHOT of the level, at or before the cut */
        };

        /* Everything in a .textures file. */
        struct TextureTimeline
        {
            std::vector<BlobEntry>                           blob_vec;
            std::vector<TextureEvent>                        event_vec;
            std::vector<Analysis::APIDumpAnalysis::Resource> resource_vec;
            Analysis::APIDumpAnalysis::WorkloadReference     workload_reference;
        };
    }
}

#endif /* APIDUMPTEXTURES_TYPES_H */
