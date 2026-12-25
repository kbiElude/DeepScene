/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_REPLAY_D3D9_CALL_ARGUMENTS_H
#define STEREO_REPLAY_ENGINEDLL_REPLAY_D3D9_CALL_ARGUMENTS_H

#include "capture/api_dump_loader/types.h"
#include "d3d_replay_context.h"
#include "i_chunk_source.h"
#include "stereo/D3D9/i_d3d9_call_arguments.h"

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* The arguments of a call of a workload. The objects are those that the replay has in place of the ones of the application. */
            class ReplayD3D9CallArguments : public Stereo::D3D9::ID3D9CallArguments
            {
            public:
                /* All of them must outlive the object. */
                ReplayD3D9CallArguments(const Capture::APIDumpLoader::DumpedAPICall&       in_call,
                                        const ::Replay::ReplayEngineDLL::IChunkSource&     in_chunk_source,
                                        const ::Replay::ReplayEngineDLL::D3DReplayContext& in_context);

                /* Known once the replay has made the call. There is none if the call failed when it was recorded. */
                bool     get_created_object(const size_t& in_n_argument,
                                            void**        out_object_ptr_ptr,
                                            std::string*  out_error_ptr) const override;
                bool     get_data          (const size_t& in_n_argument,
                                            const size_t& in_n_bytes,
                                            const void**  out_data_ptr_ptr,
                                            std::string*  out_error_ptr) const override;
                bool     get_object        (const size_t& in_n_argument,
                                            void**        out_object_ptr_ptr,
                                            std::string*  out_error_ptr) const override;
                uint32_t get_u32           (const size_t& in_n_argument) const override;

            private:
                const Capture::APIDumpLoader::DumpedAPICall&       m_call;
                const ::Replay::ReplayEngineDLL::IChunkSource&     m_chunk_source;
                const ::Replay::ReplayEngineDLL::D3DReplayContext& m_context;
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_REPLAY_D3D9_CALL_ARGUMENTS_H */
