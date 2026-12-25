/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_I_D3D9_EYE_RENDERER_H
#define STEREO_CONVERTERDLL_I_D3D9_EYE_RENDERER_H

#include "common/api_function_argument.h"
#include "common/types.h"
#include "interception/hooks/D3D9/types.h"
#include "picture_placement.h"
#include "types.h"
#include <stdint.h>
#include <vector>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Draws both eyes of a Direct3D 9 application, from the calls that the application makes. How that is done depends on the application, so there is more than one such class: the
         * recipe says which (see LiveStereoConverter). Each ends the application on what it cannot follow. Not thread-safe: the caller serializes the calls.
         */
        class ID3D9EyeRenderer
        {
        public:
            virtual ~ID3D9EyeRenderer()
            {
                /* Stub */
            }

            /* nullptr until the application has made its device. */
            virtual Interception::Hooks::D3D9::IDirect3DDevice9* get_device_ptr() const = 0;

            /* The surface with the images of both eyes, side by side. It holds the finished frame once on_pre() was given the call that presents it. The caller must not release it. nullptr
             * if there is no device.
             */
            virtual Interception::Hooks::D3D9::IDirect3DSurface9* get_picture_surface_ptr() const = 0;

            /* Where the picture is in the image of an eye, and how much larger. Unchanged until the application has made its device. */
            virtual const PicturePlacement& get_placement() const = 0;

            virtual EyeRendererStatistics get_statistics() const = 0;

            /* Whether the renderer is to be given the calls of the function. */
            virtual bool is_followed(const APIInterceptor::APIFunction& in_function) const = 0;

            /* Whether the renderer is to be given the calls of the function after they are made, too. */
            virtual bool is_followed_after_the_call(const APIInterceptor::APIFunction& in_function) const = 0;

            /* The call has been made. */
            virtual void on_post(const APIInterceptor::APIFunction&         in_function,
                                 const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                 const HRESULT&                             in_hresult) = 0;

            /* The call is about to be made. Returns false if the renderer has made it, so that it must not be made again. */
            virtual bool on_pre(const APIInterceptor::APIFunction&         in_function,
                                const uint32_t&                            in_n_arguments,
                                const APIInterceptor::APIFunctionArgument* in_arguments_ptr) = 0;

            /* Reads the images of both eyes, side by side (see D3D9SideBySideTarget::read_pixels()). */
            virtual bool read_eyes(uint32_t*             out_width_ptr,
                                   uint32_t*             out_height_ptr,
                                   std::vector<uint8_t>* out_pixel_u8_vec_ptr) const = 0;

            /* Places the eyes for the frame that begins: how far they are apart, and at which distance they converge, in the units of the application. To be called between two frames, because
             * all draws of a frame must be shifted alike: many of them have to meet the depth of an earlier one exactly.
             */
            virtual void set_eye_placement(const float& in_eye_separation,
                                           const float& in_convergence_distance) = 0;

            /* The size of the images that the eyes are shown (0: the size that the application asks for). To be called before the application makes its device. */
            virtual void set_target_eye_size(const uint32_t& in_width,
                                             const uint32_t& in_height) = 0;

            /* The report about the frame that ended last. To be called once for each frame, after on_pre() was given the call that presents it. */
            virtual EyeFrameReport take_frame_report() = 0;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_I_D3D9_EYE_RENDERER_H */
