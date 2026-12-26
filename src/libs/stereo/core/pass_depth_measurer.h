/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CORE_PASS_DEPTH_MEASURER_H
#define STEREO_CORE_PASS_DEPTH_MEASURER_H

#include "stereo/core/fast_depth_range_measurer.h"
#include "stereo/core/frame_depth_ledger.h"
#include "stereo/core/types.h"
#include <array>
#include <stddef.h>
#include <stdint.h>

namespace Stereo
{
    namespace Core
    {
        /* Measures how deep each frame is from the depth buffers of its passes, for the live converter and the replay alike. A pass is
         * measured if it has an affected draw with a perspective projection; the projection of the first one turns the depths into distances.
         * The adapter reads the depth buffer when a pass ends and passes the depths here; the results are gathered by frame (see
         * FrameDepthLedger).
         *
         * Matrices are column-major, as OpenGL has them. Not thread-safe.
         */
        class PassDepthMeasurer
        {
        public:
            /* Nothing is measured if in_is_measuring is false. in_near_fraction is that of DepthRangeMeasurer::measure(). */
            PassDepthMeasurer(const bool&  in_is_measuring,
                              const float& in_near_fraction);

            /* Records a read of the depth of the pass that just ended whose result comes later; in_slot is the place where the adapter has it. in_is_depth_unwritten: see
             * DepthRange::is_depth_unwritten.
             */
            void add_pending(const uint32_t& in_slot,
                             const bool&     in_is_depth_unwritten);

            /* Measures the depths of a read that was recorded with add_pending(), for the frame in which it was started. */
            void add_result(const PendingDepthRead& in_read,
                            const float*            in_depth_ptr,
                            const size_t&           in_n_depths);

            /* Measures the depths of the pass that just ended, read at once, for the frame being made. */
            void add_result_now(const float*  in_depth_ptr,
                                const size_t& in_n_depths,
                                const bool&   in_is_depth_unwritten);

            /* See FrameDepthLedger::end_frame(). */
            void end_frame(const uint32_t& in_lag);

            /* Ends the pass being made (its depth buffer is about to be cleared, or the frame ends). Returns true if its depth is to be read. */
            bool end_pass();

            /* See FrameDepthLedger::forget_pending(). */
            void forget_pending();


            /* Whether the next affected draw is to be reported with on_affected_draw(), so that its projection is read only then. */
            bool needs_projection() const;

            /* Reports the projection of an affected draw. */
            void on_affected_draw(const std::array<float, 16>& in_projection_f32mat);

            /* See FrameDepthLedger::pop_pending(). */
            bool pop_pending(const bool&       in_only_older_frames,
                             PendingDepthRead* out_read_ptr);

            /* See FrameDepthLedger::take_ready(). */
            bool take_ready(DepthRange* out_range_ptr,
                            float*      out_x_scale_ptr);

        private:
            DepthRange measure(const float*  in_depth_ptr,
                               const size_t& in_n_depths,
                               const float&  in_z_scale,
                               const float&  in_z_shift,
                               const bool&   in_is_depth_unwritten);

            bool                   m_has_perspective_draws; /* the pass being made has an affected draw with a perspective projection */

            bool                   m_is_measuring;
            FrameDepthLedger       m_ledger;
            FastDepthRangeMeasurer m_measurer;
            float                  m_near_fraction;
            std::array<float, 16>  m_projection_f32mat;     /* of the first such draw of the pass                                     */
        };
    }
}

#endif /* STEREO_CORE_PASS_DEPTH_MEASURER_H */
