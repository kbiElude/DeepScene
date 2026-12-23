/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "threaded_host_memory_exporter_base.h"

#include "pixel_row_writer.h"

Stereo::ConverterDLL::ThreadedHostMemoryExporterBase::ThreadedHostMemoryExporterBase(Stereo::Transport::FrameChannel*     inout_channel_ptr,
                                                                                     const Analysis::Recipe::FramePacing& in_frame_pacing)
    :HostMemoryExporterBase(inout_channel_ptr,
                            in_frame_pacing),
     m_eye_destination_ptr(nullptr),
     m_eye_is_ok          (false),
     m_eye_pitch          (0),
     m_issue_cost         (4.0),
     m_job_wait           (2.0),
     m_lock_cost          (2.0),
     m_next_set           (0),
     m_pace_wait          (0.0),
     m_write_cost         (8.0)
{
    const auto write_job_func = [this]()
    {
        write_job();
    };

    const auto write_right_eye_func = [this]()
    {
        write_right_eye();
    };

    m_eye_thread_ptr.reset(new Utils::Parallel::JobThread(write_right_eye_func) );
    m_job_thread_ptr.reset(new Utils::Parallel::JobThread(write_job_func) );
}

Stereo::ConverterDLL::ThreadedHostMemoryExporterBase::~ThreadedHostMemoryExporterBase()
{
    stop_threads();
}

Stereo::Transport::ExportStatus Stereo::ConverterDLL::ThreadedHostMemoryExporterBase::export_frame(const uint64_t&                        in_frame_index,
                                                                                                   const Stereo::Transport::ExportSource& in_source)
{
    Job                             job;
    const uint32_t                  n_set  = m_next_set;
    Stereo::Transport::ExportStatus result = Stereo::Transport::ExportStatus::FAILED;

    /* The other side has not said that it accepts what the exporter passes on. This is not a failure: the frame is left out. */
    if (is_host_memory_negotiated() == false)
    {
        result = Stereo::Transport::ExportStatus::NOT_READY;

        goto end;
    }

    /* This set is not the one that the threads are copying from, which is unlocked when they have finished. */
    {
        const double issue_start_ms = Utils::Statistics::SeriesStats::get_now();
        const bool   is_requested   = request_images(in_source,
                                                     n_set);

        if (is_requested == false)
        {
            goto end;
        }

        {
            std::lock_guard<std::mutex> lock(m_series_mutex);

            m_issue_cost.add(Utils::Statistics::SeriesStats::get_now() - issue_start_ms);
        }
    }

    {
        const double lock_start_ms = Utils::Statistics::SeriesStats::get_now();
        const bool   is_locked     = lock_images(n_set,
                                                &job.images);

        if (is_locked == false)
        {
            unlock_images(n_set);

            goto end;
        }

        {
            std::lock_guard<std::mutex> lock(m_series_mutex);

            m_lock_cost.add(Utils::Statistics::SeriesStats::get_now() - lock_start_ms);
        }
    }

    job.info.frame_index       = in_frame_index;
    job.info.height            = job.images.eye_array.at(0).height;
    job.info.n_eyes            = job.images.n_eyes;
    job.info.timestamp_seconds = in_source.timestamp_seconds;
    job.info.width             = job.images.eye_array.at(0).width * job.images.n_eyes;
    job.n_set                  = n_set;
    job.picture                = in_source.picture;

    /* The threads must have finished the previous frame, whose images are in the other set, before they can be given this one. */
    wait_for_job();

    {
        const auto prepare_func = [&]()
        {
            m_job = job;
        };

        m_job_thread_ptr->queue(prepare_func);
    }

    m_next_set = (n_set + 1) % N_SETS;
    result     = Stereo::Transport::ExportStatus::EXPORTED;

end:
    return result;
}

void Stereo::ConverterDLL::ThreadedHostMemoryExporterBase::stop_threads()
{
    /* The job thread goes first: it hands the right eye to the other thread. */
    m_job_thread_ptr->stop();
    m_eye_thread_ptr->stop();
}

std::string Stereo::ConverterDLL::ThreadedHostMemoryExporterBase::take_timing_text()
{
    std::lock_guard<std::mutex> lock(m_series_mutex);

    return m_issue_cost.take_text("asking for the copies")        +
           "; "                                                   +
           m_lock_cost.take_text ("locking")                      +
           "; "                                                   +
           m_job_wait.take_text  ("waiting for the thread")       +
           "; "                                                   +
           m_write_cost.take_text("copy to the channel (thread)") +
           "; "                                                   +
           m_pace_wait.take_text ("waiting for the screen");
}

void Stereo::ConverterDLL::ThreadedHostMemoryExporterBase::wait_for_job()
{
    const double wait_start_ms = Utils::Statistics::SeriesStats::get_now();

    const auto unlock_images_func = [this]()
    {
        unlock_images(m_job.n_set);
    };

    m_job_thread_ptr->wait(unlock_images_func);

    {
        std::lock_guard<std::mutex> lock(m_series_mutex);

        m_job_wait.add(Utils::Statistics::SeriesStats::get_now() - wait_start_ms);
    }
}

void Stereo::ConverterDLL::ThreadedHostMemoryExporterBase::wait_for_pace()
{
    const double start_ms = Utils::Statistics::SeriesStats::get_now();

    if (pace() )
    {
        std::lock_guard<std::mutex> lock(m_series_mutex);

        m_pace_wait.add(Utils::Statistics::SeriesStats::get_now() - start_ms);
    }
}

bool Stereo::ConverterDLL::ThreadedHostMemoryExporterBase::write_eye(const uint32_t& in_eye,
                                                                     uint8_t*        out_destination_ptr,
                                                                     const uint32_t& in_pitch)
{
    const auto& image       = m_job.images.eye_array.at  (in_eye);
    auto&       scratch_vec = m_converted_u8_vec_array.at(in_eye);

    const bool is_written = PixelRowWriter::write_eye(image.format,
                                                      image.width,
                                                      image.height,
                                                      image.pixel_ptr,
                                                      image.pitch,
                                                      in_eye,
                                                      out_destination_ptr,
                                                      in_pitch,
                                                     &scratch_vec);

    if (is_written)
    {
        PixelRowWriter::blank_bars(m_job.picture,
                                   image.width,
                                   image.height,
                                   in_eye,
                                   out_destination_ptr,
                                   in_pitch);
        PixelRowWriter::make_opaque(image.width,
                                    image.height,
                                    in_eye,
                                    out_destination_ptr,
                                    in_pitch);
    }

    return is_written;
}

void Stereo::ConverterDLL::ThreadedHostMemoryExporterBase::write_job()
{
    const double   start_ms        = Utils::Statistics::SeriesStats::get_now   ();
    uint8_t*       destination_ptr = get_channel_ptr()->begin_write_ptr        (m_job.info);
    bool           is_ok           = (destination_ptr != nullptr);
    const uint32_t pitch           = Stereo::Transport::FrameChannel::get_pitch(m_job.info.width);

    /* A second thread copies the right eye while this thread copies the left. The two threads do not touch the same memory. One eye is
     * 30 MB at 3200 x 2400, and copying it on a single thread is slow.
     */
    if (is_ok                 &&
        m_job.info.n_eyes > 1)
    {
        const auto prepare_func = [&]()
        {
            m_eye_destination_ptr = destination_ptr;
            m_eye_is_ok           = false;
            m_eye_pitch           = pitch;
        };

        m_eye_thread_ptr->queue(prepare_func);
    }

    if (is_ok)
    {
        is_ok = write_eye(0,
                          destination_ptr,
                          pitch);
    }

    if (destination_ptr   != nullptr &&
        m_job.info.n_eyes >  1)
    {
        const auto collect_func = [&]()
        {
            is_ok = (is_ok && m_eye_is_ok);
        };

        m_eye_thread_ptr->wait(collect_func);
    }

    if (is_ok)
    {
        get_channel_ptr()->end_write();
    }

    {
        std::lock_guard<std::mutex> lock(m_series_mutex);

        m_write_cost.add(Utils::Statistics::SeriesStats::get_now() - start_ms);
    }
}

void Stereo::ConverterDLL::ThreadedHostMemoryExporterBase::write_right_eye()
{
    m_eye_is_ok = write_eye(1,
                            m_eye_destination_ptr,
                            m_eye_pitch);
}
