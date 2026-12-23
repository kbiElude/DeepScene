/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_THREADED_HOST_MEMORY_EXPORTER_BASE_H
#define STEREO_CONVERTERDLL_THREADED_HOST_MEMORY_EXPORTER_BASE_H

#include "host_memory_exporter_base.h"
#include "types.h"
#include "utils/parallel/job_thread.h"
#include "utils/statistics/series_stats.h"
#include <array>
#include <memory>
#include <mutex>
#include <stdint.h>
#include <string>
#include <vector>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The base of the exporters that copy the images of a device to surfaces in the memory of the processor. A derived exporter has two sets of such surfaces, and knows how to
         * fill, lock and unlock them. This class says when: two threads copy the rows of one set to the channel, one for each eye, while the application goes on and the other set is
         * filled for the next frame.
         *
         * Called only from the thread of the application.
         */
        class ThreadedHostMemoryExporterBase : public HostMemoryExporterBase
        {
        public:
            ThreadedHostMemoryExporterBase           (const ThreadedHostMemoryExporterBase&) = delete;
            ThreadedHostMemoryExporterBase& operator=(const ThreadedHostMemoryExporterBase&) = delete;

            /* EXPORTED: frame read and on its way to the channel. NOT_READY: the other side has not accepted host memory.
             * FAILED: a surface cannot be read. */
            Stereo::Transport::ExportStatus export_frame(const uint64_t&                        in_frame_index,
                                                         const Stereo::Transport::ExportSource& in_source) override;

            std::string take_timing_text() override;

            void wait_for_pace() override;

        protected:
            static constexpr size_t N_EYES = 2;
            static constexpr size_t N_SETS = 2;

            /* The channel must outlive the exporter; the exporter announces on it what it offers. */
            ThreadedHostMemoryExporterBase(Stereo::Transport::FrameChannel*     inout_channel_ptr,
                                           const Analysis::Recipe::FramePacing& in_frame_pacing);

            ~ThreadedHostMemoryExporterBase() override;

            /* Locks the surfaces of the set for reading, which waits for the graphics card. They stay locked until unlock_images(). Returns false if one cannot be locked. */
            virtual bool lock_images(const uint32_t&  in_n_set,
                                     LockedEyeImages* out_images_ptr) = 0;

            /* Asks the device to copy the images of the source to the surfaces of the set, without waiting for it. Returns false if it refuses. */
            virtual bool request_images(const Stereo::Transport::ExportSource& in_source,
                                        const uint32_t&                        in_n_set) = 0;

            /* Ends the threads. The destructor of a derived exporter must call it before it releases its surfaces, which the threads read. */
            void stop_threads();

            /* Unlocks what is locked of the set, if anything. */
            virtual void unlock_images(const uint32_t& in_n_set) = 0;

        private:
            /* What the threads copy: the locked images of one frame, and the frame info for the channel. */
            struct Job
            {
                LockedEyeImages              images;
                Stereo::Transport::FrameInfo info;
                uint32_t                     n_set   = 0; /* that the images are in */
                Stereo::Core::PixelRect      picture;
            };

            /* Waits until the threads have finished the job, then unlocks its images. */
            void wait_for_job();

            /* Copies the rows of the image of one eye to the memory of the channel. */
            bool write_eye(const uint32_t& in_eye,
                           uint8_t*        out_destination_ptr,
                           const uint32_t& in_pitch);

            /* Copies the images of the job to the channel. Runs on the job thread, which copies the left eye itself. */
            void write_job();

            /* Copies the right eye of the job. Runs on the thread of the right eye. */
            void write_right_eye();

            std::array<std::vector<uint8_t>, N_EYES>    m_converted_u8_vec_array; /* one per eye, for the threads */
            uint8_t*                                    m_eye_destination_ptr;    /* where the thread of the right eye writes */
            bool                                        m_eye_is_ok;
            uint32_t                                    m_eye_pitch;
            std::unique_ptr<Utils::Parallel::JobThread> m_eye_thread_ptr;         /* copies the right eye, the job thread the left */
            Utils::Statistics::SeriesStats              m_issue_cost;             /* asking the device for the copies, ms */
            Job                                         m_job;
            std::unique_ptr<Utils::Parallel::JobThread> m_job_thread_ptr;         /* copies the frame to the channel */
            Utils::Statistics::SeriesStats              m_job_wait;               /* waiting for the job thread, ms */
            Utils::Statistics::SeriesStats              m_lock_cost;              /* locking the images, ms */
            uint32_t                                    m_next_set;
            Utils::Statistics::SeriesStats              m_pace_wait;              /* waiting for the screen, ms */
            std::mutex                                  m_series_mutex;           /* guards the timing series (the job thread adds, too) */
            Utils::Statistics::SeriesStats              m_write_cost;             /* copying to the channel, ms */
        };
    }
}

#endif /* STEREO_CONVERTERDLL_THREADED_HOST_MEMORY_EXPORTER_BASE_H */
