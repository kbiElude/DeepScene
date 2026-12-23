/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_REPLAY_ENGINEDLL_TYPES_H
#define STEREO_REPLAY_ENGINEDLL_TYPES_H

#include "analysis/recipe/types.h"
#include "replay/replay_engine_dll/types.h"
#include <functional>
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

namespace Stereo
{
    namespace Replay
    {
        namespace EngineDLL
        {
            /* A vertex shader that the replay has made. */
            struct CreatedVertexShader
            {
                uint64_t                              code_hash         = 0;       /* of the code as the application gives it        */
                const Analysis::Recipe::EditedShader* edited_shader_ptr = nullptr; /* nullptr if the recipe does not list the shader */
            };

            /* Where the eyes are for a draw, in the units of the program's camera; 0 distances and limits mean none. */
            struct DrawDepth
            {
                float anchor_distance      = 0.0f; /* convergence distance of the shift that a camera starts with (see ViewAnchorDepth) */
                float anchor_separation    = 0.0f; /* eye separation of that shift                                                      */
                float convergence_distance = 0.0f; /* of the matrices and of the vertices moved on the processor                        */
                float eye_separation       = 0.0f; /* of the same                                                                       */
                float separation_limit     = 0.0f; /* the most that the eyes of a moved or pushed draw may be apart                     */
            };

            /* Which variant of a matrix is in the device, as far as the binder knows. */
            enum class EyeMatrixBinding
            {
                LEFT,
                MONO,
                NOTHING, /* the call has not been executed since it was kept */
                RIGHT
            };

            /* How the replay executes the calls of a frame. */
            enum class FrameExecution
            {
                BUFFERED_ONCE, /* the calls are read up to the present, then executed once  */
                DIRECT,        /* each call is executed as it is read                       */
                TWICE,         /* the calls are read up to the present, then executed twice */
                VARIANTS       /* the frames before the last are executed as in TWICE; the last frame is executed once per variant, for the left eye */
            };

            /* A call of a buffered frame, or a vertex span: calls of a glBegin..glEnd block that follow each other and only give vertices and their attributes. A span is
             * kept and made as one, because a block can have thousands of such calls (see FrameBuffer).
             */
            struct FrameItem
            {
                size_t index          = 0;     /* of the call in FrameBuffer::get_call_vec(), or of the first call of the span in FrameBuffer::get_recorded_call_vec() */
                bool   is_vertex_span = false;
                size_t n_calls        = 1;
                size_t n_first_call   = 0;     /* the position in the frame of the first of the calls */
            };

            /* One way of playing the last frame in the VARIANTS mode: which draws are left out in addition to those the recipe leaves
             * out, and where the frame is cut.
             */
            struct FrameVariant
            {
                std::vector<Analysis::Recipe::PassDraw> skipped_pass_draw_vec;
                std::vector<uint64_t>                   skipped_pass_key_vec;  /* the draws of these passes are all left out */
                uint64_t                                truncate_draw_key    = 0;     /* truncates_after_draw: the key of the structure of the draw */
                uint64_t                                truncate_pass_key    = 0;     /* truncates_after_draw: the key of the pass that it is in */
                bool                                    truncates_after_draw = false; /* the frame is cut after the last call of the draws with that structure in that pass */
            };

            typedef ::Replay::ReplayEngineDLL::FrameImage      FrameImage;
            typedef std::function<bool(const uint64_t&)>        FrameLiveFunc; /* whether the frame is live: the slice needs its content */
            typedef ::Replay::ReplayEngineDLL::PlaybackState   PlaybackState;
            typedef ::Replay::ReplayEngineDLL::PlaybackStatus  PlaybackStatus;
            typedef ::Replay::ReplayEngineDLL::WindowPlacement WindowPlacement;

            /* Applies to the frames first_frame to last_frame (counted from 0). The other frames are executed as they are read. */
            struct FrameExecutionOptions
            {
                Analysis::Recipe::Eye eye            = Analysis::Recipe::Eye::LEFT; /* BUFFERED_ONCE: the eye to render for; TWICE: the left one, then the right one */
                uint32_t              first_frame    = 0;
                uint32_t              last_frame     = UINT32_MAX;
                FrameExecution        mode           = FrameExecution::DIRECT;
                bool                  restores_state = false;                       /* TWICE: the state of the device is restored before the second execution */
                uint64_t              truncate_draw_key = 0;                        /* truncates_after_draw: the key of the structure of the draw */
                uint64_t              truncate_pass_key = 0;                        /* truncates_after_draw: the key of the pass that it is in */
                bool                  truncates_after_draw = false;                 /* the last frame (last_frame) is cut after the last call of the draws with that structure in that pass. The
                                                                                      * image is what has been drawn up to that point; it shows whether those draws draw anything and whether later draws cover them */
                std::vector<FrameVariant> variant_vec;                              /* VARIANTS: the ways to play the last frame. The Nth execution produces the image of the Nth variant. The state of
                                                                                      * the device is restored between executions if restores_state is set */
            };
        }
    }
}

#endif /* STEREO_REPLAY_ENGINEDLL_TYPES_H */
