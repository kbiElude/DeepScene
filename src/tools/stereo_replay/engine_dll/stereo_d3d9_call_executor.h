/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_STEREO_D3D9_CALL_EXECUTOR_H
#define STEREO_REPLAY_ENGINEDLL_STEREO_D3D9_CALL_EXECUTOR_H

#include "analysis/recipe/types.h"
#include "d3d9_call_executor.h"
#include "stereo/D3D9/d3d9_eye_shift_constant_writer.h"
#include <unordered_map>

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* Replays the Direct3D 9 calls with the vertex shaders changed as a recipe says (see Analysis::Recipe::ShaderEditSet). The shader object that the application
             * gets is made from the changed code, so the calls that use the object need no change. Without shader edits, the calls are replayed as they are.
             *
             * With shader edits, the replay fails when
             * - the code of a listed shader is not what its edits expect,
             * - a draw uses a vertex shader that the recipe does not list (creating one is fine: applications create shaders that they never use), or
             * - the application writes the constant register that the shift of the eye is in.
             */
            class StereoD3D9CallExecutor : public ::Replay::ReplayEngineDLL::D3D9CallExecutor
            {
            public:
                StereoD3D9CallExecutor(::Replay::ReplayEngineDLL::ObjectRemapper* in_remapper_ptr);

                bool execute           (const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                        const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                        std::string*                                   out_error_ptr) override;
                void on_frame_presented()                                                             override;
                void reset             ()                                                             override;
                void restore_state     ()                                                             override;

                /* The shift of the draws that follow. None at first. It has an effect only with shader edits. */
                void set_eye_shift(const Core::EyeShift& in_eye_shift);

                /* Must be set before the replay is played. */
                void set_shader_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set);

            private:
                /* Returns false, with the reason in the error, if the constants that the call writes include the one that the shift is in. */
                bool check_constant_write(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                          std::string*                                 out_error_ptr) const;

                /* Returns false, with the reason in the error, if the vertex shader that the device draws with is not in the recipe. */
                bool check_drawing_shader(std::string* out_error_ptr) const;

                bool create_vertex_shader(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                          const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                          std::string*                                   out_error_ptr);

                /* The hash as a recipe has it. */
                static std::string get_hash_text(const uint64_t& in_hash);

                /* Gives the device m_eye_shift. */
                bool write_eye_shift(std::string* out_error_ptr);

                Analysis::Recipe::ShaderEditSet          m_edit_set;
                Core::EyeShift                           m_eye_shift;
                Stereo::D3D9::D3D9EyeShiftConstantWriter m_eye_shift_writer;
                uint32_t                                 m_n_frame;
                std::unordered_map<void*, uint64_t>      m_unlisted_shader_hash_map; /* the live shaders that the recipe does not list, with the hashes of their code */
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_STEREO_D3D9_CALL_EXECUTOR_H */
