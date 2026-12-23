/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_STEREO_D3D9_CALL_EXECUTOR_H
#define STEREO_REPLAY_ENGINEDLL_STEREO_D3D9_CALL_EXECUTOR_H

#include "analysis/recipe/types.h"
#include "d3d9_call_executor.h"
#include "i_depth_reader.h"
#include "i_eye_shift_executor.h"
#include "stereo/D3D9/d3d9_depth_sampler.h"
#include "stereo/D3D9/d3d9_eye_shift_constant_writer.h"
#include "stereo/D3D9/d3d9_readable_depth_binder.h"
#include "types.h"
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
             * - a draw uses a vertex shader that the recipe does not list (creating one is fine: applications create shaders that they never use),
             * - a draw uses a vertex shader whose shift depends on the pixel shader, with a pixel shader that the recipe does not list for it, or
             * - the application writes the constant register that the shift of the eye is in.
             *
             * If the depth is measured, the application draws to depth buffers that can be read (see D3D9ReadableDepthBinder).
             */
            class StereoD3D9CallExecutor : public ::Replay::ReplayEngineDLL::D3D9CallExecutor,
                                           public IDepthReader,
                                           public IEyeShiftExecutor
            {
            public:
                StereoD3D9CallExecutor(::Replay::ReplayEngineDLL::ObjectRemapper* in_remapper_ptr);

                bool execute           (const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                        const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                        std::string*                                   out_error_ptr) override;
                void on_frame_presented()                                                             override;
                bool read_depth        (const Stereo::Core::PixelRect&                 in_picture,
                                        std::vector<float>*                            out_depth_f32_vec_ptr,
                                        std::string*                                   out_error_ptr) override;
                void reset             ()                                                             override;
                void restore_state     ()                                                             override;

                /* Has an effect only with shader edits. */
                void set_eye_shift(const Core::EyeShift& in_eye_shift) override;

                /* Whether read_depth() is going to be used. Must be set before the replay is played. */
                void set_is_depth_measured(const bool& in_is_depth_measured);

                /* Must be set before the replay is played. */
                void set_shader_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set);

            private:
                /* Lets the depth buffer that the device has after the call be read. Returns false, with the reason in the error, if it cannot be. */
                bool bind_readable_depth(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                         std::string*                                 out_error_ptr);

                /* Returns false, with the reason in the error, if the constants that the call writes include the one that the shift is in. */
                bool check_constant_write(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                          std::string*                                 out_error_ptr) const;

                bool create_pixel_shader(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                         const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                         std::string*                                   out_error_ptr);

                bool create_vertex_shader(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                          const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                          std::string*                                   out_error_ptr);

                /* Finds out whether the draws with the shaders that the device has now are shifted. Returns false, with the reason in the error, if the recipe does
                 * not say.
                 */
                bool find_draw_shift(std::string* out_error_ptr);

                /* The live object that a call which creates a shader made; nullptr if the call failed when it was recorded. */
                bool get_created_shader(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                        void**                                       out_live_shader_ptr_ptr,
                                        std::string*                                 out_error_ptr) const;

                void release_device_objects() override;

                /* Gives the device m_eye_shift, or no shift for a draw that is not shifted. */
                bool write_eye_shift(std::string* out_error_ptr);

                /* The code that a call which creates a shader gives to the API. */
                static bool get_code_words(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                           const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                           std::vector<uint32_t>*                         out_code_word_vec_ptr,
                                           std::string*                                   out_error_ptr);

                /* The hash as a recipe has it. */
                static std::string get_hash_text(const uint64_t& in_hash);

                /* Whether the shift of some draws depends on the pixel shader. */
                static bool has_shift_by_pixel_shader(const Analysis::Recipe::ShaderEditSet& in_edit_set);

                /* CreatePixelShader(self, pFunction, ppShader) and CreateVertexShader(self, pFunction, ppShader): the dumper adds the code after the arguments. */
                static constexpr size_t CODE_ARGUMENT = 3;

                Stereo::D3D9::D3D9DepthSampler                 m_depth_sampler;
                Analysis::Recipe::ShaderEditSet                m_edit_set;
                Core::EyeShift                                 m_eye_shift;
                Stereo::D3D9::D3D9EyeShiftConstantWriter       m_eye_shift_writer;
                bool                                           m_is_depth_measured;
                bool                                           m_is_draw_shift_known;   /* false when the device can have other shaders than at the last draw */
                bool                                           m_is_draw_shifted;
                uint32_t                                       m_n_frame;
                bool                                           m_needs_drawing_shaders; /* whether the recipe treats some draws in another way than others    */
                std::unordered_map<void*, uint64_t>            m_pixel_shader_hash_map; /* the hashes of the code, by live shader                             */
                Stereo::D3D9::D3D9ReadableDepthBinder          m_readable_depth_binder;
                std::unordered_map<void*, CreatedVertexShader> m_vertex_shader_map;     /* by live shader                                                     */
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_STEREO_D3D9_CALL_EXECUTOR_H */
