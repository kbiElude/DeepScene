/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/transport/frame_channel.h"
#include <string.h>

/* Shared memory: header, then images. Fields are in memory order (both programs must agree), 64-bit first for alignment.
 * Zeroed memory is an empty channel, so neither side needs to initialize it.
 */
struct Stereo::Transport::FrameChannel::Header
{
    struct Slot
    {
        uint64_t frame_index;
        uint32_t height;
        uint32_t kind;         /* a TransportKind         */
        uint32_t n_eyes;
        uint32_t pitch;
        uint32_t pixel_format; /* a PixelFormat           */
        double   timestamp_seconds;
        uint32_t width;
        uint32_t shared_generation;
        uint64_t shared_value;
    };

    volatile LONG64 n_frames_published;
    volatile LONG64 pace_signal_qpc;           /* the consumer's last signal, in QPC ticks; 0: never     */
    volatile LONG64 shared_adapter_luid;       /* of the offered textures                                */
    volatile LONG64 shared_texture_n_bytes;    /* of the memory of one offered texture                   */
    volatile LONG   application_is_finished;   /* 0: no, or not known yet                                */
    volatile LONG   consumer_accepted_kinds;   /* a mask of TransportKind; 0: not said yet               */
    volatile LONG   convergence_distance_bits; /* of a float; valid if has_convergence_distance is not 0 */
    volatile LONG   depth_strength_bits;       /* of a float; valid if has_depth_strength is not 0       */
    volatile LONG   eye_separation_bits;       /* of a float; valid if has_eye_separation is not 0       */
    volatile LONG   has_convergence_distance;  /* 0: none set                                            */
    volatile LONG   has_depth_strength;        /* 0: none set                                            */
    volatile LONG   has_eye_separation;        /* 0: none set                                            */
    volatile LONG   has_ipd_scale;             /* 0: none set                                            */
    volatile LONG   has_target_eye_size;       /* 0: none set                                            */
    volatile LONG   ipd_scale_bits;            /* of a float; valid if has_ipd_scale is not 0            */
    volatile LONG   latest_slot_plus_one;      /* 0: none yet                                            */
    volatile LONG   magic;
    volatile LONG   pace_delay_us;             /* how long the producer waits after a signal, in us      */
    volatile LONG   overlay_is_pushed;         /* 0: not said; 1: yes; 2: no. Set by the consumer       */
    volatile LONG   producer_offered_kinds;    /* a mask of TransportKind; 0: not said yet               */
    volatile LONG   reading_slot_plus_one;     /* 0: none                                                */
    volatile LONG   shared_offer_generation;   /* 0: nothing offered                                     */
    volatile LONG   shared_request_generation; /* 0: nothing asked for                                   */
    volatile LONG   shared_request_height;
    volatile LONG   shared_request_width;
    volatile LONG   target_eye_height;         /* valid if has_target_eye_size is not 0                  */
    volatile LONG   target_eye_width;          /* valid if has_target_eye_size is not 0                  */
    volatile LONG   version;
    Slot            slot_array[N_SLOTS];
};

constexpr uint32_t BYTES_PER_PIXEL       = 4;
constexpr uint32_t HEADER_N_BYTES        = 65536;      /* the images start at a multiple of 64 KB, where a GPU places the buffers of a heap */
constexpr LONG     MAGIC                 = 0x52545341; /* "ASTR" */
constexpr uint32_t MAX_HEIGHT            = 4096;       /* the largest texture height of Direct3D 8 hardware    */
constexpr uint32_t MAX_WIDTH             = 8192;       /* two eyes of 4096 each                                */
constexpr LONG     OVERLAY_NOT_PUSHED    = 2;          /* the values of the header field overlay_is_pushed */
constexpr LONG     OVERLAY_PUSHED        = 1;
constexpr LONG     OVERLAY_PUSH_NOT_SAID = 0;
constexpr uint32_t PITCH_ALIGNMENT       = 256;        /* row alignment of a buffer that a GPU copies to a texture */
constexpr LONG     VERSION               = 15;

/* A multiple of 64 KB, because the pitch of the widest image is a multiple of 256. */
constexpr uint64_t SLOT_N_BYTES    = static_cast<uint64_t>(MAX_WIDTH) * BYTES_PER_PIXEL * MAX_HEIGHT;

static_assert(SLOT_N_BYTES % 65536 == 0,
              "A slot has to start where a GPU places a buffer");

Stereo::Transport::FrameChannel::FrameChannel(const HANDLE&      in_mapping,
                                              const HANDLE&      in_pace_event,
                                              const std::string& in_session_id,
                                              Header*            in_header_ptr)
    :m_header_ptr  (in_header_ptr),
     m_mapping     (in_mapping),
     m_n_write_slot(0),
     m_pace_event  (in_pace_event),
     m_pace_timer  (nullptr),
     m_session_id  (in_session_id)
{
    /* Stub */
}

Stereo::Transport::FrameChannel::~FrameChannel()
{
    ::UnmapViewOfFile(m_header_ptr);

    if (m_pace_timer != nullptr)
    {
        ::CloseHandle(m_pace_timer);
    }

    ::CloseHandle(m_pace_event);
    ::CloseHandle(m_mapping);
}

bool Stereo::Transport::FrameChannel::begin_read(FrameInfo*      out_info_ptr,
                                                 const uint8_t** out_pixel_ptr_ptr)
{
    constexpr uint32_t N_TRIES = 8;

    bool result = false;

    /* A new image can replace the newest slot before this slot is marked as being read. In that case the search for the newest slot is
     * repeated.
     */
    for (uint32_t n_try = 0;
                  n_try < N_TRIES && result == false;
                ++n_try)
    {
        const LONG latest_plus_one = m_header_ptr->latest_slot_plus_one;

        if (latest_plus_one == 0)
        {
            break;
        }

        ::InterlockedExchange(&m_header_ptr->reading_slot_plus_one,
                              latest_plus_one);

        if (m_header_ptr->latest_slot_plus_one == latest_plus_one)
        {
            const auto& slot = m_header_ptr->slot_array[latest_plus_one - 1];

            out_info_ptr->frame_index       = slot.frame_index;
            out_info_ptr->height            = slot.height;
            out_info_ptr->kind              = static_cast<TransportKind>(slot.kind);
            out_info_ptr->n_eyes            = slot.n_eyes;
            out_info_ptr->pitch             = slot.pitch;
            out_info_ptr->pixel_format      = static_cast<PixelFormat>(slot.pixel_format);
            out_info_ptr->shared_generation = slot.shared_generation;
            out_info_ptr->shared_value      = slot.shared_value;
            out_info_ptr->slot              = static_cast<uint32_t>(latest_plus_one - 1);
            out_info_ptr->timestamp_seconds = slot.timestamp_seconds;
            out_info_ptr->width             = slot.width;
            *out_pixel_ptr_ptr              = (out_info_ptr->kind == TransportKind::HOST_MEMORY) ? get_slot_pixel_ptr(out_info_ptr->slot)
                                                                                                  : nullptr;
            result                          = true;
        }
    }

    if (result == false)
    {
        end_read();
    }

    return result;
}

uint8_t* Stereo::Transport::FrameChannel::begin_write_ptr(const FrameInfo& in_info)
{
    const bool is_described = describe_free_slot(in_info,
                                                 TransportKind::HOST_MEMORY);

    return (is_described) ? get_slot_pixel_ptr(m_n_write_slot)
                          : nullptr;
}

bool Stereo::Transport::FrameChannel::begin_write_shared(const FrameInfo& in_info,
                                                         uint32_t*        out_slot_ptr)
{
    const bool result = describe_free_slot(in_info,
                                           TransportKind::SHARED_TEXTURE);

    if (result)
    {
        *out_slot_ptr = m_n_write_slot;
    }

    return result;
}

bool Stereo::Transport::FrameChannel::describe_free_slot(const FrameInfo&     in_info,
                                                         const TransportKind& in_kind)
{
    const LONG     latest_slot  = m_header_ptr->latest_slot_plus_one  - 1;
    const uint32_t pitch        = get_pitch(in_info.width);
    const LONG     reading_slot = m_header_ptr->reading_slot_plus_one - 1;
    bool           result       = false;

    if (in_info.width                                 > 0           &&
        in_info.width                                 <= MAX_WIDTH  &&
        in_info.height                                > 0           &&
        in_info.height                                <= MAX_HEIGHT &&
        in_info.n_eyes                                >= 1          &&
        in_info.n_eyes                                <= 2          &&
        in_info.width  % in_info.n_eyes               == 0          &&
        static_cast<uint64_t>(pitch) * in_info.height <= SLOT_N_BYTES)
    {
        /* Of the three slots, one is the newest and one may be in use by the reader. A slot that is neither is free. */
        for (uint32_t n_slot = 0;
                      n_slot < N_SLOTS;
                    ++n_slot)
        {
            if (result                    == false         &&
                static_cast<LONG>(n_slot) != latest_slot   &&
                static_cast<LONG>(n_slot) != reading_slot)
            {
                m_n_write_slot = n_slot;
                result         = true;
            }
        }

        if (result)
        {
            m_header_ptr->slot_array[m_n_write_slot].frame_index       = in_info.frame_index;
            m_header_ptr->slot_array[m_n_write_slot].height            = in_info.height;
            m_header_ptr->slot_array[m_n_write_slot].kind              = static_cast<uint32_t>(in_kind);
            m_header_ptr->slot_array[m_n_write_slot].n_eyes            = in_info.n_eyes;
            m_header_ptr->slot_array[m_n_write_slot].pitch             = pitch;
            m_header_ptr->slot_array[m_n_write_slot].pixel_format      = static_cast<uint32_t>(PixelFormat::B8G8R8A8);
            m_header_ptr->slot_array[m_n_write_slot].shared_generation = in_info.shared_generation;
            m_header_ptr->slot_array[m_n_write_slot].shared_value      = in_info.shared_value;
            m_header_ptr->slot_array[m_n_write_slot].timestamp_seconds = in_info.timestamp_seconds;
            m_header_ptr->slot_array[m_n_write_slot].width             = in_info.width;
        }
    }

    return result;
}

void Stereo::Transport::FrameChannel::end_read()
{
    ::InterlockedExchange(&m_header_ptr->reading_slot_plus_one,
                          0);
}

void Stereo::Transport::FrameChannel::end_write()
{
    ::InterlockedExchange   (&m_header_ptr->latest_slot_plus_one,
                             static_cast<LONG>(m_n_write_slot) + 1);
    ::InterlockedIncrement64(&m_header_ptr->n_frames_published);
}

Stereo::Transport::TransportKindMask Stereo::Transport::FrameChannel::get_accepted_kinds() const
{
    return static_cast<TransportKindMask>(m_header_ptr->consumer_accepted_kinds);
}

bool Stereo::Transport::FrameChannel::get_convergence_distance(float* out_convergence_distance_ptr) const
{
    return read_float(m_header_ptr->has_convergence_distance,
                      m_header_ptr->convergence_distance_bits,
                      out_convergence_distance_ptr);
}

bool Stereo::Transport::FrameChannel::get_depth_strength(float* out_depth_strength_ptr) const
{
    return read_float(m_header_ptr->has_depth_strength,
                      m_header_ptr->depth_strength_bits,
                      out_depth_strength_ptr);
}

bool Stereo::Transport::FrameChannel::get_eye_separation(float* out_eye_separation_ptr) const
{
    return read_float(m_header_ptr->has_eye_separation,
                      m_header_ptr->eye_separation_bits,
                      out_eye_separation_ptr);
}

bool Stereo::Transport::FrameChannel::get_has_overlay_push_setting() const
{
    return (m_header_ptr->overlay_is_pushed != OVERLAY_PUSH_NOT_SAID);
}

bool Stereo::Transport::FrameChannel::get_ipd_scale(float* out_ipd_scale_ptr) const
{
    return read_float(m_header_ptr->has_ipd_scale,
                      m_header_ptr->ipd_scale_bits,
                      out_ipd_scale_ptr);
}

bool Stereo::Transport::FrameChannel::get_is_application_finished() const
{
    return (m_header_ptr->application_is_finished != 0);
}

bool Stereo::Transport::FrameChannel::get_is_overlay_pushed() const
{
    return (m_header_ptr->overlay_is_pushed == OVERLAY_PUSHED);
}

uint32_t Stereo::Transport::FrameChannel::get_max_height()
{
    return MAX_HEIGHT;
}

uint32_t Stereo::Transport::FrameChannel::get_max_width()
{
    return MAX_WIDTH;
}

uint64_t Stereo::Transport::FrameChannel::get_n_frames_published() const
{
    return static_cast<uint64_t>(::InterlockedCompareExchange64(&m_header_ptr->n_frames_published,
                                                                0,
                                                                0) );
}

Stereo::Transport::TransportKind Stereo::Transport::FrameChannel::get_negotiated_kind() const
{
    const TransportKindMask common = get_accepted_kinds() & get_offered_kinds();
    TransportKind           result = TransportKind::NONE;

    /* The kinds are in the order of how much they save: the highest bit that both have is the best. */
    for (uint32_t n_bit = 0;
                  n_bit < 32;
                ++n_bit)
    {
        if ((common & (1u << n_bit)) != 0)
        {
            result = static_cast<TransportKind>(1u << n_bit);
        }
    }

    return result;
}

Stereo::Transport::TransportKindMask Stereo::Transport::FrameChannel::get_offered_kinds() const
{
    return static_cast<TransportKindMask>(m_header_ptr->producer_offered_kinds);
}

uint32_t Stereo::Transport::FrameChannel::get_pitch(const uint32_t& in_width)
{
    return (in_width * BYTES_PER_PIXEL + PITCH_ALIGNMENT - 1) / PITCH_ALIGNMENT * PITCH_ALIGNMENT;
}

uint8_t* Stereo::Transport::FrameChannel::get_slot_pixel_ptr(const uint32_t& in_n_slot) const
{
    return reinterpret_cast<uint8_t*>(m_header_ptr) + HEADER_N_BYTES + in_n_slot * SLOT_N_BYTES;
}

bool Stereo::Transport::FrameChannel::get_shared_images_offer(SharedImagesOffer* out_offer_ptr) const
{
    const LONG generation = m_header_ptr->shared_offer_generation;
    const bool result     = (generation != 0);

    if (result)
    {
        out_offer_ptr->adapter_luid    = static_cast<uint64_t>(m_header_ptr->shared_adapter_luid);
        out_offer_ptr->generation      = static_cast<uint32_t>(generation);
        out_offer_ptr->n_texture_bytes = static_cast<uint64_t>(m_header_ptr->shared_texture_n_bytes);
    }

    return result;
}

bool Stereo::Transport::FrameChannel::get_shared_images_request(SharedImagesRequest* out_request_ptr) const
{
    const LONG generation = m_header_ptr->shared_request_generation;
    const bool result     = (generation != 0);

    if (result)
    {
        out_request_ptr->generation = static_cast<uint32_t>(generation);
        out_request_ptr->height     = static_cast<uint32_t>(m_header_ptr->shared_request_height);
        out_request_ptr->width      = static_cast<uint32_t>(m_header_ptr->shared_request_width);
    }

    return result;
}

std::wstring Stereo::Transport::FrameChannel::get_shared_fence_name(const uint32_t& in_generation) const
{
    const std::wstring session_id(m_session_id.begin(),
                                  m_session_id.end  () );

    return L"Local\\APIStereo_"             +
           session_id                       +
           L"_fence_"                       +
           std::to_wstring(in_generation);
}

std::wstring Stereo::Transport::FrameChannel::get_shared_texture_name(const uint32_t& in_generation,
                                                                      const uint32_t& in_slot) const
{
    const std::wstring session_id(m_session_id.begin(),
                                  m_session_id.end  () );

    return L"Local\\APIStereo_"             +
           session_id                       +
           L"_texture_"                     +
           std::to_wstring(in_generation)   +
           L"_"                             +
           std::to_wstring(in_slot);
}

bool Stereo::Transport::FrameChannel::get_target_eye_size(uint32_t* out_width_ptr,
                                                          uint32_t* out_height_ptr) const
{
    const bool result = (m_header_ptr->has_target_eye_size != 0);

    if (result)
    {
        *out_height_ptr = static_cast<uint32_t>(m_header_ptr->target_eye_height);
        *out_width_ptr  = static_cast<uint32_t>(m_header_ptr->target_eye_width);
    }

    return result;
}

std::unique_ptr<Stereo::Transport::FrameChannel> Stereo::Transport::FrameChannel::open_ptr(const std::string& in_session_id,
                                                                                           std::string*       out_error_ptr)
{
    constexpr uint64_t N_BYTES = HEADER_N_BYTES + N_SLOTS * SLOT_N_BYTES;

    Header*                        header_ptr = nullptr;
    HANDLE                         mapping    = nullptr;
    HANDLE                         pace_event = nullptr;
    std::unique_ptr<FrameChannel>  result_ptr;

    mapping = ::CreateFileMappingA(INVALID_HANDLE_VALUE,
                                   nullptr,
                                   PAGE_READWRITE,
                                   static_cast<DWORD>(N_BYTES >> 32),
                                   static_cast<DWORD>(N_BYTES & 0xFFFFFFFFu),
                                   ("Local\\APIStereo_" + in_session_id).c_str() );

    if (mapping == nullptr)
    {
        *out_error_ptr = "The memory for the images cannot be shared.";

        goto end;
    }

    header_ptr = static_cast<Header*>(::MapViewOfFile(mapping,
                                                      FILE_MAP_ALL_ACCESS,
                                                      0,  /* offset, high */
                                                      0,  /* offset, low  */
                                                      0)); /* all of it   */

    if (header_ptr == nullptr)
    {
        *out_error_ptr = "The memory for the images cannot be mapped.";

        goto end;
    }

    /* The first side to get here stamps the memory; the other finds the stamp. */
    ::InterlockedCompareExchange(&header_ptr->magic,
                                 MAGIC,
                                 0);
    ::InterlockedCompareExchange(&header_ptr->version,
                                 VERSION,
                                 0);

    if (header_ptr->magic   != MAGIC ||
        header_ptr->version != VERSION)
    {
        *out_error_ptr = "The memory for the images is of another version.";

        ::UnmapViewOfFile(header_ptr);

        goto end;
    }

    /* An auto-reset event. The consumer's signal sets it and the producer's wait consumes it. It holds at most one signal. */
    pace_event = ::CreateEventA(nullptr,
                                FALSE, /* bManualReset */
                                FALSE, /* bInitialState */
                                ("Local\\APIStereo_" + in_session_id + "_pace").c_str() );

    if (pace_event == nullptr)
    {
        *out_error_ptr = "The event for the pace of the frames cannot be made.";

        ::UnmapViewOfFile(header_ptr);

        goto end;
    }

    result_ptr.reset(new FrameChannel(mapping,
                                      pace_event,
                                      in_session_id,
                                      header_ptr) );
    mapping = nullptr;

end:
    if (mapping != nullptr)
    {
        ::CloseHandle(mapping);
    }

    return result_ptr;
}

bool Stereo::Transport::FrameChannel::read_float(const volatile LONG& in_has_value,
                                                 const volatile LONG& in_value_bits,
                                                 float*               out_value_ptr)
{
    const bool result = (in_has_value != 0);

    if (result)
    {
        const LONG bits = in_value_bits;

        ::memcpy(out_value_ptr,
                 &bits,
                 sizeof(float) );
    }

    return result;
}

uint32_t Stereo::Transport::FrameChannel::request_shared_images(const uint32_t& in_width,
                                                                const uint32_t& in_height)
{
    LONG generation = m_header_ptr->shared_request_generation;

    if (generation                          == 0         ||
        m_header_ptr->shared_request_width  != static_cast<LONG>(in_width)  ||
        m_header_ptr->shared_request_height != static_cast<LONG>(in_height) )
    {
        /* The size is stored first, then the generation that says it is there. */
        ::InterlockedExchange(&m_header_ptr->shared_request_height,
                              static_cast<LONG>(in_height) );
        ::InterlockedExchange(&m_header_ptr->shared_request_width,
                              static_cast<LONG>(in_width) );

        generation = ::InterlockedIncrement(&m_header_ptr->shared_request_generation);
    }

    return static_cast<uint32_t>(generation);
}

void Stereo::Transport::FrameChannel::set_accepted_kinds(const TransportKindMask& in_kinds)
{
    ::InterlockedExchange(&m_header_ptr->consumer_accepted_kinds,
                          static_cast<LONG>(in_kinds) );
}

void Stereo::Transport::FrameChannel::set_application_finished()
{
    ::InterlockedExchange(&m_header_ptr->application_is_finished,
                          1);
}

void Stereo::Transport::FrameChannel::set_convergence_distance(const float& in_convergence_distance)
{
    write_float(in_convergence_distance,
                &m_header_ptr->convergence_distance_bits,
                &m_header_ptr->has_convergence_distance);
}

void Stereo::Transport::FrameChannel::set_depth_strength(const float& in_depth_strength)
{
    write_float(in_depth_strength,
                &m_header_ptr->depth_strength_bits,
                &m_header_ptr->has_depth_strength);
}

void Stereo::Transport::FrameChannel::set_eye_separation(const float& in_eye_separation)
{
    write_float(in_eye_separation,
                &m_header_ptr->eye_separation_bits,
                &m_header_ptr->has_eye_separation);
}

void Stereo::Transport::FrameChannel::set_ipd_scale(const float& in_ipd_scale)
{
    write_float(in_ipd_scale,
                &m_header_ptr->ipd_scale_bits,
                &m_header_ptr->has_ipd_scale);
}

void Stereo::Transport::FrameChannel::set_is_overlay_pushed(const bool& in_is_pushed)
{
    ::InterlockedExchange(&m_header_ptr->overlay_is_pushed,
                          (in_is_pushed) ? OVERLAY_PUSHED
                                         : OVERLAY_NOT_PUSHED);
}

void Stereo::Transport::FrameChannel::set_offered_kinds(const TransportKindMask& in_kinds)
{
    ::InterlockedExchange(&m_header_ptr->producer_offered_kinds,
                          static_cast<LONG>(in_kinds) );
}

void Stereo::Transport::FrameChannel::set_pace_delay_us(const uint32_t& in_delay_us)
{
    ::InterlockedExchange(&m_header_ptr->pace_delay_us,
                          static_cast<LONG>(in_delay_us) );
}

void Stereo::Transport::FrameChannel::set_shared_images_offer(const SharedImagesOffer& in_offer)
{
    /* What the textures are is stored first, then the generation that says they are there. */
    ::InterlockedExchange64(&m_header_ptr->shared_adapter_luid,
                            static_cast<LONG64>(in_offer.adapter_luid) );
    ::InterlockedExchange64(&m_header_ptr->shared_texture_n_bytes,
                            static_cast<LONG64>(in_offer.n_texture_bytes) );
    ::InterlockedExchange  (&m_header_ptr->shared_offer_generation,
                            static_cast<LONG>(in_offer.generation) );
}

void Stereo::Transport::FrameChannel::set_target_eye_size(const uint32_t& in_width,
                                                          const uint32_t& in_height)
{
    /* The values are stored first, then the flag that says they are set. */
    ::InterlockedExchange(&m_header_ptr->target_eye_height,
                          static_cast<LONG>(in_height) );
    ::InterlockedExchange(&m_header_ptr->target_eye_width,
                          static_cast<LONG>(in_width) );
    ::InterlockedExchange(&m_header_ptr->has_target_eye_size,
                          1);
}

void Stereo::Transport::FrameChannel::signal_pace()
{
    LARGE_INTEGER now;

    ::QueryPerformanceCounter(&now);

    ::InterlockedExchange64(&m_header_ptr->pace_signal_qpc,
                            now.QuadPart);
    ::SetEvent             (m_pace_event);
}

bool Stereo::Transport::FrameChannel::wait_for_pace(const uint32_t& in_timeout_n_milliseconds)
{
    /* A consumer that has not signaled for this long is gone. The producer must not wait for a signal that will not come. */
    constexpr LONGLONG ALIVE_N_MILLISECONDS = 250;

    LARGE_INTEGER frequency;
    LARGE_INTEGER now;
    bool          result = false;

    ::QueryPerformanceCounter  (&now);
    ::QueryPerformanceFrequency(&frequency);

    const LONGLONG signalled_qpc = m_header_ptr->pace_signal_qpc;

    if (signalled_qpc                         != 0                                         &&
        (now.QuadPart - signalled_qpc) * 1000 <= ALIVE_N_MILLISECONDS * frequency.QuadPart)
    {
        /* A signal that arrived while the producer was busy is already pending. If there is none, the next one is awaited. */
        bool is_signalled = (::WaitForSingleObject(m_pace_event,
                                                   0) == WAIT_OBJECT_0);

        if (is_signalled == false)
        {
            is_signalled = (::WaitForSingleObject(m_pace_event,
                                                  in_timeout_n_milliseconds) == WAIT_OBJECT_0);

            result = is_signalled;
        }

        if (is_signalled)
        {
            /* The target time is counted from the latest signal, which may be later than the signal that was consumed. */
            const LONGLONG delay_qpc = static_cast<LONGLONG>(static_cast<uint32_t>(m_header_ptr->pace_delay_us) ) * frequency.QuadPart / 1000000;
            const LONGLONG target    = static_cast<LONGLONG>(m_header_ptr->pace_signal_qpc) + delay_qpc;

            ::QueryPerformanceCounter(&now);

            if (now.QuadPart < target)
            {
                wait_until(target,
                           frequency.QuadPart);

                result = true;
            }
        }
    }

    return result;
}

void Stereo::Transport::FrameChannel::wait_until(const LONGLONG& in_target_qpc,
                                                 const LONGLONG& in_frequency)
{
    /* If the system has a timer that is precise enough, it wakes the thread about a millisecond early, and a polling loop covers the rest.
     * A wait as coarse as one system tick would last a whole frame.
     */
    constexpr LONGLONG EARLY_N_MICROSECONDS = 1000;

    LARGE_INTEGER now;

    ::QueryPerformanceCounter(&now);

    if (m_pace_timer == nullptr)
    {
        m_pace_timer = ::CreateWaitableTimerExW(nullptr,
                                                nullptr,
                                                CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                TIMER_ALL_ACCESS);
    }

    const LONGLONG remaining_us = (in_target_qpc - now.QuadPart) * 1000000 / in_frequency;

    if (m_pace_timer != nullptr &&
        remaining_us > EARLY_N_MICROSECONDS)
    {
        LARGE_INTEGER due;

        /* A negative value means a relative time, in units of 100 ns. */
        due.QuadPart = -(remaining_us - EARLY_N_MICROSECONDS) * 10;

        if (::SetWaitableTimer(m_pace_timer,
                               &due,
                               0,
                               nullptr,
                               nullptr,
                               FALSE) != FALSE)
        {
            ::WaitForSingleObject(m_pace_timer,
                                  INFINITE);
        }
    }

    do
    {
        ::SwitchToThread();

        ::QueryPerformanceCounter(&now);
    }
    while (now.QuadPart < in_target_qpc);
}

void Stereo::Transport::FrameChannel::write_float(const float&   in_value,
                                                  volatile LONG* out_value_bits_ptr,
                                                  volatile LONG* out_has_value_ptr)
{
    LONG bits = 0;

    ::memcpy(&bits,
             &in_value,
             sizeof(float) );

    /* The value is stored first, then the flag that says it is set. */
    ::InterlockedExchange(out_value_bits_ptr,
                          bits);
    ::InterlockedExchange(out_has_value_ptr,
                          1);
}
