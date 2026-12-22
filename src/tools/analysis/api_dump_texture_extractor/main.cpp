/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/extractor_program_runner.h"
#include "analysis/api_dump_analysis/frontends/analysis_session.h"
#include "analysis/api_dump_textures/texture_blob_table.h"
#include "analysis/api_dump_textures/texture_collector.h"
#include "analysis/api_dump_textures/textures_file.h"
#include "common/macros.h"
#include "extractor.h"
#include <stdio.h>
#include <stdlib.h>
#include <string>

void Analysis::APIDumpTextureExtractor::print_stats(const Analysis::APIDumpTextures::TextureTimeline& in_timeline)
{
    uint64_t n_generated_levels = 0;
    uint64_t n_render_writes    = 0;
    uint64_t n_snapshot_bytes   = 0;
    uint64_t n_snapshots        = 0;
    uint64_t n_uploads          = 0;
    uint64_t n_uploads_no_data  = 0;

    for (const auto& event : in_timeline.event_vec)
    {
        switch (event.kind)
        {
            case Analysis::APIDumpTextures::TextureEventKind::GENERATE_MIPS:
            {
                ++n_generated_levels;

                break;
            }

            case Analysis::APIDumpTextures::TextureEventKind::RENDER_WRITE:
            {
                ++n_render_writes;

                break;
            }

            case Analysis::APIDumpTextures::TextureEventKind::SNAPSHOT:
            {
                ++n_snapshots;

                /* The size of what rendering made at the snapshot points, which the file says nothing of. */
                n_snapshot_bytes += Utils::Graphics::TextureFormats::get_n_bytes(event.level_format,
                                                                                 event.width,
                                                                                 event.height) * event.layer_count;

                break;
            }

            case Analysis::APIDumpTextures::TextureEventKind::UPLOAD:
            {
                ++n_uploads;

                n_uploads_no_data += (event.blob_index == Analysis::APIDumpTextures::NO_BLOB) ? 1 : 0;

                break;
            }

            default:
            {
                AI_FAIL_UNSUPPORTED(event.kind);
            }
        }
    }

    fprintf(stdout,
            "Events:                  %llu\n"
            "  uploads:               %llu (%llu with no data: the level is given a size only)\n"
            "  render writes:         %llu (copies from the window)\n"
            "  generated levels:      %llu (made by the driver)\n"
            "  snapshot points:       %llu (where what rendering made is first read; %.1f MiB of pixels, which are not in the workload)\n"
            "Contents:                %llu (the pixels of the uploads, which stay in the workload)\n"
            "Resources:               %llu\n",
            static_cast<unsigned long long>(in_timeline.event_vec.size() ),
            static_cast<unsigned long long>(n_uploads),
            static_cast<unsigned long long>(n_uploads_no_data),
            static_cast<unsigned long long>(n_render_writes),
            static_cast<unsigned long long>(n_generated_levels),
            static_cast<unsigned long long>(n_snapshots),
            static_cast<double>(n_snapshot_bytes) / (1024.0 * 1024.0),
            static_cast<unsigned long long>(in_timeline.blob_vec.size() ),
            static_cast<unsigned long long>(in_timeline.resource_vec.size() ) );
}

void Analysis::APIDumpTextureExtractor::print_usage()
{
    fprintf(stdout,
            "Usage:\n"
            "\n"
            "APIDumpTextureExtractor drive:\\path\\to\\file.workload [-o file.textures] [--max-frames N]\n"
            "                        [--progress-interval SECONDS] [--stats] [--threads N]\n"
            "\n"
            "Finds what happens to the textures of a workload (the pixels that are given to a level, what is copied to one from the window, the levels that the driver\n"
            "makes, and the points where what rendering made is first read), and stores it in a .textures file. The pixels that the workload\n"
            "carries are left where they are in it: the file says where.\n"
            "\n"
            "  -o                         The file to write (default: the workload's name with .textures)\n"
            "  --max-frames N             Stop after the Nth frame (default: all of them)\n"
            "  --progress-interval        Seconds between progress lines (default: 5; 0: after every segment)\n"
            "  --stats                    Print what was found when done\n"
            "  --threads N                Threads that read the workload ahead of the analysis (default: the cores of the machine, up to 8; 0: none)\n"
            "\n"
            "Exit codes: 0 done, 1 bad arguments, 2 workload cannot be read, 3 file cannot be written.\n");
}

int Analysis::APIDumpTextureExtractor::run(int   in_argc,
                                           char* in_argv[])
{
    Analysis::APIDumpTextures::TextureBlobTable blob_table;
    Analysis::APIDumpTextures::TextureCollector collector(&blob_table);
    Analysis::APIDumpTextures::TextureTimeline  timeline;

    /* Without history: the textures need only the frames that the model builder keeps anyway. */
    Analysis::APIDumpAnalysis::Frontends::AnalysisSession session(false);

    Analysis::APIDumpAnalysis::ExtractorProgramRunner::Steps steps;

    session.set_texture_sink(&collector);

    steps.program_option_func = [](const std::string& in_argument,
                                   const bool&        in_has_next,
                                   const std::string& in_next_argument,
                                   bool*              out_is_known_ptr,
                                   bool*              out_uses_next_ptr,
                                   std::string*       out_error_ptr)
    {
        (void) in_has_next;
        (void) in_next_argument;

        bool result = true;

        *out_is_known_ptr  = false;
        *out_uses_next_ptr = false;

        if (in_argument == "--skip-chunks-above")
        {
            /* The pixels of an upload are in the data chunks. A skipped chunk is delivered as a chunk with no bytes, which looks the same as a chunk
             * that the dumper did not store. So no chunk may be skipped.
             */
            *out_error_ptr = "--skip-chunks-above is not for this program: the pixels of the uploads are in the data chunks, which are all read";

            result = false;
        }

        return result;
    };

    steps.after_read_func = [&](const Analysis::APIDumpAnalysis::ExtractorOptions&     in_options,
                                Analysis::APIDumpAnalysis::Frontends::AnalysisSession* inout_session_ptr,
                                const Analysis::APIDumpAnalysis::ExtractorProgress&    in_progress)
    {
        std::string                                  error;
        Analysis::APIDumpAnalysis::ExtractorExitCode exit_code = Analysis::APIDumpAnalysis::ExtractorExitCode::SUCCESS;

        {
            auto model = inout_session_ptr->take_model();

            timeline.blob_vec           = blob_table.get_blob_vec();
            timeline.event_vec          = collector.get_event_vec();
            timeline.resource_vec       = std::move(model.resource_vec);
            timeline.workload_reference = inout_session_ptr->get_workload_reference();
        }

        fprintf(stdout,
                "Read %llu calls in %.1fs; %llu events of the textures\n",
                static_cast<unsigned long long>(inout_session_ptr->get_summary().n_calls),
                in_progress.get_elapsed_seconds(),
                static_cast<unsigned long long>(timeline.event_vec.size() ) );

        if (Analysis::APIDumpTextures::TexturesFile::write(in_options.output_filename,
                                                           timeline,
                                                          &error) == false)
        {
            fprintf(stdout,
                    "Error: %s\n",
                    error.c_str() );

            exit_code = Analysis::APIDumpAnalysis::ExtractorExitCode::CANNOT_WRITE_OUTPUT;

            goto end;
        }

        /* Read the written file back and check that it matches the timeline in memory. A mismatch means a texture was stored incorrectly. */
        {
            Analysis::APIDumpTextures::TextureTimeline written_timeline;

            const bool is_read = Analysis::APIDumpTextures::TexturesFile::read(in_options.output_filename,
                                                                               &written_timeline,
                                                                               &error);

            if (is_read == false ||
                Analysis::APIDumpTextures::TexturesFile::write_bytes(written_timeline) != Analysis::APIDumpTextures::TexturesFile::write_bytes(timeline) )
            {
                fprintf(stdout,
                        "Error: %s does not read back as it was written%s%s\n",
                        in_options.output_filename.c_str(),
                        (is_read) ? "" : ": ",
                        (is_read) ? "" : error.c_str() );

                exit_code = Analysis::APIDumpAnalysis::ExtractorExitCode::CANNOT_WRITE_OUTPUT;

                goto end;
            }
        }

        fprintf(stdout,
                "Wrote %s\n",
                in_options.output_filename.c_str() );

        if (in_options.print_stats)
        {
            print_stats(timeline);
        }

end:
        return exit_code;
    };

    steps.print_usage_func = print_usage;

    /* The pixels of an upload are in the data chunks, so no data chunk is skipped (0 means that all chunks are read). */
    steps.profile.default_skip_data_chunks_above_n_bytes = 0;
    steps.profile.output_extension                       = ".textures";

    return static_cast<int>(Analysis::APIDumpAnalysis::ExtractorProgramRunner::run(in_argc,
                                                                                   in_argv,
                                                                                   steps,
                                                                                  &session) );
}

int main(int   in_argc,
         char* in_argv[])
{
    return Analysis::APIDumpTextureExtractor::run(in_argc,
                                                  in_argv);
}
