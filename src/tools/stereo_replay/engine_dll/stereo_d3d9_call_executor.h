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
#include "stereo/D3D9/d3d9_draw_shift_binder.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include "stereo/D3D9/d3d9_readable_depth_binder.h"
#include "types.h"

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

                bool create_pixel_shader(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                         const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                         std::string*                                   out_error_ptr);

                bool create_vertex_shader(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                          const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                          std::string*                                   out_error_ptr);

                /* The live object that a call which creates a shader made; nullptr if the call failed when it was recorded. */
                bool get_created_shader(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                        void**                                       out_live_shader_ptr_ptr,
                                        std::string*                                 out_error_ptr) const;

                void release_device_objects() override;

                /* The code that a call which creates a shader gives to the API. */
                static bool get_code_words(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                           const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                           std::vector<uint32_t>*                         out_code_word_vec_ptr,
                                           std::string*                                   out_error_ptr);

                /* CreatePixelShader(self, pFunction, ppShader) and CreateVertexShader(self, pFunction, ppShader): the dumper adds the code after the arguments. */
                static constexpr size_t CODE_ARGUMENT = 3;

                Stereo::D3D9::D3D9DepthSampler        m_depth_sampler;
                Core::EyeShift                        m_eye_shift;
                bool                                  m_has_shader_edits;      /* whether the recipe has the section */
                bool                                  m_is_depth_measured;
                uint32_t                              m_n_frame;
                Stereo::D3D9::D3D9ReadableDepthBinder m_readable_depth_binder;
                Stereo::D3D9::D3D9EditedShaderTable   m_shader_table;
                Stereo::D3D9::D3D9DrawShiftBinder     m_draw_shift_binder;     /* declared after the table, which it reads */
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_STEREO_D3D9_CALL_EXECUTOR_H */
