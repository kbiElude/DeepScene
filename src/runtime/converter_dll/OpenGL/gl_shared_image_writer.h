/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_GL_SHARED_IMAGE_WRITER_H
#define STEREO_CONVERTERDLL_GL_SHARED_IMAGE_WRITER_H

#include "gl_extension_functions.h"
#include "gl_eye_targets.h"
#include "session_log.h"
#include "stereo/transport/frame_channel.h"
#include "types.h"
#include <array>
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Writes the eye images of an OpenGL application into the textures that the program that shows them has made (see
         * Stereo::Transport::SharedImagesOffer). The graphics card copies the framebuffers of the eyes into one texture, the eyes side by side
         * and the top row first, and then signals the fence of the textures. The CPU does not wait for either.
         *
         * The calls are made with the application's context current, and every setting that they change is put back.
         */
        class GLSharedImageWriter
        {
        public:
            /* The channel and the log must outlive the writer. */
            GLSharedImageWriter(Stereo::Transport::FrameChannel* inout_channel_ptr,
                                const SessionLog&                in_log);

            GLSharedImageWriter(const GLSharedImageWriter&)            = delete;
            GLSharedImageWriter& operator=(const GLSharedImageWriter&) = delete;

            /* Call it once per frame. Asks for textures of the size of the eye images and imports the ones that are offered. True if write()
             * can be used for this frame.
             */
            bool prepare(const GLEyeTargets& in_targets);

            /* Copies the eye images into the texture of a free slot of the channel. Sets of the information only what describes the frame
             * are read (frame_index, timestamp_seconds). False if prepare() has not succeeded for the size of the eye images.
             */
            bool write(const GLEyeTargets&                 in_targets,
                       const Stereo::Transport::FrameInfo& in_info);

        private:
            static const uint32_t N_EYES;

            /* Imports the fence and the textures that are offered. Returns false and sets the reason if one of them cannot be used. */
            bool import_images(const Stereo::Transport::SharedImagesOffer& in_offer,
                               std::string*                                out_reason_ptr);

            /* Deletes the objects that stand for the imported textures and fence. */
            void release_images();

            Stereo::Transport::FrameChannel*                                   m_channel_ptr;
            uint32_t                                                           m_failed_generation;
            uint64_t                                                           m_fence_value;
            GLExtensionFunctions                                               m_functions;
            bool                                                               m_has_functions;
            uint32_t                                                           m_height;
            uint32_t                                                           m_imported_generation; /* 0: nothing is imported */
            bool                                                               m_is_load_tried;
            const SessionLog&                                                  m_log;
            uint32_t                                                           m_semaphore;
            std::array<GLSharedSlot, Stereo::Transport::FrameChannel::N_SLOTS> m_slot_array;
            uint32_t                                                           m_width; /* of both eyes */
        };
    }
}

#endif /* STEREO_CONVERTERDLL_GL_SHARED_IMAGE_WRITER_H */
