/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_SCENE_DEPTH_READER_H
#define STEREO_CONVERTERDLL_D3D9_SCENE_DEPTH_READER_H

#include "analysis/api_dump_analysis/types.h"
#include "interception/hooks/D3D9/types.h"
#include "stereo/core/pass_depth_measurer.h"
#include "stereo/core/types.h"
#include "stereo/D3D9/d3d9_depth_sampler.h"
#include <memory>
#include <stdint.h>
#include <string>
#include <vector>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Finds out how deep the scene of each frame of a Direct3D 9 application is, without waiting for the graphics card: a small copy of the depth buffer is made when a pass ends,
         * and read when the next frame ends. What the depths mean is for Stereo::Core::PassDepthMeasurer.
         *
         * The copies belong to the device: release() must be called before the device is reset.
         */
        class D3D9SceneDepthReader
        {
        public:
            /* The depth that take_frame_depth() gives is that of the frame before the one that ended last. */
            static constexpr uint32_t DEPTH_LAG = 1;

            /* See PassDepthMeasurer. */
            D3D9SceneDepthReader(const bool&  in_is_measuring,
                                 const float& in_near_fraction);

            D3D9SceneDepthReader           (const D3D9SceneDepthReader&) = delete;
            D3D9SceneDepthReader& operator=(const D3D9SceneDepthReader&) = delete;

            /* The frame ends, after its last pass. Returns false, with the reason in the error, if a copy cannot be read. */
            bool end_frame(std::string* out_error_ptr);

            /* The depth buffer is about to be cleared or replaced, or the frame ends. The texture is that of the depth buffer, nullptr if there is none. Returns false, with the reason in
             * the error, if the depth of the pass is needed and cannot be copied. in_is_depth_unwritten: see Core::DepthRange::is_depth_unwritten.
             */
            bool end_pass(Interception::Hooks::D3D9::IDirect3DDevice9*  in_device_ptr,
                          Interception::Hooks::D3D9::IDirect3DTexture9* in_depth_texture_ptr,
                          const uint32_t&                               in_texture_width,
                          const uint32_t&                               in_texture_height,
                          const bool&                                   in_is_depth_unwritten,
                          std::string*                                  out_error_ptr);

            /* Whether the next draw of the scene is to be reported with on_scene_draw(). */
            bool needs_projection() const;

            /* Reports the projection of a draw of the scene, and the part of the depth buffer that it draws to. */
            void on_scene_draw(const Analysis::APIDumpAnalysis::DrawProjection& in_projection,
                               const Stereo::Core::PixelRect&                   in_picture);

            void release();

            /* The depth of a frame (see DEPTH_LAG), once, and the horizontal scale of the camera that it was drawn with. Returns false if it has none. */
            bool take_frame_depth(Stereo::Core::DepthRange* out_depth_range_ptr,
                                  float*                    out_projection_x_scale_ptr);

        private:
            /* A place for a copy that was made and not read yet. */
            struct Slot
            {
                bool                                            is_used = false;
                std::unique_ptr<Stereo::D3D9::D3D9DepthSampler> sampler_ptr;
            };

            /* A free slot; there are as many as the frames of the application need. */
            uint32_t find_free_slot();

            std::vector<float>              m_depth_f32_vec;
            Stereo::Core::PassDepthMeasurer m_measurer;
            Stereo::Core::PixelRect         m_picture; /* of the pass being made */
            std::vector<Slot>               m_slot_vec;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_SCENE_DEPTH_READER_H */
