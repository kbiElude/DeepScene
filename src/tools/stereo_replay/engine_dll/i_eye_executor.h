/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_I_EYE_EXECUTOR_H
#define STEREO_REPLAY_ENGINEDLL_I_EYE_EXECUTOR_H

#include "analysis/api_dump_analysis/types.h"
#include "analysis/recipe/types.h"
#include <array>
#include <functional>
#include <stdint.h>
#include <vector>

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* Tells whether an object the application creates has a separate copy for each eye (see PerEyeTexture). The object is
             * identified by the address the dump gives it. The executor asks when it creates the object, which is also when it
             * creates the copies.
             */
            typedef std::function<bool(const uint64_t& in_dumped_address)> PerEyePredicate;

            /* An executor of the calls of one API that keeps a separate copy of some objects for each eye. */
            class IEyeExecutor
            {
            public:
                virtual ~IEyeExecutor() = default;

                /* Puts in_matrix in front of the view matrix of the device (16 numbers, column by column, as OpenGL stores them) and sets
                 * out_previous_matrix_ptr to the matrix that was there, for set_view_matrix() to put back. Returns false, and changes nothing, if
                 * the executor cannot do that, which is what the default implementation does.
                 */
                virtual bool premultiply_view_matrix(const std::array<float, 16>& in_matrix,
                                                     std::array<float, 16>*       out_previous_matrix_ptr)
                {
                    (void) in_matrix;
                    (void) out_previous_matrix_ptr;

                    return false;
                }

                /* Reads the depth of what was drawn (0 near, 1 far) as live playback measures it: of a small copy of the picture where one can be
                 * made (see GLDepthSampler), else of the whole of it. Returns false if the executor cannot, which is what the default
                 * implementation does.
                 */
                virtual bool read_depth(std::vector<float>* out_depth_f32_vec_ptr)
                {
                    (void) out_depth_f32_vec_ptr;

                    return false;
                }

                /* Reads the model-view matrix of the device (16 numbers, column by column). Not for use inside a block of vertices. Returns
                 * false if the executor cannot, which is what the default implementation does.
                 */
                virtual bool read_modelview(std::array<float, 16>* out_modelview_f32mat_ptr)
                {
                    (void) out_modelview_f32mat_ptr;

                    return false;
                }

                /* Reads the projection matrix of the device (16 numbers, column by column). Not for use inside a block of vertices. Returns
                 * false if the executor cannot, which is what the default implementation does.
                 */
                virtual bool read_projection(std::array<float, 16>* out_projection_f32mat_ptr)
                {
                    (void) out_projection_f32mat_ptr;

                    return false;
                }

                /* Sets out_viewport_ptr to the viewport that the device has now: the one that the program set or, if it set none, the one of its window. Returns
                 * false if the executor cannot tell, which is what the default implementation does.
                 */
                virtual bool read_viewport(Analysis::APIDumpAnalysis::Viewport* out_viewport_ptr)
                {
                    (void) out_viewport_ptr;

                    return false;
                }

                /* Sets the eye that the following calls are executed for, until the next call of set_eye(). Objects that have a copy
                 * per eye resolve to the copy of that eye. The initial eye is the left one, which is also used for frames that are not
                 * rendered for two eyes.
                 */
                virtual void set_eye(const Analysis::Recipe::Eye& in_eye) = 0;

                /* Sets the view matrix of the device. Returns false if the executor cannot, which is what the default implementation does. */
                virtual bool set_view_matrix(const std::array<float, 16>& in_matrix)
                {
                    (void) in_matrix;

                    return false;
                }

                /* Tells how many times the frame about to be played is executed (1 or 2). An executor that keeps a copy of an object per
                 * eye uses it like this. If the frame is executed once, the executor brings the copy of the eye that is not executed up to
                 * date itself. If the frame is executed twice, the other execution does that. The default implementation does nothing.
                 */
                virtual void set_n_executions(const uint32_t& in_n_executions)
                {
                    (void) in_n_executions;
                }

                /* Sets the predicate that tells which objects have a copy per eye. Without a predicate, no object has one. */
                virtual void set_per_eye_predicate(const PerEyePredicate& in_predicate) = 0;
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_I_EYE_EXECUTOR_H */
