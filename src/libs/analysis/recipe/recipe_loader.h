/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Loads a recipe from JSON text or a file. It performs every check that does not need the application: names, numbers and keys must be
 * valid, and unknown fields are rejected. The format is described in docs/recipes.html.
 */
#ifndef RECIPE_RECIPE_LOADER_H
#define RECIPE_RECIPE_LOADER_H

#include "analysis/recipe/types.h"
#include <map>
#include <string>
#include "utils/json/json_reader.h"
#include <vector>

namespace Analysis
{
    namespace Recipe
    {
        class RecipeLoader
        {
        public:
            /* Returns one line for each list of pass keys or of draws in a pass. A replay knows which pass a draw is in. A converter that plays
             * the application while it runs does not, so it ignores these lists. A baked recipe has none to report: its draw rules say by the
             * signature of a draw what the lists say by pass, and the converter reads those.
             */
            static std::vector<std::string> describe_pass_selectors_live_ignores(const Recipe& in_recipe);

            /* Returns false, with the reason in the error, if the recipe cannot be read. */
            static bool load(const std::string& in_filename,
                             Recipe*            out_recipe_ptr,
                             std::string*       out_error_ptr);

            static bool parse(const std::string& in_text,
                              Recipe*            out_recipe_ptr,
                              std::string*       out_error_ptr);

        private:
            /* A function that a rule can be about. */
            struct CallDescriptor
            {
                RuleApi                     api;
                APIInterceptor::APIFunction function;
                uint32_t                    matrix_argument_index;
                const char*                 name;
                uint32_t                    state_argument_index;
            };

            typedef std::vector<std::pair<uint64_t, float> >        KeyDistanceVector;
            typedef std::vector<std::pair<const char*, uint32_t*> > KeyNumberVector;   /* the numbers that an object must have, and where each goes */

            static bool                  check_keys              (const Utils::Json::JsonValue&   in_object,
                                                                  const std::vector<std::string>& in_allowed_key_vec,
                                                                  const std::string&              in_path,
                                                                  std::string*                    out_error_ptr);
            static bool                  check_note              (const Utils::Json::JsonValue&   in_object,
                                                                  const std::string&              in_path,
                                                                  std::string*                    out_error_ptr);
            static const CallDescriptor* find_call_descriptor_ptr(const std::string&              in_name);

            /* True if both lists contain the same key, or the same draw in the same pass. */
            static bool has_common_key      (const std::vector<uint64_t>& in_a,
                                             const std::vector<uint64_t>& in_b);
            static bool has_common_pass_draw(const std::vector<PassDraw>& in_a,
                                             const std::vector<PassDraw>& in_b);

            /* True if an input of the list is in the register. */
            static bool has_resolution_input(const std::vector<ResolutionInput>& in_input_vec,
                                             const ShaderBinding&                in_binding);

            static bool parse_action          (const Utils::Json::JsonValue& in_action,
                                               const std::string&            in_path,
                                               MatrixRule*                   inout_rule_ptr,
                                               std::string*                  out_error_ptr);
            static bool parse_anchor_shift    (const Utils::Json::JsonValue& in_value,
                                               const std::string&            in_path,
                                               ViewAnchorShift*              out_shift_ptr,
                                               std::string*                  out_error_ptr);
            static bool parse_fixed_depth_draws(const Utils::Json::JsonValue& in_value,
                                                const std::string&            in_path,
                                                std::vector<FixedDepthDraw>*  out_draw_vec_ptr,
                                                std::string*                  out_error_ptr);
            static bool parse_pass_draw_array (const Utils::Json::JsonValue& in_array,
                                               const std::string&            in_path,
                                               std::vector<PassDraw>*        out_pass_draw_vec_ptr,
                                               std::string*                  out_error_ptr);
            static bool parse_per_eye_textures(const Utils::Json::JsonValue& in_value,
                                               const std::string&            in_path,
                                               std::vector<PerEyeTexture>*   out_texture_vec_ptr,
                                               std::string*                  out_error_ptr);
            static bool parse_baked           (const Utils::Json::JsonValue& in_baked,
                                               const std::string&            in_path,
                                               Recipe*                       inout_recipe_ptr,
                                               std::string*                  out_error_ptr);

            static bool parse_comfort           (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 Comfort*                      out_comfort_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_draw_rule         (const Utils::Json::JsonValue& in_rule,
                                                 const std::string&            in_path,
                                                 DrawRule*                     out_rule_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_draw_selector     (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 DrawSelector*                 out_selector_ptr,
                                                 std::string*                  out_error_ptr);

            static bool parse_draw_target_exceptions(const Utils::Json::JsonValue&     in_array,
                                                     const std::string&                in_path,
                                                     const EyeDrawMode&                in_shader_draw_mode,
                                                     const ResolutionMode&             in_shader_resolution_mode,
                                                     std::vector<DrawTargetException>* out_exception_vec_ptr,
                                                     std::string*                      out_error_ptr);
            static bool parse_edited_pixel_shader   (const Utils::Json::JsonValue&     in_value,
                                                     const std::string&                in_path,
                                                     EditedPixelShader*                out_shader_ptr,
                                                     std::string*                      out_error_ptr);

            /* Adds the matrix of the shader to the section. The binding of the eye shift must be there already. */
            static bool parse_edited_shader     (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 EditedShader*                 out_shader_ptr,
                                                 ShaderEditSet*                inout_edit_set_ptr,
                                                 std::string*                  out_error_ptr);

            static bool parse_executable_patch  (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 Utils::Files::FilePatch*      out_patch_ptr,
                                                 std::string*                  out_error_ptr);

            /* Reads "drawn" of a pixel shader or of a target. */
            static bool parse_eye_draw_mode     (const Utils::Json::JsonValue& in_object,
                                                 const std::string&            in_path,
                                                 EyeDrawMode*                  out_mode_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_file_edit         (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 Utils::Files::FileEdit*       out_edit_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_dependencies      (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 std::vector<std::string>*     out_dependency_vec_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_finish_condition  (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 FinishCondition*              out_condition_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_flat_depth        (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 FlatDepth*                    out_flat_depth_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_hex_bytes         (const Utils::Json::JsonValue& in_object,
                                                 const std::string&            in_path,
                                                 const std::string&            in_key,
                                                 std::vector<uint8_t>*         out_byte_u8_vec_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_hex_key           (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 uint64_t*                     out_key_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_hex_key_array     (const Utils::Json::JsonValue& in_array,
                                                 const std::string&            in_path,
                                                 std::vector<uint64_t>*        out_key_vec_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_key_distance_array(const Utils::Json::JsonValue& in_array,
                                                 const std::string&            in_path,
                                                 const std::string&            in_key_name,
                                                 const std::string&            in_distance_name,
                                                 KeyDistanceVector*            out_key_distance_vec_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_matrix            (const Utils::Json::JsonValue& in_array,
                                                 const std::string&            in_path,
                                                 std::array<float, 16>*        out_matrix_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_near_parallax_limit(const Utils::Json::JsonValue& in_value,
                                                  const std::string&            in_path,
                                                  const ShaderBinding&          in_eye_shift_binding,
                                                  NearParallaxLimit*            out_limit_ptr,
                                                  std::string*                  out_error_ptr);

            /* Reads a number of an object that is in the range, with its ends. */
            static bool parse_number_in_range   (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 const float&                  in_min_value,
                                                 const float&                  in_max_value,
                                                 float*                        out_value_ptr,
                                                 std::string*                  out_error_ptr);

            /* Reads true or false, if the object has the key. Leaves the value as it is otherwise. */
            static bool parse_optional_bool     (const Utils::Json::JsonValue& in_object,
                                                 const std::string&            in_path,
                                                 const std::string&            in_key,
                                                 bool*                         inout_value_ptr,
                                                 std::string*                  out_error_ptr);

            static bool parse_pixel_shader_shifts(const Utils::Json::JsonValue& in_value,
                                                  const std::string&            in_path,
                                                  std::map<uint64_t, bool>*     out_shift_map_ptr,
                                                  std::string*                  out_error_ptr);

            static bool parse_pixel_shaders(const Utils::Json::JsonValue&   in_array,
                                            const std::string&              in_path,
                                            std::vector<EditedPixelShader>* out_shader_vec_ptr,
                                            std::string*                    out_error_ptr);

            static bool parse_rule              (const Utils::Json::JsonValue& in_rule,
                                                 const std::string&            in_path,
                                                 MatrixRule*                   out_rule_ptr,
                                                 std::string*                  out_error_ptr);

            static bool parse_same_picture_conditions(const Utils::Json::JsonValue&      in_array,
                                                      const std::string&                 in_path,
                                                      std::vector<SamePictureCondition>* out_condition_vec_ptr,
                                                      std::string*                       out_error_ptr);

            static bool parse_scene_overrides   (const Utils::Json::JsonValue& in_array,
                                                 const std::string&            in_path,
                                                 std::vector<SceneComfort>*    out_override_vec_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_screen_parallax   (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 ScreenParallaxSettings*       out_screen_parallax_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_sha256            (const Utils::Json::JsonValue& in_object,
                                                 const std::string&            in_path,
                                                 const std::string&            in_key,
                                                 std::string*                  out_hash_hex_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_shader_binding    (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 const ShaderBindingKind&      in_kind,
                                                 ShaderBinding*                out_binding_ptr,
                                                 std::string*                  out_error_ptr);

            /* Reads the name of a component. */
            static bool parse_shader_component  (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 uint32_t*                     out_component_ptr,
                                                 std::string*                  out_error_ptr);

            static bool parse_shader_components (const Utils::Json::JsonValue& in_array,
                                                 const std::string&            in_path,
                                                 std::vector<uint32_t>*        out_component_vec_ptr,
                                                 std::string*                  out_error_ptr);

            static bool parse_shader_edit       (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 ShaderEdit*                   out_edit_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_shader_edit_set   (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 ShaderEditSet*                out_edit_set_ptr,
                                                 std::string*                  out_error_ptr);

            /* Reads the edits of a vertex or pixel shader. */
            static bool parse_shader_edits      (const Utils::Json::JsonValue& in_array,
                                                 const std::string&            in_path,
                                                 std::vector<ShaderEdit>*      out_edit_vec_ptr,
                                                 std::string*                  out_error_ptr);

            static bool parse_resolution        (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 PictureResolution*            out_resolution_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_resolution_areas  (const Utils::Json::JsonValue& in_array,
                                                 const std::string&            in_path,
                                                 std::vector<PictureArea>*     out_area_vec_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_resolution_inputs (const Utils::Json::JsonValue& in_array,
                                                 const std::string&            in_path,
                                                 const ShaderBindingKind&      in_kind,
                                                 std::vector<ResolutionInput>* out_input_vec_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_resolution_mode   (const Utils::Json::JsonValue& in_object,
                                                 const std::string&            in_path,
                                                 const std::string&            in_key,
                                                 ResolutionMode*               out_mode_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_resolution_textures(const Utils::Json::JsonValue& in_array,
                                                  const std::string&            in_path,
                                                  std::vector<RenderTexture>*   out_texture_vec_ptr,
                                                  std::string*                  out_error_ptr);

            /* Reads a number that the object must have. */
            static bool parse_required_unsigned (const Utils::Json::JsonValue& in_object,
                                                 const std::string&            in_path,
                                                 const std::string&            in_key,
                                                 uint32_t*                     out_value_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_required_unsigneds(const Utils::Json::JsonValue& in_object,
                                                 const std::string&            in_path,
                                                 const KeyNumberVector&        in_key_number_vec,
                                                 std::string*                  out_error_ptr);

            /* Reads a matrix of a vertex shader and adds it to the map. */
            static bool parse_shader_matrix(const Utils::Json::JsonValue&                       in_value,
                                            const std::string&                                  in_path,
                                            const uint64_t&                                     in_shader_hash,
                                            const ShaderBinding&                                in_eye_shift_binding,
                                            Analysis::APIDumpAnalysis::ShaderPositionMatrixMap* inout_matrix_map_ptr,
                                            std::string*                                        out_error_ptr);

            /* Reads a binding and the number of the first of its registers. The path is that of the object that has both. */
            static bool parse_shader_register   (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 const ShaderBindingKind&      in_kind,
                                                 const uint32_t&               in_n_registers,
                                                 ShaderBinding*                out_binding_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_shader_words      (const Utils::Json::JsonValue& in_array,
                                                 const std::string&            in_path,
                                                 std::vector<uint32_t>*        out_word_vec_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_state             (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 const CallDescriptor&         in_call,
                                                 uint32_t*                     out_state_ptr,
                                                 std::string*                  out_error_ptr);

            /* Reads "target_size" of a pixel shader or of a target. Without it, "drawn" decides: what is made once is a step of a simulation, which has its own size. */
            static bool parse_target_size       (const Utils::Json::JsonValue& in_object,
                                                 const std::string&            in_path,
                                                 const EyeDrawMode&            in_draw_mode,
                                                 ResolutionMode*               out_mode_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_unsigned          (const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 uint32_t*                     out_value_ptr,
                                                 std::string*                  out_error_ptr);
            static bool parse_when              (const Utils::Json::JsonValue& in_when,
                                                 const std::string&            in_path,
                                                 const CallDescriptor&         in_call,
                                                 MatrixRule*                   inout_rule_ptr,
                                                 std::string*                  out_error_ptr);
        };
    }
}

#endif /* RECIPE_RECIPE_LOADER_H */
