/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/transport/channel_frame_importer.h"

Stereo::Transport::ChannelFrameImporter::ChannelFrameImporter(std::unique_ptr<FrameChannel> in_channel_ptr)
    :m_channel_ptr(std::move(in_channel_ptr) )
{
    m_channel_ptr->set_accepted_kinds(static_cast<TransportKindMask>(TransportKind::HOST_MEMORY) );
}

void Stereo::Transport::ChannelFrameImporter::accept_shared_images()
{
    m_channel_ptr->set_accepted_kinds(static_cast<TransportKindMask>(TransportKind::HOST_MEMORY)    |
                                      static_cast<TransportKindMask>(TransportKind::SHARED_TEXTURE) );
}

bool Stereo::Transport::ChannelFrameImporter::acquire(ImportedFrame* out_frame_ptr)
{
    return m_channel_ptr->begin_read(&out_frame_ptr->info,
                                     &out_frame_ptr->pixel_ptr);
}

std::wstring Stereo::Transport::ChannelFrameImporter::get_shared_fence_name(const uint32_t& in_generation) const
{
    return m_channel_ptr->get_shared_fence_name(in_generation);
}

bool Stereo::Transport::ChannelFrameImporter::get_shared_images_request(SharedImagesRequest* out_request_ptr) const
{
    return m_channel_ptr->get_shared_images_request(out_request_ptr);
}

std::wstring Stereo::Transport::ChannelFrameImporter::get_shared_texture_name(const uint32_t& in_generation,
                                                                              const uint32_t& in_slot) const
{
    return m_channel_ptr->get_shared_texture_name(in_generation,
                                                  in_slot);
}

void Stereo::Transport::ChannelFrameImporter::release()
{
    m_channel_ptr->end_read();
}

void Stereo::Transport::ChannelFrameImporter::set_ipd_scale(const float& in_ipd_scale)
{
    m_channel_ptr->set_ipd_scale(in_ipd_scale);
}

void Stereo::Transport::ChannelFrameImporter::set_pace_delay_us(const uint32_t& in_delay_us)
{
    m_channel_ptr->set_pace_delay_us(in_delay_us);
}

void Stereo::Transport::ChannelFrameImporter::set_shared_images_offer(const SharedImagesOffer& in_offer)
{
    m_channel_ptr->set_shared_images_offer(in_offer);
}

void Stereo::Transport::ChannelFrameImporter::signal_pace()
{
    m_channel_ptr->signal_pace();
}
