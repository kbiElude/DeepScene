/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Types of a recipe (JSON, see recipe_loader.h): which calls to change, and how, to render each eye.
 * Frames and passes are named by match keys (see MatchKeyBuilder), which are stable across runs, unlike indices and analysis IDs.
 */
#ifndef RECIPE_TYPES_H
#define RECIPE_TYPES_H

#include "analysis/api_dump_analysis/types.h"
#include "common/types.h"
#include "utils/files/types.h"
#include <array>
#include <map>
#include <stdint.h>
#include <string>
#include <vector>

namespace Analysis
{
    namespace Recipe
    {
        /* The axes of a translation: the first three components of the last row of a matrix move along them. */
        enum class Axis
        {
            X,
            Y,
            Z
        };

        /* What a rule does to the matrix of a call. */
        enum class ActionKind
        {
            EYE_CONVERGENCE, /* shears the projection to converge at the baked or replay-set distance; none: no change              */
            EYE_OFFSET,      /* translates along an axis by +/- half the eye separation (a replay setting)                          */
            MULTIPLY,        /* the matrix of the recipe is multiplied with the matrix of the call                                  */
            REPLACE          /* the matrix of the recipe replaces the matrix of the call                                            */
        };

        /* What a replay does with a frame that uses what an earlier frame left in a texture (a depth buffer is one, too) and writes to it, if there is no copy for each eye. */
        enum class CarriedTexturePolicy
        {
            FAIL, /* stop with an error                                         */
            MONO  /* play it once and as it is, and show the image to both eyes */
        };

        /* What the recipe does to a draw. */
        enum class DrawClass
        {
            AFFECTED,  /* the rules apply to it                                                            */
            SKIPPED,   /* it is not played at all, in either eye (the calls that set its state are played) */
            UNAFFECTED /* the rules leave it alone                                                         */
        };

        /* The eye that the application is rendered for. */
        enum class Eye
        {
            LEFT,
            RIGHT
        };

        /* How often a draw is made for the two eyes. */
        enum class EyeDrawMode
        {
            EACH_EYE, /* for each eye, because the eyes see different things                                    */
            ONCE      /* for the left eye only, and both use the result: a step of a simulation or a shadow map */
        };

        /* Restricts a rule to a kind of matrix. Direct3D matrices are row-major and multiply row vectors. A perspective projection has the
         * last column (0, 0, 1, 0). An orthographic projection has the last column (0, 0, 0, 1).
         */
        /* How a converter keeps time for an application when no program that shows the images does. */
        enum class FramePacingMode
        {
            HOLD_TO_RATE, /* the application is held to a number of frames a second                     */
            SCREEN_ONLY   /* only a program that shows the images keeps time; the application runs free */
        };

        /* How the live converter finds out what the draws of a Direct3D 9 application are. */
        enum class LiveAnalysisKind
        {
            CALLS,  /* all calls are analyzed, as for the baking of a recipe               */
            SHADERS /* only the shaders of a draw say what it is (see ShaderEditSet): fast */
        };

        enum class MatrixKind
        {
            ANY,
            ORTHOGRAPHIC,
            PERSPECTIVE
        };

        /* The order of a product, where M is the matrix of the call and X is the matrix of the recipe. */
        enum class MultiplyOrder
        {
            POST, /* M * X */
            PRE   /* X * M */
        };

        /* The API of a function that a rule can be about. Each API has its own names for its transform states. */
        /* What becomes of something that the application gives in pixels when the converter makes the picture larger. */
        enum class ResolutionMode
        {
            FIXED,          /* the application gives it in the same pixels at every size of the picture */
            FOLLOWS_PICTURE /* it is as many times larger as the picture                                */
        };

        /* How a number that an application gives to a shader depends on the size of what is drawn to. */
        enum class ResolutionScaling
        {
            DIVIDED,   /* it gets smaller, as the size of a pixel in the coordinates of a texture does */
            MULTIPLIED /* it gets larger, as a size in pixels does                                     */
        };

        enum class RuleApi
        {
            D3D7,
            D3D8
        };

        /* Which draws of an edited shader line their pixels up with those of a texture or of the screen. In some APIs that takes an offset of half a pixel, which the application
         * works out from the size that it knows. The edits of the shader correct the offset for a larger picture, with what is given to them next to the shift.
         */
        enum class PixelAlignmentMode
        {
            EVERY_DRAW,
            NONE,
            UNSHIFTED_DRAWS /* those that are not shifted: the shader draws the scene as well, whose vertices must stay where they are */
        };

        /* Where a shader reads a value that the replay or the converter gives it. Each shader format has its own kinds. */
        enum class ShaderBindingKind
        {
            PS_FLOAT_CONSTANT, /* D3D9_BYTECODE: a float constant register of the pixel shader (c0 and up)  */
            VS_FLOAT_CONSTANT  /* D3D9_BYTECODE: a float constant register of the vertex shader (c0 and up) */
        };

        enum class ShaderEditKind
        {
            INSERT, /* puts words in front of a word */
            REPLACE /* puts words in place of others */
        };

        /* The form in which the application gives its shaders to the API. */
        enum class ShaderFormat
        {
            D3D9_BYTECODE /* the tokens that IDirect3DDevice9::CreateVertexShader takes */
        };

        /* Which draws of an edited shader the eyes see from different places. */
        enum class ShaderShiftMode
        {
            ALWAYS,          /* every draw                                                               */
            BY_PIXEL_SHADER, /* those with some pixel shaders (see EditedShader::pixel_shader_shift_map) */
            NEVER            /* none: the shader is used as it is made                                   */
        };

        /* What to do with a frame whose shape the recipe does not know. */
        enum class UnknownFramePolicy
        {
            FAIL, /* stop with an error                              */
            MONO, /* play it as it is, for both eyes                 */
            SKIP  /* do not play it                                  */
        };

        /* A rule applies only to calls in which an argument has this value. */
        struct ArgumentCondition
        {
            uint32_t argument_index = 0; /* position in the call's arguments; 0 is the object it is called on       */
            uint32_t value          = 0;
        };

        /* Author overrides for one scene. 0 means unset. A set value wins over measured and recipe-wide values. The scene is identified by its shape key or by what was measured of it:
         * - nothing_nearer_than: all that was measured is farther away than that. What such a scene shows writes no depth, as particles often do, so only its backdrop is measured.
         * - is_depth_unwritten: only draws that write no depth were measured (see EditedShader::measures_unwritten_depth).
         */
        struct SceneComfort
        {
            bool     balances_convergence = false; /* as Comfort::balances_convergence, for this scene alone                                                 */
            float    convergence_distance = 0.0f;  /* in the units of the camera of the application                                                          */
            bool     is_depth_unwritten   = false; /* needs Comfort::measures_depth                                                                          */
            float    max_far_parallax     = 0.0f;  /* as Comfort::max_far_parallax                                                                           */
            float    max_near_parallax    = 0.0f;  /* as Comfort::max_near_parallax                                                                          */
            float    max_separation       = 0.0f;  /* the limit on how far apart the eyes may be, in the units of the camera; wins over the two limits above */
            float    nothing_nearer_than  = 0.0f;  /* in the units of the camera; needs Comfort::measures_depth                                              */
            uint64_t shape_key            = 0;     /* 0 if the scene is identified by what was measured                                                      */
        };

        /* Where the eyes converge for a scene and how far apart they may be (0 means no limit). */
        struct ComfortLimits
        {
            float distance       = 0.0f;
            bool  is_far_limit   = false; /* the limit comes from the farthest surfaces */
            float max_separation = 0.0f;
        };

        /* Author limits on how much the eyes are asked to do; they do not depend on the scene. */
        struct Comfort
        {
            /* Also use the baked layers (flat_layer_, overlay_ and eye_space_draw_key_vec). Off by default. */
            bool uses_automatic_layers = false;

            /* Whether the convergence distance fits the scene depth into both parallax limits (needs max_near_parallax and max_far_parallax),
             * instead of being the median vertex depth. A distance set by the scene (see SceneComfort) is kept.
             */
            bool balances_convergence = false;

            /* A draw whose origin is nearer than this fraction of the convergence distance counts as attached to the camera and is drawn the
             * same for both eyes. 0 means none.
             */
            float camera_attached_depth = 0.0f;

            /* Whether a converter tells a cut from an object that passes the camera by the measured depth, and takes the distance and the
             * limit of the new scene at once only at a cut. A limit that falls within a scene is then followed faster than one that rises.
             * Needs measures_depth, and takes the place of snaps_at_cuts. Off by default.
             */
            bool detects_cuts_by_depth = false;

            /* Whether a converter eases the eyes by elapsed time (frame-rate independent) instead of by a fixed fraction per frame. Off by default. */
            bool eases_by_time = false;

            /* Keys (signature and size) of draws whose vertices are already in eye space. Not treated as attached to the camera. */
            std::vector<uint64_t> eye_space_cover_key_vec;

            /* Whether pushes_unaffected leaves alone the draws that sample a copy of the picture (a bloom, a glow made of the picture itself): moving such a draw moves the picture it is
             * made of, so the picture below it would not line up with it. A draw that the recipe names as pushed is pushed all the same. Off unless the recipe asks.
             */
            bool leaves_picture_filters_unpushed = false;

            /* 0 to 1: how much a depth strength above 1 also raises the scene limits (see SceneSeparation). 0 (default): the limits are a
             * ceiling; 1: they grow in proportion. A strength below 1 lowers the limits regardless.
             */
            float limits_follow_strength = 0.0f;

            /* Largest distance between the eye pictures at the farthest surface of a scene, as a fraction of the picture width. 0 means no limit. */
            float max_far_parallax = 0.0f;

            /* Largest distance between the eye pictures at the nearest surface, as a fraction of the picture width; the separation is reduced
             * to fit. 0 means no limit.
             */
            float max_near_parallax = 0.0f;

            /* Whether a converter that can (see RecipeStereoPlanner::on_frame_depth) measures the surface depth of each frame live and checks it
             * against the limits, instead of using the baked values (see SceneSeparation). Author values (see SceneComfort) are kept.
             */
            bool measures_depth = false;

            /* Fraction of the surfaces of a scene (counted by vertices) that counts as its nearest. */
            float near_fraction = 0.001f;

            /* Push toward the viewer of the draws the rules leave alone, as a fraction of the picture width. Only draws to the presented
             * image are pushed, not draws to a texture. 0 means no push.
             */
            float overlay_parallax = 0.0f;

            /* Push toward the viewer of protruding object parts named by DrawSelector::part_cover_key_vec, as a fraction of the picture
             * width. 0 means the same as overlay_parallax.
             */
            float part_parallax = 0.0f;

            /* Whether the recipe's pushed draws (see pushes_unaffected and DrawSelector) are pushed while no switch has been set (a run
             * without the VR player). Once the switch is set, it decides.
             */
            bool pushes_by_default = false;

            /* Whether all draws the rules leave alone are pushed by overlay_parallax, not only those listed in DrawSelector. For
             * applications whose left-alone draws are all overlay.
             */
            bool pushes_unaffected = false;

            /* What the recipe says about single scenes. At most one of them is identified by its measured depth. */
            std::vector<SceneComfort> scene_override_vec;

            /* Whether a converter jumps to the new scene distance and limit at a cut (target over 2x or under 0.5x the previous) instead
             * of easing. Off by default.
             */
            bool snaps_at_cuts = false;
        };

        /* Parallax for pre-transformed vertices (positions in pixels plus 1 / depth), which no matrix moves. The recipe supplies the angle
         * of view and the convergence distance. A vertex moves sideways, right for the left eye and left for the right eye, by
         *   (width / 2) / tan(field_of_view / 2) * (eye separation / 2) * (1 / depth - 1 / convergence_distance) pixels.
         * A vertex at the convergence distance is not moved.
         */
        struct ScreenParallaxSettings
        {
            float convergence_distance  = 0.0f;  /* in the units of the camera of the application; content at this distance has no parallax */
            float field_of_view_degrees = 90.0f; /* the angle of view across the width of the picture                                       */
            bool  is_enabled            = false; /* whether the recipe has the section                                                      */
        };

        /* Convergence distance for a draw (by signature), in camera units. RecipeBake measures it (see DepthHistogram). */
        struct DrawConvergence
        {
            float    distance      = 0.0f;
            uint64_t signature_key = 0;
        };

        /* What the recipe decides about one draw (see RecipeApplier::decide_draw). */
        struct DrawDecision
        {
            DrawClass draw_class        = DrawClass::AFFECTED;
            float     fixed_parallax    = 0.0f;  /* used if is_at_fixed_depth (see FixedDepthDraw::parallax)  */
            bool      is_at_fixed_depth = false; /* the draw is made once for both eyes and moved apart by fixed_parallax */
            bool      is_pushed         = false; /* the picture of the draw is moved sideways: by fixed_parallax, or toward the viewer */
        };

        /* What a caller knows about a draw. A replay knows the pass (has_pass); a live converter does not, so it gives the signature and
         * the view matrix instead. The cover key is known in both cases.
         */
        struct DrawQuery
        {
            uint64_t              cover_key            = 0;
            uint64_t              draw_key             = 0;     /* of the draw structure; used if has_pass                                              */
            bool                  has_pass             = false;
            bool                  is_cover_hold_waived = false; /* the caller cannot leave a draw alone because of its cover key (see decide_draw) */
            bool                  is_sampling_copied_color = false; /* the draw samples a copy of the picture (see DrawMeasurer::is_sampling_copied_color)  */
            uint64_t              pass_key             = 0;     /* of the pass structure; used if has_pass                                              */
            uint64_t              shape_key            = 0;     /* of the frame, which identifies the scene (see FixedDepthDraw)                        */
            uint64_t              signature_key        = 0;     /* names the draw for FixedDepthDraw, and for DrawRule if has_pass is false             */
            std::array<float, 16> view_matrix          = {};    /* used if has_pass is false                                                            */
        };

        /* Classifies draws by their signature at issue time (see MatchKeyBuilder::compute_draw_signature_key), which is all a live
         * converter knows. RecipeBake builds the rules. Tried in order; a draw no rule matches is affected.
         */
        struct DrawRule
        {
            DrawClass                          draw_class    = DrawClass::AFFECTED;
            bool                               is_pushed     = false;       /* the draw is moved toward the viewer (Recipe::pushed) */
            uint64_t                           signature_key = 0;
            std::vector<std::array<float, 16>> view_matrix_vec; /* if not empty, the rule applies only while the view matrix is one of these */
        };

        /* Draws held at one depth in some scenes, whatever else the recipe says about them (a skipped draw stays skipped). The eyes do not move
         * such a draw: it is made the same for both, and the two pictures of it are moved apart by the parallax. Both a replay and a live
         * converter know the signature of a draw and the shape of a frame; a live converter knows the shape of the frame before.
         */
        struct FixedDepthDraw
        {
            float                 parallax      = 0.0f; /* the distance between the two pictures, as a fraction of the picture width: above 0 in front of the screen, below 0 behind it */
            std::vector<uint64_t> shape_key_vec;        /* the scenes in which the draws are held                                                                                        */
            uint64_t              signature_key = 0;    /* of the draws (see MatchKeyBuilder::compute_draw_signature_key)                                                                */
        };

        /* A draw in one pass only. A live converter does not know the passes, so it cannot tell this pair from the plain draw. */
        struct PassDraw
        {
            uint64_t draw_key = 0; /* of a draw structure */
            uint64_t pass_key = 0; /* of a pass structure */
        };

        /* Names passes and draws by their match keys (see MatchKeyBuilder), which are the same in every run. */
        struct DrawSelector
        {
            std::vector<uint64_t> cover_key_vec; /* keys by signature and size (MatchKeyBuilder::compute_draw_cover_key); only "pushed" has them;
                                                  * tell apart draws of one structure; drawn flat, once for both eyes                                           */
            std::vector<uint64_t> draw_key_vec;  /* keys of draw structures                                                                                     */
            std::vector<uint64_t> part_cover_key_vec; /* like cover_key_vec, for the parts of an object that protrude from it; pushed by Comfort::part_parallax */
            std::vector<PassDraw> pass_draw_vec; /* a draw in one pass only: the most specific name there is                                                    */
            std::vector<uint64_t> pass_key_vec;  /* keys of pass structures                                                                                     */
        };

        /* One change to a matrix. Applies when every condition holds and the pass and frame match (no keys means any). Rules apply in
         * recipe order, each on the previous rule's result.
         */
        struct MatrixRule
        {
            ActionKind                     action_kind            = ActionKind::MULTIPLY;
            std::vector<ArgumentCondition> argument_condition_vec;
            APIInterceptor::APIFunction    function               = APIInterceptor::APIFunction::APIFUNCTION_UNKNOWN;
            std::array<float, 16>          left_matrix_fp32vec16  = {};
            uint32_t                       matrix_argument_index  = 0;                                                    /* argument holding the matrix */
            MatrixKind                     matrix_kind            = MatrixKind::ANY;
            MultiplyOrder                  multiply_order         = MultiplyOrder::POST;
            std::string                    name;                                                                          /* optional          */
            Axis                           offset_axis            = Axis::X;                                              /* EYE_OFFSET only   */
            std::vector<uint64_t>          pass_key_vec;
            std::array<float, 16>          right_matrix_fp32vec16 = {};
            std::vector<uint64_t>          shape_key_vec;
        };

        /* A texture of which each eye has its own copy. Identified by how it was made and the count of earlier textures made the same
         * way (see ResourceIdentity). RecipeBake measures it from the textures that frames carry over.
         */
        struct PerEyeTexture
        {
            uint64_t description_key = 0;
            uint32_t ordinal         = 0;
        };

        /* Convergence distance for a scene (by shape key), measured by RecipeBake. Used when the previous frame's shape is known;
         * DrawConvergence is the fallback.
         */
        struct SceneConvergence
        {
            float    distance  = 0.0f;
            uint64_t shape_key = 0;
        };

        /* Largest eye separation for a scene (by shape key, as in SceneConvergence), in camera units; measured by RecipeBake from
         * surface depth and Comfort. An unlisted scene has no limit.
         */
        struct SceneSeparation
        {
            float    max_separation = 0.0f;
            uint64_t shape_key      = 0;
        };

        /* See ShaderBindingKind. */
        struct ShaderBinding
        {
            uint32_t          index = 0; /* of the register */
            ShaderBindingKind kind  = ShaderBindingKind::VS_FLOAT_CONSTANT;
        };

        /* One of the four numbers of a float constant. */
        struct ShaderConstantComponent
        {
            ShaderBinding binding;
            uint32_t      component = 0; /* 0 to 3: x, y, z, w */
        };

        /* While the constant is below the limit, a draw that is otherwise made for each eye is made once, and both eyes have its picture. This is for an effect that does something to a
         * picture that the eyes could not put together, such as to exchange x and y. Uses ShaderConstantComponent.
         */
        struct SamePictureCondition
        {
            ShaderConstantComponent component;
            float                   limit      = 0.0f;
        };

        /* Where the depth of a draw comes from whose own shaders do not know it. Another draw, with the source shader, has the depths of several such draws in one constant: component_vec
         * says for the first, second and further flat draw after it which component is its depth.
         */
        struct FlatDepth
        {
            ShaderBinding         binding;                    /* of the constant of the source shader                                                                  */
            std::vector<uint32_t> component_vec;
            bool                  is_enabled         = false;
            uint64_t              source_shader_hash = 0;     /* of a pixel shader                                                                                     */
            float                 spread             = 1.0f;  /* for the eyes, the draws are this many times as far from the middle of them all as the application says */
        };

        /* Numbers of a constant that the application works out from the size of the picture that it knows. For a draw to larger targets, the shader is given what the application would have
         * worked out from their size. Uses ShaderBinding.
         */
        struct ResolutionInput
        {
            ShaderBinding         binding;
            std::vector<uint32_t> component_vec;                                 /* as ShaderConstantComponent::component */
            ResolutionScaling     scaling = ResolutionScaling::DIVIDED;
        };

        /* One change to the code of a shader. Code is a list of 32-bit words, and positions are always those of the code as the application made it. */
        struct ShaderEdit
        {
            std::vector<uint32_t> expected_word_vec;                /* REPLACE only: the words that are replaced; the code must have them there */
            ShaderEditKind        kind     = ShaderEditKind::INSERT;
            uint32_t              position = 0;                     /* index of a word                                                          */
            std::vector<uint32_t> word_vec;                         /* what is put there                                                        */
        };

        /* What a draw goes to, by the sizes and formats that the application gave it. */
        struct DrawTarget
        {
            uint32_t depth_format = 0; /* the number that the API has for the format of the depth buffer; 0: none */
            uint32_t format       = 0; /* the number that the API has for the format of the first render target   */
            uint32_t height       = 0;
            uint32_t width        = 0;
        };

        /* Draws that a pixel shader makes to a target of this kind, which differ from its other draws. Uses DrawTarget. */
        struct DrawTargetException
        {
            EyeDrawMode    draw_mode           = EyeDrawMode::EACH_EYE;
            bool           is_shift_suppressed = false;                           /* the draw is not shifted, whatever the vertex shader's entry says */
            ResolutionMode resolution_mode     = ResolutionMode::FOLLOWS_PICTURE; /* as in EditedPixelShader                                          */
            DrawTarget     target;
        };

        /* A pixel shader of the application, how often its draws are made, and how it is changed. Uses DrawTargetException, FlatDepth, ResolutionInput, SamePictureCondition and ShaderEdit. */
        struct EditedPixelShader
        {
            uint64_t                          code_hash        = 0;                               /* names the shader (see ShaderBytecodePatcher::compute_code_hash) */
            EyeDrawMode                       draw_mode        = EyeDrawMode::EACH_EYE;
            std::vector<ShaderEdit>           edit_vec;                                           /* as in EditedShader; can be empty                                */
            FlatDepth                         flat_depth;                                         /* if enabled, the pixel shift is that of a picture at this depth  */
            bool                              is_target_filled = false;                           /* the draws cover the whole target; the calls do not show that    */
            std::vector<ResolutionInput>      resolution_input_vec;                               /* only for the draws whose targets are made larger                */
            ResolutionMode                    resolution_mode  = ResolutionMode::FOLLOWS_PICTURE; /* of what the draws go to; matters only for a larger picture      */
            std::vector<SamePictureCondition> same_picture_condition_vec;                         /* one that holds is enough                                        */
            std::vector<DrawTargetException>  target_exception_vec;
        };

        /* A vertex shader of the application, and how it is changed. Uses ResolutionInput and ShaderEdit. */
        struct EditedShader
        {
            uint64_t                     code_hash                = 0;                        /* names the shader (see ShaderBytecodePatcher::compute_code_hash)                                              */
            std::vector<ShaderEdit>      edit_vec;                                            /* in ascending order of position, none inside another                                                          */
            bool                         limits_near_parallax     = false;                    /* the edits read ShaderEditSet::near_parallax_limit                                                            */
            bool                         measures_unwritten_depth = false;                    /* the draws write no depth, and say how deep the scene is where no other draw does                              */
            PixelAlignmentMode           pixel_alignment_mode     = PixelAlignmentMode::NONE;
            std::map<uint64_t, bool>     pixel_shader_shift_map;                              /* BY_PIXEL_SHADER only: whether a draw is shifted, by the hash of the code of the pixel shader it is made with */
            std::vector<ResolutionInput> resolution_input_vec;                                /* as in EditedPixelShader; needs ShaderEditSet::pixel_shader_vec, which says which targets are made larger       */
            ShaderShiftMode              shift_mode               = ShaderShiftMode::ALWAYS;
        };

        /* A limit that edited vertex shaders hold each vertex to, for draws that nothing measures. The shift of a vertex that comes nearer than half of the limit grows ever more slowly, and
         * never gets past the limit, so that what is nearer still looks nearer. The shaders read numbers made of the limit (see Stereo::Core::EyeShiftPlanner::plan_near_limit).
         */
        struct NearParallaxLimit
        {
            ShaderBinding binding;
            bool          is_enabled = false;
            float         parallax   = 0.0f;  /* between the pictures of the eyes, as a fraction of the width of the picture */
        };

        /* The shaders of an application that computes positions in shaders, where no matrix call can be changed. The edits make a shader add a shift to the position
         * it computes; the shift is given to it through a binding, for each eye. The list has every vertex shader the application draws with.
         *
         * An application that draws the scene into textures, or computes with pixel shaders, has a list of its pixel shaders, too, with every one it draws with. A pixel shader that
         * works out a position from a place on the screen is changed to undo the shift. Uses EditedPixelShader, EditedShader, NearParallaxLimit and ShaderBinding.
         */
        struct ShaderEditSet
        {
            Analysis::APIDumpAnalysis::ShaderPositionMatrixMap camera_matrix_map;                                 /* of the camera, for shaders that compute a position in the world first    */
            ShaderBinding                                      eye_shift_binding;
            ShaderFormat                                       format              = ShaderFormat::D3D9_BYTECODE;
            bool                                               is_enabled          = false;                       /* whether the recipe has the section                                        */
            NearParallaxLimit                                  near_parallax_limit;                               /* for EditedShader::limits_near_parallax                                    */
            ShaderBinding                                      pixel_eye_shift_binding;                           /* where the edited pixel shaders read the shift; only if there are any      */
            std::vector<EditedPixelShader>                     pixel_shader_vec;                                  /* empty: only what is drawn to the picture itself is drawn for each eye     */
            Analysis::APIDumpAnalysis::ShaderPositionMatrixMap position_matrix_map;                               /* of the positions in the vertex buffers, for measuring depth, too        */
            std::vector<EditedShader>                          shader_vec;
        };

        /* A part of the picture that the application draws to, or copies from or to, in the pixels that it has at the size of PictureResolution. */
        struct PictureArea
        {
            uint32_t       height = 0;
            ResolutionMode mode   = ResolutionMode::FIXED;
            uint32_t       width  = 0;
            uint32_t       x      = 0;
            uint32_t       y      = 0;
        };

        /* A texture, or another surface, that the application draws or copies the picture to, by the size that it has at the size of PictureResolution. */
        struct RenderTexture
        {
            uint32_t       format = 0; /* the number that the API has for it */
            uint32_t       height = 0;
            ResolutionMode mode   = ResolutionMode::FIXED;
            uint32_t       width  = 0;
        };

        /* What the application gives in pixels, and what becomes of each when the converter makes the picture larger. What is not listed is not known, and ends the application
         * when it is used with a larger picture. Uses PictureArea and RenderTexture.
         */
        struct PictureResolution
        {
            std::vector<PictureArea>   area_vec;
            uint32_t                   asked_height = 0;     /* the size of the picture that the application asked for when the lists were made */
            uint32_t                   asked_width  = 0;
            bool                       is_enabled   = false; /* whether the recipe has the section                                              */
            std::vector<RenderTexture> render_texture_vec;
        };

        /* Where the eyes converge and how far apart they are in the shift that a camera starts with (see ViewAnchorShift). */
        struct ViewAnchorDepth
        {
            float convergence_distance = 0.0f; /* 0: none */
            float eye_separation       = 0.0f;
        };

        /* Parallax when the camera is built by many calls on one matrix (OpenGL model-view stack). The call that begins the camera
         * (DrawInstance::view_anchor_call_index: the last glLoadIdentity or glLoadMatrix) loads the eye shift on top of what it loads.
         * In camera space (looking down -z) the shift is x + h + (h / d) * z for the left eye, with h half the eye separation and d the
         * convergence distance; the right eye reverses the sign of h. Distance 0 applies only the translation.
         */
        struct ViewAnchorShift
        {
            float convergence_distance        = 0.0f;  /* where the eyes converge when the scene gives no distance; in the units of the camera of the application; 0 means none */
            bool  is_enabled                  = false; /* whether the recipe has the section                                                                                    */
            /* Whether an affected draw whose camera no call begins is played as it is. Otherwise it is refused. */
            bool  leaves_draws_without_anchor = false;
        };

        /* A draw is affected unless `unaffected` names it. A draw key beats a pass key. The same kind of key in both `affected` and
         * `unaffected` is refused. A draw named by `skipped`, or in a skipped pass, is not played in either eye; its state calls are played.
         */
        /* For an application that never closes by itself: after its last scene it goes on showing almost empty frames. It has finished when all its frames have had
         * n_draws_max draws or fewer for for_n_seconds. The frames before the first one with more draws do not count, because a loading screen looks the same.
         */
        struct FinishCondition
        {
            uint32_t for_n_seconds = 0; /* 0: the application closes by itself */
            uint32_t n_draws_max   = 0;
        };

        /* How a converter keeps time for applications that tie things to time. The mode says what it does when no screen keeps time; the
         * ceiling, for an application that breaks above some rate, holds in every case. The same for every API.
         */
        struct FramePacing
        {
            float           frames_per_second     = 60.0f; /* for HOLD_TO_RATE           */
            float           max_frames_per_second = 0.0f;  /* the ceiling; 0: there is none */
            FramePacingMode mode                  = FramePacingMode::HOLD_TO_RATE;
        };

        struct Recipe
        {
            DrawSelector                  affected;
            /* Serves single-pixel reads from one picture read once (see PictureReadbackCache). Off unless the recipe asks. */
            bool                          caches_pixel_reads      = false;
            CarriedTexturePolicy          carried_texture_policy  = CarriedTexturePolicy::FAIL;
            Comfort                       comfort;                         /* set by the recipe author; see Comfort      */
            std::vector<DrawConvergence>  convergence_vec;                 /* from "baked"; see DrawConvergence          */
            std::vector<DrawRule>         draw_rule_vec;                   /* from "baked"; see DrawRule                 */
            std::vector<uint64_t>         eye_space_draw_key_vec;          /* from "baked": vertices in eye space (see Comfort::uses_automatic_layers) */
            std::vector<std::string>      dependency_vec;                  /* names of files (DLLs) that the program needs and that do not come with it; what starts it has to find them */
            Utils::Files::FilePatch       executable_patch;                /* a change that the program needs before it is started; no edits: none */
            FinishCondition               finish_condition;                /* see FinishCondition */
            std::vector<FixedDepthDraw>   fixed_depth_draw_vec;            /* set by the recipe author; see FixedDepthDraw */
            std::vector<uint64_t>         flat_layer_draw_key_vec;         /* from "baked": draws in the space of the picture, never over a 3D scene: left as made */
            FramePacing                   frame_pacing;                    /* what to do when no screen keeps time; see FramePacing */
            bool                          is_baked                = false; /* whether the file has a list of draw rules, even an empty one */
            std::vector<uint64_t>         known_shape_key_vec;             /* if empty, no frame is unknown              */
            std::vector<uint64_t>         covering_draw_key_vec;      /* from "baked"; keys (signature and size) of draws that cover the whole view: not moved sideways */
            std::vector<uint64_t>         known_signature_key_vec;         /* from "baked"; if empty, no draw is unknown */
            uint32_t                      key_scheme_version      = 0;
            std::vector<uint64_t>         overlay_draw_key_vec;            /* from "baked": draws in the space of the picture over a 3D scene: left as made and pushed */
            std::vector<PerEyeTexture>    per_eye_texture_vec;             /* from "baked"; see PerEyeTexture             */
            PictureResolution             picture_resolution;              /* see PictureResolution; without it a converter that needs it makes nothing larger */
            DrawSelector                  pushed;                          /* draws that are pushed toward the viewer by comfort.overlay_parallax, whatever else they are */
            /* Makes the blocks that an OpenGL application gives between glBegin and glEnd by recording their calls and making them again for each eye, in place of compiling each into a
             * display list that the driver calls (see GLBlockRecorder). Faster for an application that gives thousands of blocks a frame. Off unless the recipe asks. */
            bool                          records_immediate_mode_blocks = false;
            /* Draws the right eye of an OpenGL application once for a run of its calls, after the left eye has been drawn for each block, in place of drawing both eyes for each block (see GLRunRecorder). It changes
             * which framebuffer is bound far less often, which is most of what a program with thousands of blocks a frame costs. Needs records_immediate_mode_blocks. Off unless the recipe asks. */
            bool                          renders_left_then_right_eye = false;
            LiveAnalysisKind              live_analysis_kind = LiveAnalysisKind::CALLS;
            std::vector<MatrixRule>       rule_vec;
            std::vector<SceneConvergence> scene_convergence_vec;
            ScreenParallaxSettings        screen_parallax;                 /* see ScreenParallaxSettings; not enabled unless the recipe has it */
            std::vector<SceneSeparation>  scene_separation_vec;            /* from "baked"; see SceneSeparation           */
            ShaderEditSet                 shader_edit_set;                 /* see ShaderEditSet; not enabled unless the recipe has it */
            std::vector<uint64_t>         side_reaching_draw_key_vec;      /* from "baked": flat draws that span from the left edge to the right edge: a push widens their viewport */
            DrawSelector                  skipped;                         /* draws which are not played                 */
            std::string                   target_description;              /* of the application; for people             */
            std::string                   target_name;
            DrawSelector                  unaffected;
            UnknownFramePolicy            unknown_frame_policy    = UnknownFramePolicy::MONO;
            uint32_t                      version                 = 0;
            ViewAnchorShift               view_anchor_shift;               /* see ViewAnchorShift; not enabled unless the recipe has it */
        };
    }
}

#endif /* RECIPE_TYPES_H */
