/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_GL_FRAME_EXPORTER_H
#define STEREO_CONVERTERDLL_GL_FRAME_EXPORTER_H

#include "gl_shared_image_writer.h"
#include "host_memory_exporter_base.h"
#include "session_log.h"
#include "types.h"
#include "utils/parallel/job_thread.h"
#include <memory>
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Passes the eye images of an OpenGL application to the channel. If the program that shows them takes shared textures, the graphics
         * card copies them into those (see GLSharedImageWriter). Otherwise, and until the textures are there, they go through host memory: the
         * converter reads them from its framebuffers into mapped buffers (see GLFrameReader), and the exporter only flips the rows, because
         * OpenGL stores the bottom row first. A thread of its own does this while the application goes on with the next frame. A frame that is
         * handed over while the thread is still working on the previous one is left out.
         *
         * The source (see ExportSource) holds a GLFrameImages in the left surface, and any non-null pointer in the right surface. For host
         * memory the exporter keeps a copy of the images, with the token that marks the memory as in use, until the thread has finished.
         */
        class GLFrameExporter : public HostMemoryExporterBase
        {
        public:
            /* The channel and the log must outlive the exporter. The exporter says on the channel what it offers. An exporter that may not
             * share is for a run that needs the pixels of every frame, and passes them through host memory only.
             */
            GLFrameExporter(Stereo::Transport::FrameChannel*     inout_channel_ptr,
                            const Analysis::Recipe::FramePacing& in_frame_pacing,
                            const SessionLog&                    in_log,
                            const bool&                          in_may_share);

            ~GLFrameExporter() override;

            GLFrameExporter(const GLFrameExporter&)            = delete;
            GLFrameExporter& operator=(const GLFrameExporter&) = delete;

            /* EXPORTED: the card was told to copy the images into a shared texture, or the thread accepted the frame to copy to the channel.
             * NOT_READY: the other side has not said which kinds it accepts, or the thread is still working on the previous frame. FAILED: the
             * images are larger than the channel accepts, or cannot be written to the shared textures.
             */
            Stereo::Transport::ExportStatus export_frame(const uint64_t&                        in_frame_index,
                                                         const Stereo::Transport::ExportSource& in_source) override;

            Stereo::Transport::TransportKindMask get_offered_kinds() const override;

            /* Call it once per frame, with the application's context current. True if the frame can be handed over in the framebuffers (see
             * GLFrameImages::targets_ptr), without reading it first.
             */
            bool prepare_sharing(const GLEyeTargets& in_targets);

            void wait_for_pace() override;

            /* A debugging aid: writes the eye images, side by side, to a BMP file. */
            static bool write_debug_image(const GLFrameImages& in_images,
                                          const std::string&   in_path);

        private:
            static const uint32_t BYTES_PER_PIXEL;
            static const uint32_t N_EYES;

            /* What the thread copies. */
            struct Job
            {
                uint64_t      frame_index       = 0;
                GLFrameImages images;
                double        timestamp_seconds = 0.0;
            };

            /* What the thread does for each frame: copies the rows of the images of the job to the channel. */
            void write_job();

            /* Writes the rows of the image of one eye (8-bit B, G, R, A, bottom row first as OpenGL gives them) into the image of both eyes.
             * in_eye is the position of the eye across that image. If the rows are turned over, the last source row becomes the top destination
             * row. Otherwise the first source row does.
             */
            static void write_eye_rows(const uint8_t*  in_bgra_ptr,
                                       const uint32_t& in_width,
                                       const uint32_t& in_height,
                                       const uint32_t& in_eye,
                                       const bool&     in_is_turned_over,
                                       uint8_t*        out_destination_ptr,
                                       const uint32_t& in_pitch);

            Job                                         m_job;
            std::unique_ptr<Utils::Parallel::JobThread> m_job_thread_ptr;
            std::unique_ptr<GLSharedImageWriter>        m_shared_writer_ptr; /* null: the exporter may not share */
        };
    }
}

#endif /* STEREO_CONVERTERDLL_GL_FRAME_EXPORTER_H */
