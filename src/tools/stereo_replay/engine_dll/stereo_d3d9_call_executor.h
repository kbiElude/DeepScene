/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_STEREO_D3D9_CALL_EXECUTOR_H
#define STEREO_REPLAY_ENGINEDLL_STEREO_D3D9_CALL_EXECUTOR_H

#include "analysis/recipe/types.h"
#include "d3d9_call_executor.h"
#include "i_both_eyes_executor.h"
#include "i_depth_reader.h"
#include "i_eye_shift_executor.h"
#include "stereo/D3D9/d3d9_depth_sampler.h"
#include "stereo/D3D9/d3d9_draw_shift_binder.h"
#include "stereo/D3D9/d3d9_edited_shader_table.h"
#include "stereo/D3D9/d3d9_eye_call_repeater.h"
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
             *
             * If the recipe lists the pixel shaders, one execution of a frame gives the pictures of both eyes (see D3D9EyeCallRepeater). The replay then also fails when a draw uses a pixel
             * shader that is not in the list, and when the application uses state blocks. The depth can be measured only if the application itself draws the scene to a depth buffer that can
             * be read.
             */
            class StereoD3D9CallExecutor : public ::Replay::ReplayEngineDLL::D3D9CallExecutor,
                                           public IBothEyesExecutor,
                                           public IDepthReader,
                                           public IEyeShiftExecutor
            {
            public:
                StereoD3D9CallExecutor(::Replay::ReplayEngineDLL::ObjectRemapper* in_remapper_ptr);

                void begin_frame       (const float&                                   in_eye_separation,
                                        const float&                                   in_convergence_distance) override;
                bool execute           (const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                        const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                        std::string*                                   out_error_ptr) override;
                bool makes_both_eyes   ()                                                       const override;
                void on_frame_presented()                                                             override;
                bool read_depth        (const Stereo::Core::PixelRect&                 in_picture,
                                        std::vector<float>*                            out_depth_f32_vec_ptr,
                                        std::string*                                   out_error_ptr) override;
                void reset             ()                                                             override;
                void restore_state     ()                                                             override;

                /* Has an effect only with shader edits, and not if makes_both_eyes(). */
                void set_eye_shift(const Core::EyeShift& in_eye_shift) override;

                /* Whether read_depth() is going to be used. Must be set before the replay is played. */
                void set_is_depth_measured(const bool& in_is_depth_measured);

                /* Must be set before the replay is played. */
                void set_shader_edit_set(const Analysis::Recipe::ShaderEditSet& in_edit_set);

                void set_shown_eye(const Analysis::Recipe::Eye& in_eye) override;

                bool take_scene_draw(Analysis::APIDumpAnalysis::DrawProjection* out_projection_ptr,
                                     Core::PixelRect*                           out_picture_ptr) override;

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

                /* Creates a shader with the changed code. */
                bool execute_with_code(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                       const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                       const std::vector<uint32_t>&                   in_code_word_vec,
                                       std::string*                                   out_error_ptr);

                /* Makes a call with m_eye_call_repeater: once or for each eye. */
                bool execute_for_both_eyes(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                           const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                           std::string*                                   out_error_ptr);

                /* Tells m_eye_call_repeater what a call that has succeeded has set or created. */
                bool follow_call(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                 const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                 std::string*                                   out_error_ptr);

                /* The depth buffer that read_depth() reads, and its size; nullptr if there is none that can be read. */
                Interception::Hooks::D3D9::IDirect3DTexture9* find_depth_texture_ptr(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                                                                     Interception::Hooks::D3D9::D3DSURFACE_DESC*  out_description_ptr) const;

                void* get_back_buffer_ptr(void* in_device_ptr) override;

                /* The live object that a call made; nullptr if the call failed when it was recorded. */
                bool get_created_object(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                        const size_t&                                in_n_argument,
                                        void**                                       out_live_object_ptr_ptr,
                                        std::string*                                 out_error_ptr) const;

                /* The live object that a call is given; nullptr if it is given none. */
                bool get_given_object(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                      const size_t&                                in_n_argument,
                                      void**                                       out_live_object_ptr_ptr,
                                      std::string*                                 out_error_ptr) const;

                /* Gets m_eye_call_repeater ready for a call that it does not make. Returns false, with the reason in the error, if the call cannot be made for both eyes. */
                bool prepare_unrepeated_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                             std::string*                                 out_error_ptr);

                void release_device_objects() override;

                /* Whether the call succeeded when it was recorded. */
                static bool did_call_succeed(const Capture::APIDumpLoader::DumpedAPICall& in_call);

                /* The code that a call which creates a shader gives to the API. */
                static bool get_code_words(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                           const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                           std::vector<uint32_t>*                         out_code_word_vec_ptr,
                                           std::string*                                   out_error_ptr);

                /* The structure that a call is given; nullptr if it is given none. Returns false, with the reason in the error, if it is given one that the workload does not have. */
                template<typename Structure>
                static bool get_given_structure(const Capture::APIDumpLoader::DumpedAPICall&   in_call,
                                                const ::Replay::ReplayEngineDLL::IChunkSource& in_chunk_source,
                                                const size_t&                                  in_n_argument,
                                                const Structure**                              out_structure_ptr_ptr,
                                                std::string*                                   out_error_ptr)
                {
                    const auto& argument = in_call.arg_in_vec.at(in_n_argument);
                    bool        result   = true;

                    *out_structure_ptr_ptr = nullptr;

                    if (argument.type == APIInterceptor::ARGTYPE_DATA_CHUNK_ID)
                    {
                        const Capture::APIDumpLoader::DataChunk* const chunk_ptr = in_chunk_source.get_data_chunk_ptr(argument.get_data_chunk_id() );

                        if (chunk_ptr == nullptr)
                        {
                            result = false;
                        }
                        else
                        if (chunk_ptr->size() != 0) /* a null pointer is recorded as an empty chunk */
                        {
                            result                 = (chunk_ptr->size() >= sizeof(Structure) );
                            *out_structure_ptr_ptr = (result) ? reinterpret_cast<const Structure*>(chunk_ptr->data() )
                                                              : nullptr;
                        }
                    }
                    else
                    {
                        result = (argument.get_ptr_as_u64() == 0);
                    }

                    if (result == false)
                    {
                        *out_error_ptr = "The workload does not have a rectangle or viewport that the application gave to a call.";
                    }

                    return result;
                }

                /* CreatePixelShader(self, pFunction, ppShader) and CreateVertexShader(self, pFunction, ppShader): the dumper adds the code after the arguments. */
                static constexpr size_t CODE_ARGUMENT           = 3;
                static constexpr size_t CREATED_SHADER_ARGUMENT = 2;

                Stereo::D3D9::D3D9DepthSampler        m_depth_sampler;
                Core::EyeShift                        m_eye_shift;
                bool                                  m_has_shader_edits;      /* whether the recipe has the section */
                bool                                  m_is_depth_measured;
                uint32_t                              m_n_frame;
                Stereo::D3D9::D3D9ReadableDepthBinder m_readable_depth_binder;
                Stereo::D3D9::D3D9EditedShaderTable   m_shader_table;
                Analysis::Recipe::Eye                 m_shown_eye;
                Stereo::D3D9::D3D9DrawShiftBinder     m_draw_shift_binder;     /* declared after the table, which it reads */
                Stereo::D3D9::D3D9EyeCallRepeater     m_eye_call_repeater;     /* as above                                 */
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_STEREO_D3D9_CALL_EXECUTOR_H */
