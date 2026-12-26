/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/recipe/recipe_loader.h"
#include "analysis/api_dump_analysis/draw_measurer.h"
#include "analysis/api_dump_analysis/passes_format.h"
#include "analysis/recipe/draw_eye_decider.h"
#include "analysis/recipe/shader_bytecode_patcher.h"
#include "analysis/recipe/shader_recipe_checker.h"
#include "interception/core/D3D7Utils/constants.h"
#include "interception/hooks/D3D8/types.h"
#include "utils/files/sha256.h"
#include <algorithm>
#include <ctype.h>
#include <float.h>
#include <math.h>
#include <set>
#include <stdint.h>
#include <stdlib.h>
#include <utility>

bool Analysis::Recipe::RecipeLoader::check_keys(const Utils::Json::JsonValue&   in_object,
                                                const std::vector<std::string>& in_allowed_key_vec,
                                                const std::string&              in_path,
                                                std::string*                    out_error_ptr)
{
    const std::string* unknown_key_ptr = in_object.find_unknown_key_ptr(in_allowed_key_vec);

    if (unknown_key_ptr != nullptr)
    {
        *out_error_ptr = ((in_path.empty() ) ? std::string()
                                             : in_path + ": ") + "unknown field \"" + *unknown_key_ptr + "\"";
    }

    return (unknown_key_ptr == nullptr);
}

bool Analysis::Recipe::RecipeLoader::check_note(const Utils::Json::JsonValue& in_object,
                                                const std::string&            in_path,
                                                std::string*                  out_error_ptr)
{
    const auto* const note_ptr = in_object.find_ptr("note");
    const bool        result   = (note_ptr       == nullptr                             ||
                                  note_ptr->type == Utils::Json::JsonValueType::STRING);

    if (result == false)
    {
        *out_error_ptr = in_path +
                         ".note: expected a string";
    }

    return result;
}

std::vector<std::string> Analysis::Recipe::RecipeLoader::describe_pass_selectors_live_ignores(const Recipe& in_recipe)
{
    struct Named
    {
        const DrawSelector* selector_ptr;
        const char*         name;
    };

    const Named              named_array[] =
    {
        {&in_recipe.affected,   "affected"  },
        {&in_recipe.pushed,     "pushed"    },
        {&in_recipe.skipped,    "skipped"   },
        {&in_recipe.unaffected, "unaffected"}
    };
    std::vector<std::string> result;

    if (in_recipe.is_baked)
    {
        goto end;
    }

    for (const auto& named : named_array)
    {
        if (named.selector_ptr->pass_key_vec.empty() == false)
        {
            result.push_back(std::string("\"")                                                                                      +
                             named.name                                                                                             +
                             ".pass_keys\" names "                                                                                  +
                             std::to_string(named.selector_ptr->pass_key_vec.size() )                                               +
                             " passes: a converter that plays the application as it runs does not know passes, and leaves them out");
        }

        if (named.selector_ptr->pass_draw_vec.empty() == false)
        {
            result.push_back(std::string("\"")                                                                                                +
                             named.name                                                                                                       +
                             ".pass_draws\" names "                                                                                           +
                             std::to_string(named.selector_ptr->pass_draw_vec.size() )                                                        +
                             " draws in a pass: a converter that plays the application as it runs does not know passes, and leaves them out");
        }
    }

end:
    return result;
}

const Analysis::Recipe::RecipeLoader::CallDescriptor* Analysis::Recipe::RecipeLoader::find_call_descriptor_ptr(const std::string& in_name)
{
    /* The functions that a rule can apply to, with their API, name and argument positions. Argument 0 is the object that the function is
     * called on.
     */
    static const CallDescriptor CALL_DESCRIPTOR_ARRAY[] =
    {
        {RuleApi::D3D7, APIInterceptor::APIFunction::APIFUNCTION_D3D7_IDIRECT3DDEVICE7_SETTRANSFORM, 2, "IDirect3DDevice7::SetTransform", 1},
        {RuleApi::D3D8, APIInterceptor::APIFunction::APIFUNCTION_D3D8_IDIRECT3DDEVICE8_SETTRANSFORM, 2, "IDirect3DDevice8::SetTransform", 1}
    };

    const CallDescriptor* result_ptr = nullptr;

    for (const auto& descriptor : CALL_DESCRIPTOR_ARRAY)
    {
        if (in_name == descriptor.name)
        {
            result_ptr = &descriptor;
        }
    }

    return result_ptr;
}

bool Analysis::Recipe::RecipeLoader::has_common_key(const std::vector<uint64_t>& in_a,
                                                    const std::vector<uint64_t>& in_b)
{
    bool result = false;

    for (const auto& key : in_a)
    {
        if (std::find(in_b.begin(),
                      in_b.end  (),
                      key)          != in_b.end() )
        {
            result = true;
        }
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::has_common_pass_draw(const std::vector<PassDraw>& in_a,
                                                          const std::vector<PassDraw>& in_b)
{
    bool result = false;

    for (const auto& pass_draw : in_a)
    {
        for (const auto& other : in_b)
        {
            result = (result || (pass_draw.draw_key == other.draw_key &&
                                 pass_draw.pass_key == other.pass_key) );
        }
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::has_resolution_input(const std::vector<ResolutionInput>& in_input_vec,
                                                          const ShaderBinding&                in_binding)
{
    const auto is_in_register_func = [&](const ResolutionInput& in_input)
    {
        return (in_input.binding.index == in_binding.index &&
                in_input.binding.kind  == in_binding.kind);
    };

    return std::any_of(in_input_vec.begin(),
                       in_input_vec.end  (),
                       is_in_register_func);
}

bool Analysis::Recipe::RecipeLoader::load(const std::string& in_filename,
                                          Recipe*            out_recipe_ptr,
                                          std::string*       out_error_ptr)
{
    bool        result = false;
    std::string text;

    if (Utils::Json::JsonReader::read_file(in_filename,
                                           &text) == false)
    {
        *out_error_ptr = "Cannot open " + in_filename;

        goto end;
    }

    result = parse(text,
                   out_recipe_ptr,
                   out_error_ptr);

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse(const std::string& in_text,
                                           Recipe*            out_recipe_ptr,
                                           std::string*       out_error_ptr)
{
    constexpr uint32_t SUPPORTED_RECIPE_VERSION = 0;

    std::string            json_error;
    Utils::Json::JsonValue root;
    bool                   result     = false;

    *out_recipe_ptr = Recipe();

    const std::string text = Utils::Json::JsonReader::strip_byte_order_mark(in_text);

    if (Utils::Json::JsonReader::parse(text,
                                       &root,
                                       &json_error) == false)
    {
        *out_error_ptr = "Not valid JSON: " + json_error;

        goto end;
    }

    if (root.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = "The recipe must be a JSON object";

        goto end;
    }

    if (check_keys(root,
                   {"affected", "baked", "cache_pixel_reads", "comfort", "dependencies", "executable_patch", "finished_when", "fixed_depth_draws", "frame_pacing", "key_scheme_version", "known_shape_keys", "live_analysis", "on_carried_texture", "on_unknown_frame", "pushed", "recipe_version", "record_immediate_mode_blocks", "render_left_then_right_eye", "resolution", "rules", "screen_parallax", "shader_edits", "skipped", "target", "unaffected", "view_anchor_shift"},
                   "",
                   out_error_ptr) == false)
    {
        goto end;
    }

    {
        const auto* affected_ptr                     = root.find_ptr("affected");
        const auto* baked_ptr                        = root.find_ptr("baked");
        const auto* cache_pixel_reads_ptr            = root.find_ptr("cache_pixel_reads");
        const auto* comfort_ptr                      = root.find_ptr("comfort");
        const auto* dependencies_ptr                 = root.find_ptr("dependencies");
        const auto* executable_patch_ptr             = root.find_ptr("executable_patch");
        const auto* finished_when_ptr                = root.find_ptr("finished_when");
        const auto* fixed_depth_draws_ptr            = root.find_ptr("fixed_depth_draws");
        const auto* frame_pacing_ptr                 = root.find_ptr("frame_pacing");
        const auto* key_scheme_version_ptr           = root.find_ptr("key_scheme_version");
        const auto* known_shape_keys_ptr             = root.find_ptr("known_shape_keys");
        const auto* live_analysis_ptr                = root.find_ptr("live_analysis");
        const auto* on_carried_texture_ptr           = root.find_ptr("on_carried_texture");
        const auto* on_unknown_frame_ptr             = root.find_ptr("on_unknown_frame");
        const auto* pushed_ptr                       = root.find_ptr("pushed");
        const auto* recipe_version_ptr               = root.find_ptr("recipe_version");
        const auto* record_immediate_mode_blocks_ptr = root.find_ptr("record_immediate_mode_blocks");
        const auto* render_left_then_right_eye_ptr   = root.find_ptr("render_left_then_right_eye");
        const auto* resolution_ptr                   = root.find_ptr("resolution");
        const auto* rule_array_ptr                   = root.find_ptr("rules");
        const auto* screen_parallax_ptr              = root.find_ptr("screen_parallax");
        const auto* shader_edits_ptr                 = root.find_ptr("shader_edits");
        const auto* skipped_ptr                      = root.find_ptr("skipped");
        const auto* target_ptr                       = root.find_ptr("target");
        const auto* unaffected_ptr                   = root.find_ptr("unaffected");
        const auto* view_anchor_shift_ptr            = root.find_ptr("view_anchor_shift");

        if (recipe_version_ptr == nullptr)
        {
            *out_error_ptr = "recipe_version is missing";

            goto end;
        }

        if (parse_unsigned(*recipe_version_ptr,
                           "recipe_version",
                          &out_recipe_ptr->version,
                           out_error_ptr) == false)
        {
            goto end;
        }

        if (out_recipe_ptr->version != SUPPORTED_RECIPE_VERSION)
        {
            *out_error_ptr = "recipe_version: this version reads recipes of version " +
                             std::to_string(SUPPORTED_RECIPE_VERSION)                 +
                             ", not "                                                 +
                             std::to_string(out_recipe_ptr->version);

            goto end;
        }

        if (key_scheme_version_ptr == nullptr)
        {
            *out_error_ptr = "key_scheme_version is missing";

            goto end;
        }

        if (parse_unsigned(*key_scheme_version_ptr,
                           "key_scheme_version",
                          &out_recipe_ptr->key_scheme_version,
                           out_error_ptr) == false)
        {
            goto end;
        }

        if (out_recipe_ptr->key_scheme_version != Analysis::APIDumpAnalysis::PassesFormat::KEY_SCHEME_VERSION)
        {
            *out_error_ptr = "key_scheme_version: the keys of version "                                  +
                             std::to_string(out_recipe_ptr->key_scheme_version)                          +
                             " are not the keys of this build (version "                                 +
                             std::to_string(Analysis::APIDumpAnalysis::PassesFormat::KEY_SCHEME_VERSION) +
                             ")";

            goto end;
        }

        if (target_ptr != nullptr)
        {
            if (target_ptr->type != Utils::Json::JsonValueType::OBJECT)
            {
                *out_error_ptr = "target: expected an object";

                goto end;
            }

            if (check_keys(*target_ptr,
                           {"description", "name"},
                           "target",
                           out_error_ptr) == false)
            {
                goto end;
            }

            if (target_ptr->at("description").type != Utils::Json::JsonValueType::NULL_VALUE)
            {
                if (target_ptr->at("description").type != Utils::Json::JsonValueType::STRING)
                {
                    *out_error_ptr = "target.description: expected a string";

                    goto end;
                }

                out_recipe_ptr->target_description = target_ptr->at("description").string_value;
            }

            if (target_ptr->at("name").type != Utils::Json::JsonValueType::NULL_VALUE)
            {
                if (target_ptr->at("name").type != Utils::Json::JsonValueType::STRING)
                {
                    *out_error_ptr = "target.name: expected a string";

                    goto end;
                }

                out_recipe_ptr->target_name = target_ptr->at("name").string_value;
            }
        }

        if (known_shape_keys_ptr != nullptr)
        {
            if (parse_hex_key_array(*known_shape_keys_ptr,
                                    "known_shape_keys",
                                   &out_recipe_ptr->known_shape_key_vec,
                                    out_error_ptr) == false)
            {
                goto end;
            }

            /* A recipe without a known_shape_keys field means that every frame is known. An empty list would mean that no frame is known, so it
             * is refused.
             */
            if (out_recipe_ptr->known_shape_key_vec.empty() )
            {
                *out_error_ptr = "known_shape_keys: the list is empty, so no frame would be known; leave the field out to know every frame";

                goto end;
            }
        }

        if (affected_ptr != nullptr)
        {
            if (parse_draw_selector(*affected_ptr,
                                    "affected",
                                   &out_recipe_ptr->affected,
                                    out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (pushed_ptr != nullptr)
        {
            if (parse_draw_selector(*pushed_ptr,
                                    "pushed",
                                   &out_recipe_ptr->pushed,
                                    out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (skipped_ptr != nullptr)
        {
            if (parse_draw_selector(*skipped_ptr,
                                    "skipped",
                                   &out_recipe_ptr->skipped,
                                    out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (unaffected_ptr != nullptr)
        {
            if (parse_draw_selector(*unaffected_ptr,
                                    "unaffected",
                                   &out_recipe_ptr->unaffected,
                                    out_error_ptr) == false)
            {
                goto end;
            }
        }

        /* Only `pushed` may name draws by cover key, because only the push uses the size of a draw. The replay and the converter that plays the
         * application while it runs both know that size.
         */
        {
            struct Named
            {
                const DrawSelector* selector_ptr;
                const char*         name_ptr;
            };

            const Named selector_array[] =
            {
                {&out_recipe_ptr->affected,   "affected"  },
                {&out_recipe_ptr->skipped,    "skipped"   },
                {&out_recipe_ptr->unaffected, "unaffected"}
            };

            for (const auto& named : selector_array)
            {
                if (named.selector_ptr->cover_key_vec.empty() == false)
                {
                    *out_error_ptr = std::string(named.name_ptr) + ".cover_keys: only \"pushed\" can name draws by their size";

                    goto end;
                }

                if (named.selector_ptr->part_cover_key_vec.empty() == false)
                {
                    *out_error_ptr = std::string(named.name_ptr) + ".part_cover_keys: only \"pushed\" can name draws by their size";

                    goto end;
                }
            }
        }

        if (comfort_ptr != nullptr)
        {
            if (parse_comfort(*comfort_ptr,
                              "comfort",
                             &out_recipe_ptr->comfort,
                              out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (fixed_depth_draws_ptr != nullptr)
        {
            if (parse_fixed_depth_draws(*fixed_depth_draws_ptr,
                                        "fixed_depth_draws",
                                       &out_recipe_ptr->fixed_depth_draw_vec,
                                        out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (shader_edits_ptr != nullptr)
        {
            if (parse_shader_edit_set(*shader_edits_ptr,
                                      "shader_edits",
                                     &out_recipe_ptr->shader_edit_set,
                                      out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (resolution_ptr != nullptr)
        {
            if (parse_resolution(*resolution_ptr,
                                 "resolution",
                                &out_recipe_ptr->picture_resolution,
                                 out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (screen_parallax_ptr != nullptr)
        {
            if (parse_screen_parallax(*screen_parallax_ptr,
                                      "screen_parallax",
                                     &out_recipe_ptr->screen_parallax,
                                      out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (view_anchor_shift_ptr != nullptr)
        {
            if (parse_anchor_shift(*view_anchor_shift_ptr,
                                        "view_anchor_shift",
                                       &out_recipe_ptr->view_anchor_shift,
                                        out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (baked_ptr != nullptr)
        {
            if (parse_baked(*baked_ptr,
                            "baked",
                            out_recipe_ptr,
                            out_error_ptr) == false)
            {
                goto end;
            }
        }

        const bool has_common_draw_key      = has_common_key      (out_recipe_ptr->affected.draw_key_vec,
                                                                   out_recipe_ptr->unaffected.draw_key_vec);
        const bool has_common_pass_draw_key = has_common_pass_draw(out_recipe_ptr->affected.pass_draw_vec,
                                                                   out_recipe_ptr->unaffected.pass_draw_vec);
        const bool has_common_pass_key      = has_common_key      (out_recipe_ptr->affected.pass_key_vec,
                                                                   out_recipe_ptr->unaffected.pass_key_vec);

        if (has_common_draw_key      ||
            has_common_pass_draw_key ||
            has_common_pass_key)
        {
            *out_error_ptr = "affected and unaffected: a key is in both";

            goto end;
        }

        if (dependencies_ptr != nullptr)
        {
            if (parse_dependencies(*dependencies_ptr,
                                   "dependencies",
                                  &out_recipe_ptr->dependency_vec,
                                   out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (executable_patch_ptr != nullptr)
        {
            if (parse_executable_patch(*executable_patch_ptr,
                                       "executable_patch",
                                      &out_recipe_ptr->executable_patch,
                                       out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (finished_when_ptr != nullptr)
        {
            if (parse_finish_condition(*finished_when_ptr,
                                       "finished_when",
                                      &out_recipe_ptr->finish_condition,
                                       out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (frame_pacing_ptr != nullptr)
        {
            if (check_keys(*frame_pacing_ptr,
                           {"frames_per_second", "max_frames_per_second", "mode"},
                           "frame_pacing",
                           out_error_ptr) == false)
            {
                goto end;
            }

            const auto* max_rate_ptr = frame_pacing_ptr->find_ptr("max_frames_per_second");
            const auto* mode_ptr     = frame_pacing_ptr->find_ptr("mode");
            const auto* rate_ptr     = frame_pacing_ptr->find_ptr("frames_per_second");

            if (mode_ptr != nullptr)
            {
                if (mode_ptr->type         == Utils::Json::JsonValueType::STRING &&
                    mode_ptr->string_value == "hold_to_rate")
                {
                    out_recipe_ptr->frame_pacing.mode = FramePacingMode::HOLD_TO_RATE;
                }
                else
                if (mode_ptr->type         == Utils::Json::JsonValueType::STRING &&
                    mode_ptr->string_value == "screen_only")
                {
                    out_recipe_ptr->frame_pacing.mode = FramePacingMode::SCREEN_ONLY;
                }
                else
                {
                    *out_error_ptr = "frame_pacing.mode: expected \"hold_to_rate\" or \"screen_only\"";

                    goto end;
                }
            }

            if (rate_ptr != nullptr)
            {
                const bool is_finite = (::isfinite(rate_ptr->number_value) != 0);

                if (rate_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
                    is_finite              == false                              ||
                    rate_ptr->number_value <  1.0                                ||
                    rate_ptr->number_value >  1000.0)
                {
                    *out_error_ptr = "frame_pacing.frames_per_second: expected a number from 1 to 1000";

                    goto end;
                }

                out_recipe_ptr->frame_pacing.frames_per_second = static_cast<float>(rate_ptr->number_value);
            }

            if (max_rate_ptr != nullptr)
            {
                const bool is_finite = (::isfinite(max_rate_ptr->number_value) != 0);

                if (max_rate_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
                    is_finite                  == false                              ||
                    max_rate_ptr->number_value <  1.0                                ||
                    max_rate_ptr->number_value >  1000.0)
                {
                    *out_error_ptr = "frame_pacing.max_frames_per_second: expected a number from 1 to 1000";

                    goto end;
                }

                out_recipe_ptr->frame_pacing.max_frames_per_second = static_cast<float>(max_rate_ptr->number_value);
            }
        }

        if (cache_pixel_reads_ptr != nullptr)
        {
            if (cache_pixel_reads_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = "cache_pixel_reads: expected true or false";

                goto end;
            }

            out_recipe_ptr->caches_pixel_reads = cache_pixel_reads_ptr->bool_value;
        }

        if (record_immediate_mode_blocks_ptr != nullptr)
        {
            if (record_immediate_mode_blocks_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = "record_immediate_mode_blocks: expected true or false";

                goto end;
            }

            out_recipe_ptr->records_immediate_mode_blocks = record_immediate_mode_blocks_ptr->bool_value;
        }

        if (render_left_then_right_eye_ptr != nullptr)
        {
            if (render_left_then_right_eye_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = "render_left_then_right_eye: expected true or false";

                goto end;
            }

            out_recipe_ptr->renders_left_then_right_eye = render_left_then_right_eye_ptr->bool_value;
        }

        if (live_analysis_ptr != nullptr)
        {
            /* The text of a value that is not a string is empty. */
            if (live_analysis_ptr->string_value == "calls")
            {
                out_recipe_ptr->live_analysis_kind = LiveAnalysisKind::CALLS;
            }
            else
            if (live_analysis_ptr->string_value == "shaders")
            {
                out_recipe_ptr->live_analysis_kind = LiveAnalysisKind::SHADERS;
            }
            else
            {
                *out_error_ptr = "live_analysis: expected \"calls\" or \"shaders\"";

                goto end;
            }
        }

        if (on_carried_texture_ptr != nullptr)
        {
            /* The text of a value that is not a string is empty. */
            if (on_carried_texture_ptr->string_value == "fail")
            {
                out_recipe_ptr->carried_texture_policy = CarriedTexturePolicy::FAIL;
            }
            else
            if (on_carried_texture_ptr->string_value == "mono")
            {
                out_recipe_ptr->carried_texture_policy = CarriedTexturePolicy::MONO;
            }
            else
            {
                *out_error_ptr = "on_carried_texture: expected \"fail\" or \"mono\"";

                goto end;
            }
        }

        if (on_unknown_frame_ptr != nullptr)
        {
            if (on_unknown_frame_ptr->type != Utils::Json::JsonValueType::STRING)
            {
                *out_error_ptr = "on_unknown_frame: expected \"mono\", \"skip\" or \"fail\"";

                goto end;
            }

            if (on_unknown_frame_ptr->string_value == "fail")
            {
                out_recipe_ptr->unknown_frame_policy = UnknownFramePolicy::FAIL;
            }
            else
            if (on_unknown_frame_ptr->string_value == "mono")
            {
                out_recipe_ptr->unknown_frame_policy = UnknownFramePolicy::MONO;
            }
            else
            if (on_unknown_frame_ptr->string_value == "skip")
            {
                out_recipe_ptr->unknown_frame_policy = UnknownFramePolicy::SKIP;
            }
            else
            {
                *out_error_ptr = "on_unknown_frame: expected \"mono\", \"skip\" or \"fail\", not \"" +
                                 on_unknown_frame_ptr->string_value                                  +
                                 "\"";

                goto end;
            }
        }

        if (rule_array_ptr == nullptr)
        {
            *out_error_ptr = "rules is missing";

            goto end;
        }

        if (rule_array_ptr->type != Utils::Json::JsonValueType::ARRAY)
        {
            *out_error_ptr = "rules: expected an array";

            goto end;
        }

        for (size_t n_rule = 0;
                    n_rule < rule_array_ptr->item_vec.size();
                  ++n_rule)
        {
            const std::string rule_path = "rules[" + std::to_string(n_rule) + "]";
            MatrixRule        rule;

            if (parse_rule(rule_array_ptr->item_vec.at(n_rule),
                           rule_path,
                          &rule,
                           out_error_ptr) == false)
            {
                goto end;
            }

            for (const auto& other_rule : out_recipe_ptr->rule_vec)
            {
                if (rule.name.empty() == false &&
                    rule.name         == other_rule.name)
                {
                    *out_error_ptr = "rules["                    +
                                     std::to_string(n_rule)      +
                                     "].name: \""                +
                                     rule.name                   +
                                     "\" is used by another rule";

                    goto end;
                }
            }

            out_recipe_ptr->rule_vec.push_back(rule);
        }

        if (out_recipe_ptr->live_analysis_kind         == LiveAnalysisKind::SHADERS &&
            out_recipe_ptr->shader_edit_set.is_enabled == false)
        {
            *out_error_ptr = "live_analysis: \"shaders\" needs the shader_edits section, which says what the shaders do";

            goto end;
        }

        if (out_recipe_ptr->shader_edit_set.pixel_shader_vec.empty() == false)
        {
            if (ShaderRecipeChecker::check_draws(*out_recipe_ptr,
                                                 out_error_ptr) == false)
            {
                goto end;
            }
        }

        if (out_recipe_ptr->carried_texture_policy      == CarriedTexturePolicy::MONO &&
            out_recipe_ptr->per_eye_texture_vec.empty() == false)
        {
            *out_error_ptr = "on_carried_texture: \"mono\" plays the frames that would need them as they are, so baked.per_eye_textures must be empty; bake the recipe again";

            goto end;
        }
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_action(const Utils::Json::JsonValue& in_action,
                                                  const std::string&            in_path,
                                                  MatrixRule*                   inout_rule_ptr,
                                                  std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_action.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path + ": expected an object";

        goto end;
    }

    if (check_keys(in_action,
                   {"axis", "left", "order", "right", "type"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    {
        const auto* order_ptr = in_action.find_ptr("order");
        const auto* type_ptr  = in_action.find_ptr("type");

        if (type_ptr == nullptr)
        {
            *out_error_ptr = in_path + ".type is missing";

            goto end;
        }

        if (type_ptr->type          != Utils::Json::JsonValueType::STRING ||
            (type_ptr->string_value != "eye_convergence"                  &&
             type_ptr->string_value != "eye_offset"                       &&
             type_ptr->string_value != "multiply"                         &&
             type_ptr->string_value != "replace"))
        {
            *out_error_ptr = in_path + ".type: expected \"eye_convergence\", \"eye_offset\", \"multiply\" or \"replace\"";

            goto end;
        }

        inout_rule_ptr->action_kind = (type_ptr->string_value == "eye_convergence") ? ActionKind::EYE_CONVERGENCE
                                    : (type_ptr->string_value == "eye_offset")      ? ActionKind::EYE_OFFSET
                                    : (type_ptr->string_value == "multiply")        ? ActionKind::MULTIPLY
                                                                                    : ActionKind::REPLACE;

        if (inout_rule_ptr->action_kind != ActionKind::EYE_OFFSET)
        {
            const auto* stray_axis_ptr = in_action.find_ptr("axis");

            if (stray_axis_ptr != nullptr)
            {
                *out_error_ptr = in_path + ".axis: only eye_offset has an axis";

                goto end;
            }
        }

        if (inout_rule_ptr->action_kind == ActionKind::EYE_CONVERGENCE)
        {
            const auto* left_ptr  = in_action.find_ptr("left");
            const auto* right_ptr = in_action.find_ptr("right");

            if (order_ptr != nullptr ||
                left_ptr  != nullptr ||
                right_ptr != nullptr)
            {
                *out_error_ptr = in_path + ": eye_convergence takes no order or matrices (order, left, right)";

                goto end;
            }

            result = true;

            goto end;
        }

        if (inout_rule_ptr->action_kind != ActionKind::REPLACE)
        {
            if (order_ptr == nullptr)
            {
                *out_error_ptr = in_path + ".order is missing (it needs \"post\" or \"pre\")";

                goto end;
            }

            if (order_ptr->type          != Utils::Json::JsonValueType::STRING ||
                (order_ptr->string_value != "post"                             &&
                 order_ptr->string_value != "pre"))
            {
                *out_error_ptr = in_path + ".order: expected \"post\" or \"pre\"";

                goto end;
            }

            inout_rule_ptr->multiply_order = (order_ptr->string_value == "post") ? MultiplyOrder::POST
                                                                                 : MultiplyOrder::PRE;
        }
        else
        if (order_ptr != nullptr)
        {
            *out_error_ptr = in_path + ".order: replace has no order";

            goto end;
        }

        if (inout_rule_ptr->action_kind == ActionKind::EYE_OFFSET)
        {
            const auto* axis_ptr = in_action.find_ptr("axis");

            if (axis_ptr == nullptr)
            {
                *out_error_ptr = in_path + ".axis is missing (eye_offset needs \"x\", \"y\" or \"z\")";

                goto end;
            }

            if (axis_ptr->type          != Utils::Json::JsonValueType::STRING ||
                (axis_ptr->string_value != "x"                                &&
                 axis_ptr->string_value != "y"                                &&
                 axis_ptr->string_value != "z"))
            {
                *out_error_ptr = in_path + ".axis: expected \"x\", \"y\" or \"z\"";

                goto end;
            }

            inout_rule_ptr->offset_axis = (axis_ptr->string_value == "x") ? Axis::X
                                        : (axis_ptr->string_value == "y") ? Axis::Y
                                                                          : Axis::Z;

            const auto* left_ptr  = in_action.find_ptr("left");
            const auto* right_ptr = in_action.find_ptr("right");

            if (left_ptr  != nullptr ||
                right_ptr != nullptr)
            {
                *out_error_ptr = in_path + ": eye_offset takes no matrices (left, right)";

                goto end;
            }

            result = true;

            goto end;
        }

        if (in_action.find_ptr("left") == nullptr)
        {
            *out_error_ptr = in_path + ".left is missing";

            goto end;
        }

        if (in_action.find_ptr("right") == nullptr)
        {
            *out_error_ptr = in_path + ".right is missing";

            goto end;
        }

        if (parse_matrix(in_action.at("left"),
                         in_path + ".left",
                        &inout_rule_ptr->left_matrix_fp32vec16,
                         out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_matrix(in_action.at("right"),
                         in_path + ".right",
                        &inout_rule_ptr->right_matrix_fp32vec16,
                         out_error_ptr) == false)
        {
            goto end;
        }
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_anchor_shift(const Utils::Json::JsonValue& in_value,
                                                        const std::string&            in_path,
                                                        ViewAnchorShift*              out_shift_ptr,
                                                        std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path + ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"convergence_distance", "draws_without_anchor"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    {
        const auto* distance_ptr = in_value.find_ptr("convergence_distance");
        const auto* draws_ptr    = in_value.find_ptr("draws_without_anchor");

        /* The distance is optional. A scene (see SceneConvergence) provides its own, and without either distance the eyes are only moved apart. */
        if (distance_ptr != nullptr)
        {
            bool is_distance_valid = false;

            if (distance_ptr->type == Utils::Json::JsonValueType::NUMBER)
            {
                const bool is_distance_finite = (::isfinite(distance_ptr->number_value) != 0);

                is_distance_valid = (is_distance_finite &&
                                     distance_ptr->number_value > 0.0);
            }

            if (is_distance_valid == false)
            {
                *out_error_ptr = in_path + ".convergence_distance: expected a number above zero (the distance at which the eyes converge, in the units of the camera "
                                           "of the application)";

                goto end;
            }

            out_shift_ptr->convergence_distance = static_cast<float>(distance_ptr->number_value);
        }

        if (draws_ptr != nullptr)
        {
            const bool is_valid = (draws_ptr->type == Utils::Json::JsonValueType::STRING                 &&
                                   (draws_ptr->string_value == "fail" || draws_ptr->string_value == "leave") );

            if (is_valid == false)
            {
                *out_error_ptr = in_path + ".draws_without_anchor: expected \"fail\" (a draw that the recipe affects and that has no camera to move stops the replay, and is told) or \"leave\" (it is played as it is)";

                goto end;
            }

            out_shift_ptr->leaves_draws_without_anchor = (draws_ptr->string_value == "leave");
        }

        out_shift_ptr->is_enabled = true;
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_baked(const Utils::Json::JsonValue& in_baked,
                                                 const std::string&            in_path,
                                                 Recipe*                       inout_recipe_ptr,
                                                 std::string*                  out_error_ptr)
{
    const auto* convergence_ptr              = in_baked.find_ptr("convergence");
    const auto* covering_draws_ptr           = in_baked.find_ptr("covering_draws");
    const auto* eye_space_draws_ptr          = in_baked.find_ptr("eye_space_draws");
    const auto* flat_layer_draws_ptr         = in_baked.find_ptr("flat_layer_draws");
    const auto* known_signatures_ptr         = in_baked.find_ptr("known_signatures");
    const auto* overlay_draws_ptr            = in_baked.find_ptr("overlay_draws");
    const auto* per_eye_textures_ptr         = in_baked.find_ptr("per_eye_textures");
    bool        result                       = false;
    const auto* rule_array_ptr               = in_baked.find_ptr("draw_rules");
    const auto* scene_convergence_ptr        = in_baked.find_ptr("scene_convergence");
    const auto* scene_max_separation_ptr     = in_baked.find_ptr("scene_max_separation");
    const auto* side_reaching_draws_ptr      = in_baked.find_ptr("side_reaching_draws");
    uint32_t    signature_scheme_version     = 0;
    const auto* signature_scheme_version_ptr = in_baked.find_ptr("signature_scheme_version");

    if (in_baked.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path + ": expected an object";

        goto end;
    }

    if (check_keys(in_baked,
                   {"convergence", "covering_draws", "draw_rules", "eye_space_draws", "flat_layer_draws", "known_signatures", "overlay_draws", "per_eye_textures", "scene_convergence", "scene_max_separation", "side_reaching_draws", "signature_scheme_version"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (signature_scheme_version_ptr == nullptr)
    {
        *out_error_ptr = in_path + ".signature_scheme_version is missing";

        goto end;
    }

    if (parse_unsigned(*signature_scheme_version_ptr,
                       in_path + ".signature_scheme_version",
                      &signature_scheme_version,
                       out_error_ptr) == false)
    {
        goto end;
    }

    if (signature_scheme_version != Analysis::APIDumpAnalysis::PassesFormat::SIGNATURE_SCHEME_VERSION)
    {
        *out_error_ptr = in_path                                                                           +
                         ".signature_scheme_version: the signatures of version "                           +
                         std::to_string(signature_scheme_version)                                          +
                         " are not the signatures of this build (version "                                 +
                         std::to_string(Analysis::APIDumpAnalysis::PassesFormat::SIGNATURE_SCHEME_VERSION) +
                         "); bake the recipe again";

        goto end;
    }

    if (rule_array_ptr == nullptr)
    {
        *out_error_ptr = in_path + ".draw_rules is missing";

        goto end;
    }

    if (rule_array_ptr->type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path + ".draw_rules: expected an array";

        goto end;
    }

    for (size_t n_rule = 0;
                n_rule < rule_array_ptr->item_vec.size();
              ++n_rule)
    {
        const std::string rule_path = in_path + ".draw_rules[" + std::to_string(n_rule) + "]";
        DrawRule          rule;

        if (parse_draw_rule(rule_array_ptr->item_vec.at(n_rule),
                            rule_path,
                           &rule,
                            out_error_ptr) == false)
        {
            goto end;
        }

        /* An earlier rule for the same signature that has no condition always applies, so this rule would never be tried. */
        for (const auto& other_rule : inout_recipe_ptr->draw_rule_vec)
        {
            if (other_rule.signature_key           == rule.signature_key &&
                other_rule.view_matrix_vec.empty()                       )
            {
                *out_error_ptr = rule_path                                                                                 +
                                 ": an earlier rule for the same signature has no condition, so this one is never reached";

                goto end;
            }
        }

        inout_recipe_ptr->draw_rule_vec.push_back(rule);
    }

    if (convergence_ptr != nullptr)
    {
        KeyDistanceVector key_distance_vec;

        if (parse_key_distance_array(*convergence_ptr,
                                     in_path + ".convergence",
                                     "signature",
                                     "distance",
                                    &key_distance_vec,
                                     out_error_ptr) == false)
        {
            goto end;
        }

        for (const auto& key_distance : key_distance_vec)
        {
            DrawConvergence convergence;

            convergence.distance      = key_distance.second;
            convergence.signature_key = key_distance.first;

            inout_recipe_ptr->convergence_vec.push_back(convergence);
        }
    }

    if (scene_convergence_ptr != nullptr)
    {
        KeyDistanceVector key_distance_vec;

        if (parse_key_distance_array(*scene_convergence_ptr,
                                     in_path + ".scene_convergence",
                                     "shape",
                                     "distance",
                                    &key_distance_vec,
                                     out_error_ptr) == false)
        {
            goto end;
        }

        for (const auto& key_distance : key_distance_vec)
        {
            SceneConvergence convergence;

            convergence.distance  = key_distance.second;
            convergence.shape_key = key_distance.first;

            inout_recipe_ptr->scene_convergence_vec.push_back(convergence);
        }
    }

    if (scene_max_separation_ptr != nullptr)
    {
        KeyDistanceVector key_distance_vec;

        if (parse_key_distance_array(*scene_max_separation_ptr,
                                     in_path + ".scene_max_separation",
                                     "shape",
                                     "separation",
                                    &key_distance_vec,
                                     out_error_ptr) == false)
        {
            goto end;
        }

        for (const auto& key_distance : key_distance_vec)
        {
            SceneSeparation separation;

            separation.max_separation = key_distance.second;
            separation.shape_key      = key_distance.first;

            inout_recipe_ptr->scene_separation_vec.push_back(separation);
        }
    }

    if (covering_draws_ptr != nullptr)
    {
        if (parse_hex_key_array(*covering_draws_ptr,
                                in_path + ".covering_draws",
                               &inout_recipe_ptr->covering_draw_key_vec,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (eye_space_draws_ptr != nullptr)
    {
        if (parse_hex_key_array(*eye_space_draws_ptr,
                                in_path + ".eye_space_draws",
                               &inout_recipe_ptr->eye_space_draw_key_vec,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (flat_layer_draws_ptr != nullptr)
    {
        if (parse_hex_key_array(*flat_layer_draws_ptr,
                                in_path + ".flat_layer_draws",
                               &inout_recipe_ptr->flat_layer_draw_key_vec,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (overlay_draws_ptr != nullptr)
    {
        if (parse_hex_key_array(*overlay_draws_ptr,
                                in_path + ".overlay_draws",
                               &inout_recipe_ptr->overlay_draw_key_vec,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (side_reaching_draws_ptr != nullptr)
    {
        if (parse_hex_key_array(*side_reaching_draws_ptr,
                                in_path + ".side_reaching_draws",
                               &inout_recipe_ptr->side_reaching_draw_key_vec,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (per_eye_textures_ptr != nullptr)
    {
        if (parse_per_eye_textures(*per_eye_textures_ptr,
                                   in_path + ".per_eye_textures",
                                  &inout_recipe_ptr->per_eye_texture_vec,
                                   out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (known_signatures_ptr != nullptr)
    {
        if (parse_hex_key_array(*known_signatures_ptr,
                                in_path + ".known_signatures",
                               &inout_recipe_ptr->known_signature_key_vec,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    inout_recipe_ptr->is_baked = true;
    result                     = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_comfort(const Utils::Json::JsonValue& in_value,
                                                   const std::string&            in_path,
                                                   Comfort*                      out_comfort_ptr,
                                                   std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path + ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"automatic_layers", "balance_convergence", "camera_attached_depth", "detect_cuts_by_depth", "ease_by_time", "eye_space_cover_keys", "leave_picture_filters_unpushed", "limits_follow_strength", "max_far_parallax", "max_near_parallax", "measure_depth", "near_fraction", "overlay_parallax", "part_parallax", "push_by_default", "push_unaffected", "scene_overrides", "snap_at_cuts"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    {
        const auto* parallax_ptr = in_value.find_ptr("max_near_parallax");

        if (parallax_ptr != nullptr)
        {
            const bool is_finite = (::isfinite(parallax_ptr->number_value) != 0);

            if (parallax_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
                is_finite                  == false                              ||
                parallax_ptr->number_value <= 0.0                                ||
                parallax_ptr->number_value >  1.0)
            {
                *out_error_ptr = in_path + ".max_near_parallax: expected a number above zero, and up to one (a part of the width of the picture)";

                goto end;
            }

            out_comfort_ptr->max_near_parallax = static_cast<float>(parallax_ptr->number_value);
        }

        const auto* automatic_ptr = in_value.find_ptr("automatic_layers");

        if (automatic_ptr != nullptr)
        {
            if (automatic_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = in_path + ".automatic_layers: expected true or false";

                goto end;
            }

            out_comfort_ptr->uses_automatic_layers = automatic_ptr->bool_value;
        }

        const auto* balance_ptr = in_value.find_ptr("balance_convergence");

        if (balance_ptr != nullptr)
        {
            if (balance_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = in_path + ".balance_convergence: expected true or false";

                goto end;
            }

            out_comfort_ptr->balances_convergence = balance_ptr->bool_value;
        }

        const auto* ease_ptr = in_value.find_ptr("ease_by_time");

        if (ease_ptr != nullptr)
        {
            if (ease_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = in_path + ".ease_by_time: expected true or false";

                goto end;
            }

            out_comfort_ptr->eases_by_time = ease_ptr->bool_value;
        }

        const auto* follow_ptr = in_value.find_ptr("limits_follow_strength");

        if (follow_ptr != nullptr)
        {
            const bool is_finite = (::isfinite(follow_ptr->number_value) != 0);

            if (follow_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
                is_finite                == false                              ||
                follow_ptr->number_value <  0.0                                ||
                follow_ptr->number_value >  1.0)
            {
                *out_error_ptr = in_path + ".limits_follow_strength: expected a number from zero to one";

                goto end;
            }

            out_comfort_ptr->limits_follow_strength = static_cast<float>(follow_ptr->number_value);
        }

        const auto* push_default_ptr = in_value.find_ptr("push_by_default");

        if (push_default_ptr != nullptr)
        {
            if (push_default_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = in_path + ".push_by_default: expected true or false";

                goto end;
            }

            out_comfort_ptr->pushes_by_default = push_default_ptr->bool_value;
        }

        const auto* leave_ptr = in_value.find_ptr("leave_picture_filters_unpushed");

        if (leave_ptr != nullptr)
        {
            if (leave_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = in_path + ".leave_picture_filters_unpushed: expected true or false";

                goto end;
            }

            out_comfort_ptr->leaves_picture_filters_unpushed = leave_ptr->bool_value;
        }

        const auto* push_ptr = in_value.find_ptr("push_unaffected");

        if (push_ptr != nullptr)
        {
            if (push_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = in_path + ".push_unaffected: expected true or false";

                goto end;
            }

            out_comfort_ptr->pushes_unaffected = push_ptr->bool_value;
        }

        const auto* snap_ptr = in_value.find_ptr("snap_at_cuts");

        if (snap_ptr != nullptr)
        {
            if (snap_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = in_path + ".snap_at_cuts: expected true or false";

                goto end;
            }

            out_comfort_ptr->snaps_at_cuts = snap_ptr->bool_value;
        }

        const auto* attached_ptr = in_value.find_ptr("camera_attached_depth");

        if (attached_ptr != nullptr)
        {
            const bool is_finite = (::isfinite(attached_ptr->number_value) != 0);

            if (attached_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
                is_finite                  == false                              ||
                attached_ptr->number_value <= 0.0                                ||
                attached_ptr->number_value >= 1.0)
            {
                *out_error_ptr = in_path + ".camera_attached_depth: expected a number above zero and below one (a part of the distance at which the eyes converge)";

                goto end;
            }

            out_comfort_ptr->camera_attached_depth = static_cast<float>(attached_ptr->number_value);
        }

        const auto* detect_ptr = in_value.find_ptr("detect_cuts_by_depth");

        if (detect_ptr != nullptr)
        {
            if (detect_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = in_path + ".detect_cuts_by_depth: expected true or false";

                goto end;
            }

            out_comfort_ptr->detects_cuts_by_depth = detect_ptr->bool_value;
        }

        const auto* eye_space_ptr = in_value.find_ptr("eye_space_cover_keys");

        if (eye_space_ptr != nullptr)
        {
            if (parse_hex_key_array(*eye_space_ptr,
                                    in_path + ".eye_space_cover_keys",
                                   &out_comfort_ptr->eye_space_cover_key_vec,
                                    out_error_ptr) == false)
            {
                goto end;
            }
        }

        const auto* measure_ptr = in_value.find_ptr("measure_depth");

        if (measure_ptr != nullptr)
        {
            if (measure_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = in_path + ".measure_depth: expected true or false";

                goto end;
            }

            out_comfort_ptr->measures_depth = measure_ptr->bool_value;
        }

        const auto* far_ptr = in_value.find_ptr("max_far_parallax");

        if (far_ptr != nullptr)
        {
            const bool is_finite = (::isfinite(far_ptr->number_value) != 0);

            if (far_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
                is_finite             == false                              ||
                far_ptr->number_value <= 0.0                                ||
                far_ptr->number_value >  1.0)
            {
                *out_error_ptr = in_path + ".max_far_parallax: expected a number above zero, and up to one (a part of the width of the picture)";

                goto end;
            }

            out_comfort_ptr->max_far_parallax = static_cast<float>(far_ptr->number_value);
        }

        const auto* overrides_ptr = in_value.find_ptr("scene_overrides");

        if (overrides_ptr != nullptr)
        {
            if (parse_scene_overrides(*overrides_ptr,
                                      in_path + ".scene_overrides",
                                      &out_comfort_ptr->scene_override_vec,
                                      out_error_ptr) == false)
            {
                goto end;
            }
        }

        const auto* fraction_ptr = in_value.find_ptr("near_fraction");

        if (fraction_ptr != nullptr)
        {
            const bool is_finite = (::isfinite(fraction_ptr->number_value) != 0);

            if (fraction_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
                is_finite                  == false                              ||
                fraction_ptr->number_value <= 0.0                                ||
                fraction_ptr->number_value >= 1.0)
            {
                *out_error_ptr = in_path + ".near_fraction: expected a number above zero and below one";

                goto end;
            }

            out_comfort_ptr->near_fraction = static_cast<float>(fraction_ptr->number_value);
        }

        const auto* overlay_ptr = in_value.find_ptr("overlay_parallax");

        if (overlay_ptr != nullptr)
        {
            const bool is_finite = (::isfinite(overlay_ptr->number_value) != 0);

            if (overlay_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
                is_finite                 == false                              ||
                overlay_ptr->number_value <  0.0                                ||
                overlay_ptr->number_value >  0.5)
            {
                *out_error_ptr = in_path + ".overlay_parallax: expected a number from zero (not pushed) to a half (a part of the width of the picture)";

                goto end;
            }

            out_comfort_ptr->overlay_parallax = static_cast<float>(overlay_ptr->number_value);
        }

        const auto* part_ptr = in_value.find_ptr("part_parallax");

        if (part_ptr != nullptr)
        {
            const bool is_finite = (::isfinite(part_ptr->number_value) != 0);

            if (part_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
                is_finite              == false                              ||
                part_ptr->number_value <  0.0                                ||
                part_ptr->number_value >  0.5)
            {
                *out_error_ptr = in_path + ".part_parallax: expected a number from zero (as much as the overlay parallax) to a half (a part of the width of the picture)";

                goto end;
            }

            out_comfort_ptr->part_parallax = static_cast<float>(part_ptr->number_value);
        }

        for (const auto& scene_comfort : out_comfort_ptr->scene_override_vec)
        {
            const bool has_far_limit  = (out_comfort_ptr->max_far_parallax  > 0.0f ||
                                         scene_comfort.max_far_parallax     > 0.0f);
            const bool has_near_limit = (out_comfort_ptr->max_near_parallax > 0.0f ||
                                         scene_comfort.max_near_parallax    > 0.0f);
            const bool is_measured    = (scene_comfort.is_depth_unwritten          ||
                                         scene_comfort.nothing_nearer_than  > 0.0f);

            if (is_measured                     &&
                out_comfort_ptr->measures_depth == false)
            {
                *out_error_ptr = in_path                                                                         +
                                 ((scene_comfort.is_depth_unwritten) ? ".scene_overrides: unwritten_depth"
                                                                     : ".scene_overrides: nothing_nearer_than") +
                                 " needs measure_depth";

                goto end;
            }

            if (scene_comfort.balances_convergence &&
                (has_far_limit  == false           ||
                 has_near_limit == false) )
            {
                *out_error_ptr = in_path +
                                 ".scene_overrides: balance_convergence needs max_far_parallax and max_near_parallax, for the scene or for all of them";

                goto end;
            }
        }

        if (out_comfort_ptr->detects_cuts_by_depth)
        {
            if (out_comfort_ptr->measures_depth == false)
            {
                *out_error_ptr = in_path + ".detect_cuts_by_depth: needs measure_depth";

                goto end;
            }

            if (out_comfort_ptr->snaps_at_cuts)
            {
                *out_error_ptr = in_path + ".detect_cuts_by_depth: cannot be used together with snap_at_cuts";

                goto end;
            }
        }
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_draw_rule(const Utils::Json::JsonValue& in_rule,
                                                     const std::string&            in_path,
                                                     DrawRule*                     out_rule_ptr,
                                                     std::string*                  out_error_ptr)
{
    const auto* class_ptr     = in_rule.find_ptr("class");
    const auto* pushed_ptr    = in_rule.find_ptr("pushed");
    bool        result        = false;
    const auto* signature_ptr = in_rule.find_ptr("signature");
    const auto* when_ptr      = in_rule.find_ptr("when");

    *out_rule_ptr = DrawRule();

    if (in_rule.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path + ": expected an object";

        goto end;
    }

    if (check_keys(in_rule,
                   {"class", "pushed", "signature", "when"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (pushed_ptr != nullptr)
    {
        if (pushed_ptr->type != Utils::Json::JsonValueType::BOOL)
        {
            *out_error_ptr = in_path + ".pushed: expected true or false";

            goto end;
        }

        out_rule_ptr->is_pushed = pushed_ptr->bool_value;
    }

    if (signature_ptr == nullptr)
    {
        *out_error_ptr = in_path + ".signature is missing";

        goto end;
    }

    if (parse_hex_key(*signature_ptr,
                      in_path + ".signature",
                     &out_rule_ptr->signature_key,
                      out_error_ptr) == false)
    {
        goto end;
    }

    if (class_ptr == nullptr)
    {
        *out_error_ptr = in_path + ".class is missing";

        goto end;
    }

    if (class_ptr->type         == Utils::Json::JsonValueType::STRING &&
        class_ptr->string_value == "affected")
    {
        out_rule_ptr->draw_class = DrawClass::AFFECTED;
    }
    else
    if (class_ptr->type         == Utils::Json::JsonValueType::STRING &&
        class_ptr->string_value == "skipped")
    {
        out_rule_ptr->draw_class = DrawClass::SKIPPED;
    }
    else
    if (class_ptr->type         == Utils::Json::JsonValueType::STRING &&
        class_ptr->string_value == "unaffected")
    {
        out_rule_ptr->draw_class = DrawClass::UNAFFECTED;
    }
    else
    {
        *out_error_ptr = in_path + ".class: expected \"affected\", \"skipped\" or \"unaffected\"";

        goto end;
    }

    if (when_ptr != nullptr)
    {
        const auto*       constant_ptr   = when_ptr->find_ptr("constant");
        const auto*       equals_any_ptr = when_ptr->find_ptr("equals_any");
        const std::string when_path      = in_path + ".when";

        if (when_ptr->type != Utils::Json::JsonValueType::OBJECT)
        {
            *out_error_ptr = when_path + ": expected an object";

            goto end;
        }

        if (check_keys(*when_ptr,
                       {"constant", "equals_any"},
                       when_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (constant_ptr               == nullptr                            ||
            constant_ptr->type         != Utils::Json::JsonValueType::STRING ||
            constant_ptr->string_value != "view_matrix")
        {
            *out_error_ptr = when_path + ".constant: expected \"view_matrix\", the only constant a rule can be about";

            goto end;
        }

        if (equals_any_ptr                   == nullptr                           ||
            equals_any_ptr->type             != Utils::Json::JsonValueType::ARRAY ||
            equals_any_ptr->item_vec.empty() )
        {
            *out_error_ptr = when_path + ".equals_any: expected a list of matrices, one at least";

            goto end;
        }

        for (size_t n_matrix = 0;
                    n_matrix < equals_any_ptr->item_vec.size();
                  ++n_matrix)
        {
            std::array<float, 16> matrix      = {};
            const std::string     matrix_path = when_path + ".equals_any[" + std::to_string(n_matrix) + "]";

            if (parse_matrix(equals_any_ptr->item_vec.at(n_matrix),
                             matrix_path,
                            &matrix,
                             out_error_ptr) == false)
            {
                goto end;
            }

            out_rule_ptr->view_matrix_vec.push_back(matrix);
        }
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_draw_selector(const Utils::Json::JsonValue& in_value,
                                                         const std::string&            in_path,
                                                         DrawSelector*                 out_selector_ptr,
                                                         std::string*                  out_error_ptr)
{
    bool result = false;

    *out_selector_ptr = DrawSelector();

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path + ": expected an object with cover_keys, draw_keys, part_cover_keys, pass_keys and / or pass_draws";

        goto end;
    }

    if (check_keys(in_value,
                   {"cover_keys", "draw_keys", "part_cover_keys", "pass_draws", "pass_keys"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (in_value.find_ptr("pass_draws") != nullptr)
    {
        if (parse_pass_draw_array(in_value.at("pass_draws"),
                                  in_path + ".pass_draws",
                                 &out_selector_ptr->pass_draw_vec,
                                  out_error_ptr) == false)
        {
            goto end;
        }

        if (out_selector_ptr->pass_draw_vec.empty() )
        {
            *out_error_ptr = in_path + ".pass_draws: the list is empty; leave it out";

            goto end;
        }
    }

    {
        struct KeyList
        {
            const char*            name_ptr;
            std::vector<uint64_t>* key_vec_ptr;
        };

        const KeyList key_list_array[] =
        {
            {"cover_keys", &out_selector_ptr->cover_key_vec},
            {"draw_keys", &out_selector_ptr->draw_key_vec},
            {"part_cover_keys", &out_selector_ptr->part_cover_key_vec},
            {"pass_keys", &out_selector_ptr->pass_key_vec}
        };

        for (const auto& list : key_list_array)
        {
            const std::string list_name = list.name_ptr;

            if (in_value.find_ptr(list_name) != nullptr)
            {
                const auto&       key_array = in_value.at(list_name);
                const std::string list_path = in_path + "." + list_name;

                if (parse_hex_key_array(key_array,
                                        list_path,
                                        list.key_vec_ptr,
                                        out_error_ptr) == false)
                {
                    goto end;
                }

                if (list.key_vec_ptr->empty() )
                {
                    *out_error_ptr = list_path + ": the list is empty; leave it out";

                    goto end;
                }
            }
        }
    }

    if (out_selector_ptr->cover_key_vec.empty()      &&
        out_selector_ptr->draw_key_vec.empty ()       &&
        out_selector_ptr->part_cover_key_vec.empty() &&
        out_selector_ptr->pass_draw_vec.empty()      &&
        out_selector_ptr->pass_key_vec.empty () )
    {
        *out_error_ptr = in_path + ": names no draw and no pass";

        goto end;
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_draw_target_exceptions(const Utils::Json::JsonValue&     in_array,
                                                                  const std::string&                in_path,
                                                                  const EyeDrawMode&                in_shader_draw_mode,
                                                                  const ResolutionMode&             in_shader_resolution_mode,
                                                                  std::vector<DrawTargetException>* out_exception_vec_ptr,
                                                                  std::string*                      out_error_ptr)
{
    bool result = false;

    if (in_array.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path +
                         ": expected an array";

        goto end;
    }

    for (size_t n_exception = 0;
                n_exception < in_array.item_vec.size();
              ++n_exception)
    {
        DrawTargetException target_exception;
        const std::string   exception_path  = in_path                     +
                                              "["                         +
                                              std::to_string(n_exception) +
                                              "]";
        const auto&         exception_value = in_array.item_vec.at(n_exception);
        const auto*         shift_ptr       = exception_value.find_ptr("shift");

        if (check_keys(exception_value,
                       {"depth_format", "drawn", "format", "height", "note", "shift", "target_size", "width"},
                       exception_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (check_note(exception_value,
                       exception_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_required_unsigneds(exception_value,
                                     exception_path,
                                     {
                                         {"depth_format", &target_exception.target.depth_format},
                                         {"format",       &target_exception.target.format},
                                         {"height",       &target_exception.target.height},
                                         {"width",        &target_exception.target.width}
                                     },
                                     out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_eye_draw_mode(exception_value,
                                exception_path,
                               &target_exception.draw_mode,
                                out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_target_size(exception_value,
                              exception_path,
                              target_exception.draw_mode,
                             &target_exception.resolution_mode,
                              out_error_ptr) == false)
        {
            goto end;
        }

        if (shift_ptr != nullptr)
        {
            if (shift_ptr->string_value != "never")
            {
                *out_error_ptr = exception_path +
                                 ".shift: expected \"never\"; without it, the entry of the vertex shader decides";

                goto end;
            }

            target_exception.is_shift_suppressed = true;
        }

        if (target_exception.draw_mode           == in_shader_draw_mode       &&
            target_exception.is_shift_suppressed == false                     &&
            target_exception.resolution_mode     == in_shader_resolution_mode)
        {
            *out_error_ptr = exception_path +
                             ": nothing is different from the other draws of the shader";

            goto end;
        }

        for (const auto& other_exception : *out_exception_vec_ptr)
        {
            if (DrawEyeDecider::is_same_target(other_exception.target,
                                               target_exception.target) )
            {
                *out_error_ptr = exception_path +
                                 ": the target is in the list already";

                goto end;
            }
        }

        out_exception_vec_ptr->push_back(target_exception);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_edited_pixel_shader(const Utils::Json::JsonValue& in_value,
                                                               const std::string&            in_path,
                                                               EditedPixelShader*            out_shader_ptr,
                                                               std::string*                  out_error_ptr)
{
    const auto*       edits_ptr       = in_value.find_ptr("edits");
    const std::string edits_path      = in_path +
                                        ".edits";
    const auto*       exceptions_ptr  = in_value.find_ptr("target_exceptions");
    const std::string exceptions_path = in_path +
                                        ".target_exceptions";
    const auto*       fills_ptr       = in_value.find_ptr("fills_target");
    const auto*       flat_depth_ptr  = in_value.find_ptr("flat_depth");
    const std::string flat_depth_path = in_path +
                                        ".flat_depth";
    const auto*       hash_ptr        = in_value.find_ptr("hash");
    const std::string hash_path       = in_path +
                                        ".hash";
    const auto*       inputs_ptr      = in_value.find_ptr("resolution_inputs");
    const std::string inputs_path     = in_path +
                                        ".resolution_inputs";
    bool              is_enlarged     = false;
    bool              result          = false;
    const auto*       same_ptr        = in_value.find_ptr("same_picture_when");
    const std::string same_path       = in_path +
                                        ".same_picture_when";

    *out_shader_ptr = EditedPixelShader();

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path +
                         ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"drawn", "edits", "fills_target", "flat_depth", "hash", "note", "resolution_inputs", "same_picture_when", "target_exceptions", "target_size"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (check_note(in_value,
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (hash_ptr == nullptr)
    {
        *out_error_ptr = hash_path +
                         " is missing";

        goto end;
    }

    if (parse_hex_key(*hash_ptr,
                      hash_path,
                     &out_shader_ptr->code_hash,
                      out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_eye_draw_mode(in_value,
                            in_path,
                           &out_shader_ptr->draw_mode,
                            out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_target_size(in_value,
                          in_path,
                          out_shader_ptr->draw_mode,
                         &out_shader_ptr->resolution_mode,
                          out_error_ptr) == false)
    {
        goto end;
    }

    if (edits_ptr != nullptr)
    {
        if (parse_shader_edits(*edits_ptr,
                               edits_path,
                              &out_shader_ptr->edit_vec,
                               out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (fills_ptr != nullptr)
    {
        if (fills_ptr->type != Utils::Json::JsonValueType::BOOL)
        {
            *out_error_ptr = in_path +
                             ".fills_target: expected true or false";

            goto end;
        }

        out_shader_ptr->is_target_filled = fills_ptr->bool_value;
    }

    if (flat_depth_ptr != nullptr)
    {
        if (out_shader_ptr->edit_vec.empty() )
        {
            *out_error_ptr = flat_depth_path +
                             ": only a shader with edits has it, because they read the shift that comes from the depth";

            goto end;
        }

        if (parse_flat_depth(*flat_depth_ptr,
                             flat_depth_path,
                            &out_shader_ptr->flat_depth,
                             out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (same_ptr != nullptr)
    {
        if (out_shader_ptr->draw_mode != EyeDrawMode::EACH_EYE)
        {
            *out_error_ptr = same_path +
                             ": only a shader whose draws are made for each eye has it";

            goto end;
        }

        if (parse_same_picture_conditions(*same_ptr,
                                          same_path,
                                         &out_shader_ptr->same_picture_condition_vec,
                                          out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (exceptions_ptr != nullptr)
    {
        if (parse_draw_target_exceptions(*exceptions_ptr,
                                         exceptions_path,
                                         out_shader_ptr->draw_mode,
                                         out_shader_ptr->resolution_mode,
                                        &out_shader_ptr->target_exception_vec,
                                         out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (inputs_ptr != nullptr)
    {
        is_enlarged = (out_shader_ptr->resolution_mode == ResolutionMode::FOLLOWS_PICTURE);

        for (const auto& target_exception : out_shader_ptr->target_exception_vec)
        {
            is_enlarged |= (target_exception.resolution_mode == ResolutionMode::FOLLOWS_PICTURE);
        }

        if (is_enlarged == false)
        {
            *out_error_ptr = inputs_path +
                             ": what the shader draws to is never made larger, so its inputs stay as they are";

            goto end;
        }

        if (parse_resolution_inputs(*inputs_ptr,
                                    inputs_path,
                                    ShaderBindingKind::PS_FLOAT_CONSTANT,
                                   &out_shader_ptr->resolution_input_vec,
                                    out_error_ptr) == false)
        {
            goto end;
        }
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_edited_shader(const Utils::Json::JsonValue& in_value,
                                                         const std::string&            in_path,
                                                         EditedShader*                 out_shader_ptr,
                                                         ShaderEditSet*                inout_edit_set_ptr,
                                                         std::string*                  out_error_ptr)
{
    const auto*       camera_matrix_ptr   = in_value.find_ptr("camera_matrix");
    const std::string camera_matrix_path  = in_path +
                                            ".camera_matrix";
    const auto*       edits_ptr           = in_value.find_ptr("edits");
    const std::string edits_path          = in_path +
                                            ".edits";
    const auto*       hash_ptr            = in_value.find_ptr("hash");
    const std::string hash_path           = in_path +
                                            ".hash";
    bool              has_matrix          = false;
    const auto*       inputs_ptr          = in_value.find_ptr("resolution_inputs");
    const std::string inputs_path         = in_path +
                                            ".resolution_inputs";
    const auto*       matrix_ptr          = in_value.find_ptr("position_matrix");
    const std::string matrix_path         = in_path +
                                            ".position_matrix";
    bool              needs_edits         = false;
    const auto*       pixel_alignment_ptr = in_value.find_ptr("pixel_alignment");
    const auto*       pixel_shaders_ptr   = in_value.find_ptr("pixel_shaders");
    const std::string pixel_shaders_path  = in_path +
                                            ".pixel_shaders";
    bool              result              = false;
    const auto*       shift_ptr           = in_value.find_ptr("shift");

    *out_shader_ptr = EditedShader();

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path +
                         ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"camera_matrix", "edits", "hash", "limit_near_parallax", "measure_unwritten_depth", "note", "pixel_alignment", "pixel_shaders", "position_matrix", "resolution_inputs", "shift"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (edits_ptr == nullptr ||
        hash_ptr  == nullptr ||
        shift_ptr == nullptr)
    {
        *out_error_ptr = in_path +
                         ": edits, hash and shift are all needed";

        goto end;
    }

    if (check_note(in_value,
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_hex_key(*hash_ptr,
                      hash_path,
                     &out_shader_ptr->code_hash,
                      out_error_ptr) == false)
    {
        goto end;
    }

    if (shift_ptr->type          != Utils::Json::JsonValueType::STRING ||
        (shift_ptr->string_value != "always"                           &&
         shift_ptr->string_value != "by_pixel_shader"                  &&
         shift_ptr->string_value != "never") )
    {
        *out_error_ptr = in_path +
                         ".shift: expected \"always\", \"by_pixel_shader\" or \"never\"";

        goto end;
    }

    out_shader_ptr->shift_mode = (shift_ptr->string_value == "always")          ? ShaderShiftMode::ALWAYS
                               : (shift_ptr->string_value == "by_pixel_shader") ? ShaderShiftMode::BY_PIXEL_SHADER
                                                                                : ShaderShiftMode::NEVER;

    if ((out_shader_ptr->shift_mode == ShaderShiftMode::BY_PIXEL_SHADER) != (pixel_shaders_ptr != nullptr) )
    {
        *out_error_ptr = pixel_shaders_path +
                         ": a shader with the shift \"by_pixel_shader\" needs the list, and no other has it";

        goto end;
    }

    if (pixel_shaders_ptr != nullptr)
    {
        if (parse_pixel_shader_shifts(*pixel_shaders_ptr,
                                      pixel_shaders_path,
                                     &out_shader_ptr->pixel_shader_shift_map,
                                      out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (pixel_alignment_ptr != nullptr)
    {
        if (pixel_alignment_ptr->string_value == "every_draw")
        {
            out_shader_ptr->pixel_alignment_mode = PixelAlignmentMode::EVERY_DRAW;
        }
        else
        if (pixel_alignment_ptr->string_value == "unshifted_draws")
        {
            out_shader_ptr->pixel_alignment_mode = PixelAlignmentMode::UNSHIFTED_DRAWS;
        }
        else
        {
            *out_error_ptr = in_path +
                             ".pixel_alignment: expected \"every_draw\" or \"unshifted_draws\"";

            goto end;
        }
    }

    if (parse_shader_edits(*edits_ptr,
                           edits_path,
                          &out_shader_ptr->edit_vec,
                           out_error_ptr) == false)
    {
        goto end;
    }

    needs_edits = (out_shader_ptr->shift_mode           != ShaderShiftMode::NEVER    ||
                   out_shader_ptr->pixel_alignment_mode != PixelAlignmentMode::NONE);

    if (needs_edits                      == false &&
        out_shader_ptr->edit_vec.empty() == false)
    {
        *out_error_ptr = edits_path +
                         ": a shader that is never shifted, and has no pixel_alignment, has no edits";

        goto end;
    }

    if (needs_edits                      &&
        out_shader_ptr->edit_vec.empty() )
    {
        *out_error_ptr = edits_path +
                         ": the list is empty, so the shader could not be shifted or aligned";

        goto end;
    }

    if (inputs_ptr != nullptr)
    {
        if (inout_edit_set_ptr->pixel_shader_vec.empty() )
        {
            *out_error_ptr = inputs_path +
                             ": it needs the list pixel_shaders of the section, which says for which draws the targets are made larger";

            goto end;
        }

        if (parse_resolution_inputs(*inputs_ptr,
                                    inputs_path,
                                    ShaderBindingKind::VS_FLOAT_CONSTANT,
                                   &out_shader_ptr->resolution_input_vec,
                                    out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (camera_matrix_ptr != nullptr &&
        matrix_ptr        != nullptr)
    {
        *out_error_ptr = camera_matrix_path +
                         ": a shader with a position_matrix does not need it, because that one has the camera, too";

        goto end;
    }

    if (camera_matrix_ptr != nullptr)
    {
        if (parse_shader_matrix(*camera_matrix_ptr,
                                camera_matrix_path,
                                out_shader_ptr->code_hash,
                                inout_edit_set_ptr->eye_shift_binding,
                               &inout_edit_set_ptr->camera_matrix_map,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (matrix_ptr != nullptr)
    {
        if (parse_shader_matrix(*matrix_ptr,
                                matrix_path,
                                out_shader_ptr->code_hash,
                                inout_edit_set_ptr->eye_shift_binding,
                               &inout_edit_set_ptr->position_matrix_map,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (parse_optional_bool(in_value,
                            in_path,
                            "limit_near_parallax",
                           &out_shader_ptr->limits_near_parallax,
                            out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_optional_bool(in_value,
                            in_path,
                            "measure_unwritten_depth",
                           &out_shader_ptr->measures_unwritten_depth,
                            out_error_ptr) == false)
    {
        goto end;
    }

    if (out_shader_ptr->limits_near_parallax                      &&
        (out_shader_ptr->shift_mode == ShaderShiftMode::NEVER     ||
         inout_edit_set_ptr->near_parallax_limit.is_enabled == false) )
    {
        *out_error_ptr = in_path +
                         ".limit_near_parallax: it needs near_parallax_limit in the section, and a shader that is shifted";

        goto end;
    }

    has_matrix = (camera_matrix_ptr != nullptr ||
                  matrix_ptr        != nullptr);

    if (out_shader_ptr->measures_unwritten_depth              &&
        (has_matrix                 == false                  ||
         out_shader_ptr->shift_mode == ShaderShiftMode::NEVER ||
         inout_edit_set_ptr->pixel_shader_vec.empty() ) )
    {
        *out_error_ptr = in_path +
                         ".measure_unwritten_depth: it needs a camera_matrix or a position_matrix, a shader that is shifted, and the list pixel_shaders of the section";

        goto end;
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_dependencies(const Utils::Json::JsonValue& in_value,
                                                        const std::string&            in_path,
                                                        std::vector<std::string>*     out_dependency_vec_ptr,
                                                        std::string*                  out_error_ptr)
{
    const bool is_empty = in_value.item_vec.empty();
    bool       result   = (in_value.type == Utils::Json::JsonValueType::ARRAY &&
                           is_empty      == false);

    for (const auto& item : in_value.item_vec)
    {
        const bool   is_text_empty         = item.string_value.empty();
        const size_t n_directory_character = item.string_value.find_first_of("\\/:");

        result = (result                                                          &&
                  item.type             == Utils::Json::JsonValueType::STRING     &&
                  is_text_empty         == false                                  &&
                  n_directory_character == std::string::npos);

        out_dependency_vec_ptr->push_back(item.string_value);
    }

    if (result == false)
    {
        *out_error_ptr = in_path                                                              +
                         ": expected a list of names of files, without a directory, with one "
                         "at least";
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_executable_patch(const Utils::Json::JsonValue& in_value,
                                                            const std::string&            in_path,
                                                            Utils::Files::FilePatch*      out_patch_ptr,
                                                            std::string*                  out_error_ptr)
{
    const auto* const edits_ptr = in_value.find_ptr("edits");
    bool              has_edits = false;
    bool              result    = false;

    if (check_keys(in_value,
                   {"edits", "patched_sha256", "sha256"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_sha256(in_value,
                     in_path,
                     "sha256",
                    &out_patch_ptr->original_sha256_hex,
                     out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_sha256(in_value,
                     in_path,
                     "patched_sha256",
                    &out_patch_ptr->patched_sha256_hex,
                     out_error_ptr) == false)
    {
        goto end;
    }

    if (edits_ptr != nullptr)
    {
        has_edits = (edits_ptr->item_vec.empty() == false);
    }

    if (has_edits == false)
    {
        *out_error_ptr = in_path                                             +
                         ".edits: expected a list of edits, with one at least";

        goto end;
    }

    for (size_t n_edit = 0;
                n_edit < edits_ptr->item_vec.size();
              ++n_edit)
    {
        Utils::Files::FileEdit edit;
        const std::string      edit_path = in_path                +
                                           ".edits["              +
                                           std::to_string(n_edit) +
                                           "]";

        if (parse_file_edit(edits_ptr->item_vec.at(n_edit),
                            edit_path,
                           &edit,
                            out_error_ptr) == false)
        {
            goto end;
        }

        out_patch_ptr->edit_vec.push_back(edit);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_eye_draw_mode(const Utils::Json::JsonValue& in_object,
                                                         const std::string&            in_path,
                                                         EyeDrawMode*                  out_mode_ptr,
                                                         std::string*                  out_error_ptr)
{
    const auto* const drawn_ptr = in_object.find_ptr("drawn");
    bool              result    = false;

    if (drawn_ptr == nullptr)
    {
        *out_error_ptr = in_path +
                         ".drawn is missing";

        goto end;
    }

    if (drawn_ptr->string_value != "each_eye" &&
        drawn_ptr->string_value != "once")
    {
        *out_error_ptr = in_path +
                         ".drawn: expected \"each_eye\" or \"once\"";

        goto end;
    }

    *out_mode_ptr = (drawn_ptr->string_value == "once") ? EyeDrawMode::ONCE
                                                        : EyeDrawMode::EACH_EYE;
    result        = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_file_edit(const Utils::Json::JsonValue& in_value,
                                                     const std::string&            in_path,
                                                     Utils::Files::FileEdit*       out_edit_ptr,
                                                     std::string*                  out_error_ptr)
{
    uint32_t n_first_byte = 0;
    bool     result       = false;

    if (check_keys(in_value,
                   {"at_byte", "bytes", "expect", "note"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (check_note(in_value,
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_required_unsigned(in_value,
                                in_path,
                                "at_byte",
                               &n_first_byte,
                                out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_hex_bytes(in_value,
                        in_path,
                        "expect",
                       &out_edit_ptr->expected_u8_vec,
                        out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_hex_bytes(in_value,
                        in_path,
                        "bytes",
                       &out_edit_ptr->new_u8_vec,
                        out_error_ptr) == false)
    {
        goto end;
    }

    if (out_edit_ptr->expected_u8_vec.size() != out_edit_ptr->new_u8_vec.size() )
    {
        *out_error_ptr = in_path                                                +
                         ": \"expect\" and \"bytes\" need as many bytes as each other";

        goto end;
    }

    out_edit_ptr->n_first_byte = n_first_byte;

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_finish_condition(const Utils::Json::JsonValue& in_value,
                                                            const std::string&            in_path,
                                                            FinishCondition*              out_condition_ptr,
                                                            std::string*                  out_error_ptr)
{
    bool result = check_keys(in_value,
                             {"for_seconds", "most_draws"},
                             in_path,
                             out_error_ptr);

    if (result)
    {
        result = parse_required_unsigneds(in_value,
                                          in_path,
                                          {{"for_seconds", &out_condition_ptr->for_n_seconds},
                                           {"most_draws",  &out_condition_ptr->n_draws_max} },
                                          out_error_ptr);
    }

    if (result                                &&
        out_condition_ptr->for_n_seconds == 0)
    {
        *out_error_ptr = in_path                                +
                         ".for_seconds: expected 1 or more";
        result         = false;
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_fixed_depth_draws(const Utils::Json::JsonValue& in_value,
                                                             const std::string&            in_path,
                                                             std::vector<FixedDepthDraw>*  out_draw_vec_ptr,
                                                             std::string*                  out_error_ptr)
{
    bool result = false;

    out_draw_vec_ptr->clear();

    if (in_value.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path + ": expected an array";

        goto end;
    }

    for (size_t n_entry = 0;
                n_entry < in_value.item_vec.size();
              ++n_entry)
    {
        const auto&       entry         = in_value.item_vec.at(n_entry);
        const std::string entry_path    = in_path + "[" + std::to_string(n_entry) + "]";
        const auto*       parallax_ptr  = entry.find_ptr("parallax");
        const auto*       shapes_ptr    = entry.find_ptr("shapes");
        const auto*       signature_ptr = entry.find_ptr("signature");
        FixedDepthDraw    draw;

        if (entry.type != Utils::Json::JsonValueType::OBJECT)
        {
            *out_error_ptr = entry_path + ": expected an object";

            goto end;
        }

        if (check_keys(entry,
                       {"parallax", "shapes", "signature"},
                       entry_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (parallax_ptr  == nullptr ||
            shapes_ptr    == nullptr ||
            signature_ptr == nullptr)
        {
            *out_error_ptr = entry_path + ": parallax, shapes and signature are all needed";

            goto end;
        }

        const bool is_finite = (::isfinite(parallax_ptr->number_value) != 0);

        if (parallax_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
            is_finite                  == false                              ||
            parallax_ptr->number_value <  -1.0                               ||
            parallax_ptr->number_value >  1.0)
        {
            *out_error_ptr = entry_path + ".parallax: expected a number from -1 to 1";

            goto end;
        }

        draw.parallax = static_cast<float>(parallax_ptr->number_value);

        if (parse_hex_key(*signature_ptr,
                          entry_path + ".signature",
                         &draw.signature_key,
                          out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_hex_key_array(*shapes_ptr,
                                entry_path + ".shapes",
                               &draw.shape_key_vec,
                                out_error_ptr) == false)
        {
            goto end;
        }

        if (draw.shape_key_vec.empty() )
        {
            *out_error_ptr = entry_path + ".shapes: the list is empty, so the draws would be held nowhere";

            goto end;
        }

        for (const auto& other : *out_draw_vec_ptr)
        {
            const bool has_common_shape = has_common_key(other.shape_key_vec,
                                                         draw.shape_key_vec);

            if (other.signature_key == draw.signature_key &&
                has_common_shape)
            {
                *out_error_ptr = entry_path + ": the signature has a depth in one of these shapes already";

                goto end;
            }
        }

        out_draw_vec_ptr->push_back(draw);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_flat_depth(const Utils::Json::JsonValue& in_value,
                                                      const std::string&            in_path,
                                                      FlatDepth*                    out_flat_depth_ptr,
                                                      std::string*                  out_error_ptr)
{
    constexpr uint32_t N_REGISTERS = 1;

    const auto*       components_ptr  = in_value.find_ptr("components");
    const std::string components_path = in_path +
                                        ".components";
    const auto*       from_ptr        = in_value.find_ptr("from_shader");
    bool              result          = false;
    const auto*       spread_ptr      = in_value.find_ptr("spread");

    *out_flat_depth_ptr = FlatDepth();

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path +
                         ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"binding", "components", "from_shader", "register", "spread"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (components_ptr == nullptr ||
        from_ptr       == nullptr)
    {
        *out_error_ptr = in_path +
                         ": binding, components, from_shader and register are all needed";

        goto end;
    }

    if (parse_hex_key(*from_ptr,
                      in_path + ".from_shader",
                     &out_flat_depth_ptr->source_shader_hash,
                      out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_shader_register(in_value,
                              in_path,
                              ShaderBindingKind::PS_FLOAT_CONSTANT,
                              N_REGISTERS,
                             &out_flat_depth_ptr->binding,
                              out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_shader_components(*components_ptr,
                                components_path,
                               &out_flat_depth_ptr->component_vec,
                                out_error_ptr) == false)
    {
        goto end;
    }

    if (spread_ptr != nullptr)
    {
        constexpr float MAX_SPREAD = 100.0f;
        constexpr float MIN_SPREAD = 1.0f;

        if (parse_number_in_range(*spread_ptr,
                                  in_path + ".spread",
                                  MIN_SPREAD,
                                  MAX_SPREAD,
                                 &out_flat_depth_ptr->spread,
                                  out_error_ptr) == false)
        {
            goto end;
        }
    }

    out_flat_depth_ptr->is_enabled = true;
    result                         = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_hex_bytes(const Utils::Json::JsonValue& in_object,
                                                     const std::string&            in_path,
                                                     const std::string&            in_key,
                                                     std::vector<uint8_t>*         out_byte_u8_vec_ptr,
                                                     std::string*                  out_error_ptr)
{
    constexpr int    HEX_BASE     = 16;
    constexpr size_t N_HEX_DIGITS = 2;

    const auto* const array_ptr = in_object.find_ptr(in_key);
    bool              result    = false;

    if (array_ptr != nullptr)
    {
        result = (array_ptr->item_vec.empty() == false);

        for (const auto& item : array_ptr->item_vec)
        {
            const size_t n_characters         = item.string_value.size();
            const size_t n_first_non_hex_char = item.string_value.find_first_not_of("0123456789abcdefABCDEF");

            if (n_characters         != N_HEX_DIGITS      ||
                n_first_non_hex_char != std::string::npos)
            {
                result = false;

                break;
            }

            const unsigned long byte_value = ::strtoul(item.string_value.c_str(),
                                                       nullptr,
                                                       HEX_BASE);

            out_byte_u8_vec_ptr->push_back(static_cast<uint8_t>(byte_value) );
        }
    }

    if (result == false)
    {
        *out_error_ptr = in_path                                      +
                         "."                                          +
                         in_key                                       +
                         ": expected a list of bytes such as [\"0F\"]";
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_hex_key(const Utils::Json::JsonValue& in_value,
                                                   const std::string&            in_path,
                                                   uint64_t*                     out_key_ptr,
                                                   std::string*                  out_error_ptr)
{
    constexpr int    HEX_BASE     = 16;
    constexpr size_t N_HEX_DIGITS = 16;

    bool result = false;

    *out_key_ptr = 0;

    if (in_value.type != Utils::Json::JsonValueType::STRING)
    {
        *out_error_ptr = in_path                                           +
                         ": expected a key such as \"0x0123456789abcdef\"";

        goto end;
    }

    {
        const std::string& text = in_value.string_value;

        const size_t n_text_characters = text.size();
        const int    prefix_difference = text.compare(0,
                                                      2,
                                                      "0x");

        if (n_text_characters != 2 + N_HEX_DIGITS ||
            prefix_difference != 0)
        {
            *out_error_ptr = in_path                                                   +
                             ": expected a key such as \"0x0123456789abcdef\", not \"" +
                             text                                                      +
                             "\"";

            goto end;
        }

        for (size_t n_digit = 2;
                    n_digit < text.size();
                  ++n_digit)
        {
            if (::isxdigit(static_cast<unsigned char>(text.at(n_digit) )) == 0)
            {
                *out_error_ptr = in_path                                                   +
                                 ": expected a key such as \"0x0123456789abcdef\", not \"" +
                                 text                                                      +
                                 "\"";

                goto end;
            }
        }

        *out_key_ptr = ::strtoull(text.c_str() + 2,
                                  nullptr,
                                  HEX_BASE);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_hex_key_array(const Utils::Json::JsonValue& in_array,
                                                         const std::string&            in_path,
                                                         std::vector<uint64_t>*        out_key_vec_ptr,
                                                         std::string*                  out_error_ptr)
{
    bool result = false;

    out_key_vec_ptr->clear();

    if (in_array.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path                       +
                         ": expected an array of keys";

        goto end;
    }

    for (size_t n_key = 0;
                n_key < in_array.item_vec.size();
              ++n_key)
    {
        uint64_t          key      = 0;
        const std::string key_path = in_path                     +
                                     "[" + std::to_string(n_key) +
                                     "]";

        if (parse_hex_key(in_array.item_vec.at(n_key),
                          key_path,
                         &key,
                          out_error_ptr) == false)
        {
            goto end;
        }

        out_key_vec_ptr->push_back(key);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_key_distance_array(const Utils::Json::JsonValue& in_array,
                                                              const std::string&            in_path,
                                                              const std::string&            in_key_name,
                                                              const std::string&            in_distance_name,
                                                              KeyDistanceVector*            out_key_distance_vec_ptr,
                                                              std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_array.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path + ": expected an array";

        goto end;
    }

    for (size_t n_entry = 0;
                n_entry < in_array.item_vec.size();
              ++n_entry)
    {
        const auto&       entry        = in_array.item_vec.at(n_entry);
        const std::string entry_path   = in_path + "[" + std::to_string(n_entry) + "]";
        const auto*       distance_ptr = entry.find_ptr(in_distance_name);
        const auto*       key_ptr      = entry.find_ptr(in_key_name);
        uint64_t          key          = 0;

        if (entry.type != Utils::Json::JsonValueType::OBJECT)
        {
            *out_error_ptr = entry_path + ": expected an object";

            goto end;
        }

        if (check_keys(entry,
                       {in_distance_name, in_key_name},
                       entry_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (key_ptr == nullptr)
        {
            *out_error_ptr = entry_path + "." + in_key_name + " is missing";

            goto end;
        }

        if (parse_hex_key(*key_ptr,
                          entry_path + "." + in_key_name,
                         &key,
                          out_error_ptr) == false)
        {
            goto end;
        }

        if (distance_ptr == nullptr)
        {
            *out_error_ptr = entry_path + "." + in_distance_name + " is missing";

            goto end;
        }

        const bool is_finite = (::isfinite(distance_ptr->number_value) != 0);

        if (distance_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
            is_finite                  == false                              ||
            distance_ptr->number_value <= 0.0                                ||
            distance_ptr->number_value >  static_cast<double>(FLT_MAX) )
        {
            *out_error_ptr = entry_path + "." + in_distance_name + ": expected a number above zero that fits a float";

            goto end;
        }

        for (const auto& other : *out_key_distance_vec_ptr)
        {
            if (other.first == key)
            {
                *out_error_ptr = entry_path       +
                                 "."              +
                                 in_key_name      +
                                 ": the "         +
                                 in_key_name      +
                                 " has a "        +
                                 in_distance_name +
                                 " already";

                goto end;
            }
        }

        out_key_distance_vec_ptr->push_back(std::make_pair(key,
                                                           static_cast<float>(distance_ptr->number_value) ));
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_matrix(const Utils::Json::JsonValue& in_array,
                                                  const std::string&            in_path,
                                                  std::array<float, 16>*        out_matrix_ptr,
                                                  std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_array.type            != Utils::Json::JsonValueType::ARRAY ||
        in_array.item_vec.size() != out_matrix_ptr->size() )
    {
        *out_error_ptr = in_path                 +
                         ": expected 16 numbers";

        goto end;
    }

    for (size_t n_element = 0;
                n_element < out_matrix_ptr->size();
              ++n_element)
    {
        const auto&  element        = in_array.item_vec.at(n_element);
        const double absolute_value = ::fabs(element.number_value);

        if (element.type    != Utils::Json::JsonValueType::NUMBER ||
            absolute_value  >  static_cast<double>(FLT_MAX) )
        {
            *out_error_ptr = in_path                                  +
                             "["                                      +
                             std::to_string(n_element)                +
                             "]: expected a number that fits a float";

            goto end;
        }

        out_matrix_ptr->at(n_element) = static_cast<float>(element.number_value);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_near_parallax_limit(const Utils::Json::JsonValue& in_value,
                                                               const std::string&            in_path,
                                                               const ShaderBinding&          in_eye_shift_binding,
                                                               NearParallaxLimit*            out_limit_ptr,
                                                               std::string*                  out_error_ptr)
{
    constexpr float    MAX_PARALLAX = 0.5f;
    constexpr float    MIN_PARALLAX = 0.001f;
    constexpr uint32_t N_REGISTERS  = 1;

    const auto* parallax_ptr = in_value.find_ptr("parallax");
    bool        result       = false;

    *out_limit_ptr = NearParallaxLimit();

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path +
                         ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"binding", "parallax", "register"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (parallax_ptr == nullptr)
    {
        *out_error_ptr = in_path +
                         ": binding, parallax and register are all needed";

        goto end;
    }

    if (parse_shader_register(in_value,
                              in_path,
                              ShaderBindingKind::VS_FLOAT_CONSTANT,
                              N_REGISTERS,
                             &out_limit_ptr->binding,
                              out_error_ptr) == false)
    {
        goto end;
    }

    if (out_limit_ptr->binding.index == in_eye_shift_binding.index)
    {
        *out_error_ptr = in_path +
                         ".register: the limit has the register of the eye shift";

        goto end;
    }

    if (parse_number_in_range(*parallax_ptr,
                              in_path + ".parallax",
                              MIN_PARALLAX,
                              MAX_PARALLAX,
                             &out_limit_ptr->parallax,
                              out_error_ptr) == false)
    {
        goto end;
    }

    out_limit_ptr->is_enabled = true;
    result                    = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_number_in_range(const Utils::Json::JsonValue& in_value,
                                                           const std::string&            in_path,
                                                           const float&                  in_min_value,
                                                           const float&                  in_max_value,
                                                           float*                        out_value_ptr,
                                                           std::string*                  out_error_ptr)
{
    /* A comparison with something that is not a number is false. */
    const float value  = static_cast<float>(in_value.number_value);
    const bool  result = (in_value.type == Utils::Json::JsonValueType::NUMBER &&
                          value         >= in_min_value                       &&
                          value         <= in_max_value);

    if (result)
    {
        *out_value_ptr = value;
    }
    else
    {
        *out_error_ptr = in_path                      +
                         ": expected a number from "  +
                         std::to_string(in_min_value) +
                         " to "                       +
                         std::to_string(in_max_value);
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_optional_bool(const Utils::Json::JsonValue& in_object,
                                                         const std::string&            in_path,
                                                         const std::string&            in_key,
                                                         bool*                         inout_value_ptr,
                                                         std::string*                  out_error_ptr)
{
    bool              result    = true;
    const auto* const value_ptr = in_object.find_ptr(in_key.c_str() );

    if (value_ptr != nullptr)
    {
        result = (value_ptr->type == Utils::Json::JsonValueType::BOOL);

        if (result)
        {
            *inout_value_ptr = value_ptr->bool_value;
        }
        else
        {
            *out_error_ptr = in_path +
                             "."     +
                             in_key  +
                             ": expected true or false";
        }
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_pass_draw_array(const Utils::Json::JsonValue& in_array,
                                                           const std::string&            in_path,
                                                           std::vector<PassDraw>*        out_pass_draw_vec_ptr,
                                                           std::string*                  out_error_ptr)
{
    bool result = false;

    out_pass_draw_vec_ptr->clear();

    if (in_array.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path + ": expected an array of objects with a pass_key and a draw_key";

        goto end;
    }

    for (size_t n_item = 0;
                n_item < in_array.item_vec.size();
              ++n_item)
    {
        const auto&       item      = in_array.item_vec.at(n_item);
        const std::string path      = in_path + "[" + std::to_string(n_item) + "]";
        PassDraw          pass_draw;

        if (item.type != Utils::Json::JsonValueType::OBJECT)
        {
            *out_error_ptr = path + ": expected an object with a pass_key and a draw_key";

            goto end;
        }

        if (check_keys(item,
                       {"draw_key", "pass_key"},
                       path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        const auto* draw_key_ptr = item.find_ptr("draw_key");
        const auto* pass_key_ptr = item.find_ptr("pass_key");

        if (draw_key_ptr == nullptr ||
            pass_key_ptr == nullptr)
        {
            *out_error_ptr = path + ": a draw in a pass needs both a pass_key and a draw_key";

            goto end;
        }

        if (parse_hex_key(item.at("draw_key"),
                          path + ".draw_key",
                         &pass_draw.draw_key,
                          out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_hex_key(item.at("pass_key"),
                          path + ".pass_key",
                         &pass_draw.pass_key,
                          out_error_ptr) == false)
        {
            goto end;
        }

        out_pass_draw_vec_ptr->push_back(pass_draw);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_per_eye_textures(const Utils::Json::JsonValue& in_value,
                                                            const std::string&            in_path,
                                                            std::vector<PerEyeTexture>*   out_texture_vec_ptr,
                                                            std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_value.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path + ": expected an array";

        goto end;
    }

    for (size_t n_entry = 0;
                n_entry < in_value.item_vec.size();
              ++n_entry)
    {
        const auto&       entry       = in_value.item_vec.at(n_entry);
        const std::string entry_path  = in_path + "[" + std::to_string(n_entry) + "]";
        const auto*       key_ptr     = entry.find_ptr("description_key");
        const auto*       ordinal_ptr = entry.find_ptr("ordinal");
        PerEyeTexture     texture;

        if (entry.type != Utils::Json::JsonValueType::OBJECT)
        {
            *out_error_ptr = entry_path + ": expected an object";

            goto end;
        }

        if (check_keys(entry,
                       {"description_key", "ordinal"},
                       entry_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (key_ptr     == nullptr ||
            ordinal_ptr == nullptr)
        {
            *out_error_ptr = entry_path + ": both the description_key and the ordinal are needed";

            goto end;
        }

        if (parse_hex_key(*key_ptr,
                          entry_path + ".description_key",
                         &texture.description_key,
                          out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_unsigned(*ordinal_ptr,
                           entry_path + ".ordinal",
                          &texture.ordinal,
                           out_error_ptr) == false)
        {
            goto end;
        }

        for (const auto& other : *out_texture_vec_ptr)
        {
            if (other.description_key == texture.description_key &&
                other.ordinal         == texture.ordinal)
            {
                *out_error_ptr = entry_path + ": the texture is in the list already";

                goto end;
            }
        }

        out_texture_vec_ptr->push_back(texture);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_pixel_shader_shifts(const Utils::Json::JsonValue& in_value,
                                                               const std::string&            in_path,
                                                               std::map<uint64_t, bool>*     out_shift_map_ptr,
                                                               std::string*                  out_error_ptr)
{
    bool has_shifted   = false;
    bool has_unshifted = false;
    bool result        = false;

    out_shift_map_ptr->clear();

    if (in_value.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path +
                         ": expected an array";

        goto end;
    }

    for (size_t n_shader = 0;
                n_shader < in_value.item_vec.size();
              ++n_shader)
    {
        uint64_t          code_hash    = 0;
        const auto&       shader_value = in_value.item_vec.at(n_shader);
        const std::string shader_path  = in_path                  +
                                         "["                      +
                                         std::to_string(n_shader) +
                                         "]";

        if (shader_value.type != Utils::Json::JsonValueType::OBJECT)
        {
            *out_error_ptr = shader_path +
                             ": expected an object";

            goto end;
        }

        if (check_keys(shader_value,
                       {"hash", "note", "shift"},
                       shader_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        const auto*       hash_ptr  = shader_value.find_ptr("hash");
        const std::string hash_path = shader_path +
                                      ".hash";
        const auto*       shift_ptr = shader_value.find_ptr("shift");

        if (hash_ptr  == nullptr ||
            shift_ptr == nullptr)
        {
            *out_error_ptr = shader_path +
                             ": hash and shift are both needed";

            goto end;
        }

        if (check_note(shader_value,
                       shader_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_hex_key(*hash_ptr,
                          hash_path,
                         &code_hash,
                          out_error_ptr) == false)
        {
            goto end;
        }

        if (shift_ptr->type          != Utils::Json::JsonValueType::STRING ||
            (shift_ptr->string_value != "always"                           &&
             shift_ptr->string_value != "never") )
        {
            *out_error_ptr = shader_path +
                             ".shift: expected \"always\" or \"never\"";

            goto end;
        }

        if (out_shift_map_ptr->find(code_hash) != out_shift_map_ptr->end() )
        {
            *out_error_ptr = hash_path +
                             ": the pixel shader is in the list already";

            goto end;
        }

        const bool is_shifted = (shift_ptr->string_value == "always");

        (*out_shift_map_ptr)[code_hash] = is_shifted;

        has_shifted   |= is_shifted;
        has_unshifted |= (is_shifted == false);
    }

    if (has_shifted   == false ||
        has_unshifted == false)
    {
        *out_error_ptr = in_path +
                         ": the list needs a pixel shader that is shifted and one that is not; otherwise give the vertex shader the shift";

        goto end;
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_pixel_shaders(const Utils::Json::JsonValue&   in_array,
                                                         const std::string&              in_path,
                                                         std::vector<EditedPixelShader>* out_shader_vec_ptr,
                                                         std::string*                    out_error_ptr)
{
    bool result = false;

    if (in_array.type != Utils::Json::JsonValueType::ARRAY ||
        in_array.item_vec.empty() )
    {
        *out_error_ptr = in_path +
                         ": expected an array that has at least one pixel shader";

        goto end;
    }

    for (size_t n_shader = 0;
                n_shader < in_array.item_vec.size();
              ++n_shader)
    {
        EditedPixelShader shader;
        const std::string shader_path  = in_path                  +
                                         "["                      +
                                         std::to_string(n_shader) +
                                         "]";
        const auto&       shader_value = in_array.item_vec.at(n_shader);

        if (parse_edited_pixel_shader(shader_value,
                                      shader_path,
                                     &shader,
                                      out_error_ptr) == false)
        {
            goto end;
        }

        for (const auto& other_shader : *out_shader_vec_ptr)
        {
            if (other_shader.code_hash == shader.code_hash)
            {
                *out_error_ptr = shader_path +
                                 ".hash: the pixel shader is in the list already";

                goto end;
            }
        }

        out_shader_vec_ptr->push_back(shader);
    }

    /* The shader that has the depths of a flat draw must be one that the application draws with. */
    for (const auto& shader : *out_shader_vec_ptr)
    {
        if (shader.flat_depth.is_enabled)
        {
            const uint64_t source_hash   = shader.flat_depth.source_shader_hash;
            const auto     is_source_func = [source_hash](const EditedPixelShader& in_shader)
            {
                return (in_shader.code_hash == source_hash);
            };
            const bool     is_listed     = std::any_of(out_shader_vec_ptr->begin(),
                                                       out_shader_vec_ptr->end  (),
                                                       is_source_func);

            if (is_listed == false)
            {
                *out_error_ptr = in_path +
                                 ": the from_shader of a flat_depth is not in the list";

                goto end;
            }
        }
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_required_unsigned(const Utils::Json::JsonValue& in_object,
                                                             const std::string&            in_path,
                                                             const std::string&            in_key,
                                                             uint32_t*                     out_value_ptr,
                                                             std::string*                  out_error_ptr)
{
    bool              result     = false;
    const auto* const value_ptr  = in_object.find_ptr(in_key);
    const std::string value_path = in_path +
                                   "."     +
                                   in_key;

    if (value_ptr == nullptr)
    {
        *out_error_ptr = value_path +
                         " is missing";
    }
    else
    {
        result = parse_unsigned(*value_ptr,
                                value_path,
                                out_value_ptr,
                                out_error_ptr);
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_required_unsigneds(const Utils::Json::JsonValue& in_object,
                                                              const std::string&            in_path,
                                                              const KeyNumberVector&        in_key_number_vec,
                                                              std::string*                  out_error_ptr)
{
    bool result = true;

    for (const auto& key_number : in_key_number_vec)
    {
        result = parse_required_unsigned(in_object,
                                         in_path,
                                         key_number.first,
                                         key_number.second,
                                         out_error_ptr);

        if (result == false)
        {
            break;
        }
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_resolution(const Utils::Json::JsonValue& in_value,
                                                      const std::string&            in_path,
                                                      PictureResolution*            out_resolution_ptr,
                                                      std::string*                  out_error_ptr)
{
    const auto* const areas_ptr     = in_value.find_ptr("picture_areas");
    const std::string areas_path    = in_path +
                                      ".picture_areas";
    bool              result        = false;
    const auto* const textures_ptr  = in_value.find_ptr("render_textures");
    const std::string textures_path = in_path +
                                      ".render_textures";

    *out_resolution_ptr = PictureResolution();

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path +
                         ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"asked_height", "asked_width", "picture_areas", "render_textures"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (areas_ptr    == nullptr ||
        textures_ptr == nullptr)
    {
        *out_error_ptr = in_path +
                         ": picture_areas and render_textures are both needed";

        goto end;
    }

    if (parse_required_unsigned(in_value,
                                in_path,
                                "asked_height",
                               &out_resolution_ptr->asked_height,
                                out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_required_unsigned(in_value,
                                in_path,
                                "asked_width",
                               &out_resolution_ptr->asked_width,
                                out_error_ptr) == false)
    {
        goto end;
    }

    if (out_resolution_ptr->asked_height == 0 ||
        out_resolution_ptr->asked_width  == 0)
    {
        *out_error_ptr = in_path +
                         ": asked_height and asked_width must not be 0";

        goto end;
    }

    if (parse_resolution_areas(*areas_ptr,
                               areas_path,
                              &out_resolution_ptr->area_vec,
                               out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_resolution_textures(*textures_ptr,
                                  textures_path,
                                 &out_resolution_ptr->render_texture_vec,
                                  out_error_ptr) == false)
    {
        goto end;
    }

    out_resolution_ptr->is_enabled = true;
    result                         = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_resolution_areas(const Utils::Json::JsonValue& in_array,
                                                            const std::string&            in_path,
                                                            std::vector<PictureArea>*     out_area_vec_ptr,
                                                            std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_array.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path +
                         ": expected an array";

        goto end;
    }

    for (size_t n_area = 0;
                n_area < in_array.item_vec.size();
              ++n_area)
    {
        PictureArea       area;
        const std::string area_path  = in_path                +
                                       "["                    +
                                       std::to_string(n_area) +
                                       "]";
        const auto&       area_value = in_array.item_vec.at(n_area);

        if (check_keys(area_value,
                       {"height", "mode", "note", "width", "x", "y"},
                       area_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_required_unsigneds(area_value,
                                     area_path,
                                     {
                                         {"height", &area.height},
                                         {"width",  &area.width},
                                         {"x",      &area.x},
                                         {"y",      &area.y}
                                     },
                                     out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_resolution_mode(area_value,
                                  area_path,
                                  "mode",
                                 &area.mode,
                                  out_error_ptr) == false)
        {
            goto end;
        }

        for (const auto& other_area : *out_area_vec_ptr)
        {
            if (other_area.height == area.height &&
                other_area.width  == area.width  &&
                other_area.x      == area.x      &&
                other_area.y      == area.y)
            {
                *out_error_ptr = area_path +
                                 ": the area is in the list already";

                goto end;
            }
        }

        out_area_vec_ptr->push_back(area);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_resolution_inputs(const Utils::Json::JsonValue& in_array,
                                                             const std::string&            in_path,
                                                             const ShaderBindingKind&      in_kind,
                                                             std::vector<ResolutionInput>* out_input_vec_ptr,
                                                             std::string*                  out_error_ptr)
{
    constexpr uint32_t N_REGISTERS = 1;

    std::set<std::pair<uint32_t, uint32_t> > listed_component_set; /* the register and the component */
    bool                                     result               = false;

    if (in_array.type != Utils::Json::JsonValueType::ARRAY ||
        in_array.item_vec.empty() )
    {
        *out_error_ptr = in_path +
                         ": expected an array that has at least one input";

        goto end;
    }

    for (size_t n_input = 0;
                n_input < in_array.item_vec.size();
              ++n_input)
    {
        ResolutionInput   input;
        const auto&       input_value     = in_array.item_vec.at(n_input);
        const std::string input_path      = in_path                 +
                                            "["                     +
                                            std::to_string(n_input) +
                                            "]";
        const auto*       change_ptr      = input_value.find_ptr("change");
        const std::string components_path = input_path +
                                            ".components";
        const auto*       components_ptr  = input_value.find_ptr("components");

        if (input_value.type != Utils::Json::JsonValueType::OBJECT)
        {
            *out_error_ptr = input_path +
                             ": expected an object";

            goto end;
        }

        if (check_keys(input_value,
                       {"binding", "change", "components", "note", "register"},
                       input_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (check_note(input_value,
                       input_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (change_ptr     == nullptr ||
            components_ptr == nullptr)
        {
            *out_error_ptr = input_path +
                             ": binding, change, components and register are all needed";

            goto end;
        }

        if (change_ptr->string_value == "divide")
        {
            input.scaling = ResolutionScaling::DIVIDED;
        }
        else
        if (change_ptr->string_value == "multiply")
        {
            input.scaling = ResolutionScaling::MULTIPLIED;
        }
        else
        {
            *out_error_ptr = input_path +
                             ".change: expected \"divide\" or \"multiply\"";

            goto end;
        }

        if (parse_shader_register(input_value,
                                  input_path,
                                  in_kind,
                                  N_REGISTERS,
                                 &input.binding,
                                  out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_shader_components(*components_ptr,
                                    components_path,
                                   &input.component_vec,
                                    out_error_ptr) == false)
        {
            goto end;
        }

        for (const auto& component : input.component_vec)
        {
            const bool is_new = listed_component_set.insert({input.binding.index, component}).second;

            /* Changed twice, a number would be wrong. */
            if (is_new == false)
            {
                *out_error_ptr = components_path +
                                 ": a component of the register is in the list already";

                goto end;
            }
        }

        out_input_vec_ptr->push_back(input);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_resolution_mode(const Utils::Json::JsonValue& in_object,
                                                           const std::string&            in_path,
                                                           const std::string&            in_key,
                                                           ResolutionMode*               out_mode_ptr,
                                                           std::string*                  out_error_ptr)
{
    const auto* const mode_ptr = in_object.find_ptr(in_key);
    std::string       mode_name;
    bool              result   = false;

    if (mode_ptr != nullptr)
    {
        mode_name = mode_ptr->string_value;
    }

    if (mode_name == "fixed")
    {
        *out_mode_ptr = ResolutionMode::FIXED;
        result        = true;
    }
    else
    if (mode_name == "follows_picture")
    {
        *out_mode_ptr = ResolutionMode::FOLLOWS_PICTURE;
        result        = true;
    }
    else
    {
        *out_error_ptr = in_path +
                         "."     +
                         in_key  +
                         ": expected \"fixed\" or \"follows_picture\"";
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_resolution_textures(const Utils::Json::JsonValue& in_array,
                                                               const std::string&            in_path,
                                                               std::vector<RenderTexture>*   out_texture_vec_ptr,
                                                               std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_array.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path +
                         ": expected an array";

        goto end;
    }

    for (size_t n_texture = 0;
                n_texture < in_array.item_vec.size();
              ++n_texture)
    {
        RenderTexture     texture;
        const std::string texture_path  = in_path                   +
                                          "["                       +
                                          std::to_string(n_texture) +
                                          "]";
        const auto&       texture_value = in_array.item_vec.at(n_texture);

        if (check_keys(texture_value,
                       {"format", "height", "mode", "note", "width"},
                       texture_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_required_unsigneds(texture_value,
                                     texture_path,
                                     {
                                         {"format", &texture.format},
                                         {"height", &texture.height},
                                         {"width",  &texture.width}
                                     },
                                     out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_resolution_mode(texture_value,
                                  texture_path,
                                  "mode",
                                 &texture.mode,
                                  out_error_ptr) == false)
        {
            goto end;
        }

        for (const auto& other_texture : *out_texture_vec_ptr)
        {
            if (other_texture.format == texture.format &&
                other_texture.height == texture.height &&
                other_texture.width  == texture.width)
            {
                *out_error_ptr = texture_path +
                                 ": the texture is in the list already";

                goto end;
            }
        }

        out_texture_vec_ptr->push_back(texture);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_rule(const Utils::Json::JsonValue& in_rule,
                                                const std::string&            in_path,
                                                MatrixRule*                   out_rule_ptr,
                                                std::string*                  out_error_ptr)
{
    const CallDescriptor* call_ptr = nullptr;
    bool                  result   = false;

    *out_rule_ptr = MatrixRule();

    if (in_rule.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path + ": expected an object";

        goto end;
    }

    if (check_keys(in_rule,
                   {"action", "call", "name", "when"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (in_rule.at("name").type != Utils::Json::JsonValueType::NULL_VALUE)
    {
        if (in_rule.at("name").type != Utils::Json::JsonValueType::STRING)
        {
            *out_error_ptr = in_path + ".name: expected a string";

            goto end;
        }

        out_rule_ptr->name = in_rule.at("name").string_value;
    }

    if (in_rule.at("call").type != Utils::Json::JsonValueType::STRING)
    {
        *out_error_ptr = in_path + ".call: expected the name of a function";

        goto end;
    }

    call_ptr = find_call_descriptor_ptr(in_rule.at("call").string_value);

    if (call_ptr == nullptr)
    {
        *out_error_ptr = in_path + ".call: \"" + in_rule.at("call").string_value + "\" is not a function that a rule can be about";

        goto end;
    }

    out_rule_ptr->function              = call_ptr->function;
    out_rule_ptr->matrix_argument_index = call_ptr->matrix_argument_index;

    if (in_rule.find_ptr("when") != nullptr)
    {
        if (parse_when(in_rule.at("when"),
                       in_path + ".when",
                      *call_ptr,
                       out_rule_ptr,
                       out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (in_rule.find_ptr("action") == nullptr)
    {
        *out_error_ptr = in_path + ".action is missing";

        goto end;
    }

    if (parse_action(in_rule.at("action"),
                     in_path + ".action",
                     out_rule_ptr,
                     out_error_ptr) == false)
    {
        goto end;
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_same_picture_conditions(const Utils::Json::JsonValue&      in_array,
                                                                   const std::string&                 in_path,
                                                                   std::vector<SamePictureCondition>* out_condition_vec_ptr,
                                                                   std::string*                       out_error_ptr)
{
    constexpr uint32_t N_REGISTERS = 1;

    bool result = false;

    if (in_array.type != Utils::Json::JsonValueType::ARRAY ||
        in_array.item_vec.empty() )
    {
        *out_error_ptr = in_path +
                         ": expected an array that has at least one condition";

        goto end;
    }

    for (size_t n_condition = 0;
                n_condition < in_array.item_vec.size();
              ++n_condition)
    {
        SamePictureCondition condition;
        const auto&          condition_value = in_array.item_vec.at(n_condition);
        const std::string    condition_path  = in_path                     +
                                               "["                         +
                                               std::to_string(n_condition) +
                                               "]";
        const auto*          below_ptr       = condition_value.find_ptr("below");
        const auto*          component_ptr   = condition_value.find_ptr("component");

        if (condition_value.type != Utils::Json::JsonValueType::OBJECT)
        {
            *out_error_ptr = condition_path +
                             ": expected an object";

            goto end;
        }

        if (check_keys(condition_value,
                       {"below", "binding", "component", "note", "register"},
                       condition_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (check_note(condition_value,
                       condition_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (below_ptr     == nullptr ||
            component_ptr == nullptr)
        {
            *out_error_ptr = condition_path +
                             ": below, binding, component and register are all needed";

            goto end;
        }

        if (below_ptr->type != Utils::Json::JsonValueType::NUMBER)
        {
            *out_error_ptr = condition_path +
                             ".below: expected a number";

            goto end;
        }

        condition.limit = static_cast<float>(below_ptr->number_value);

        if (parse_shader_register(condition_value,
                                  condition_path,
                                  ShaderBindingKind::PS_FLOAT_CONSTANT,
                                  N_REGISTERS,
                                 &condition.component.binding,
                                  out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_shader_component(*component_ptr,
                                   condition_path + ".component",
                                  &condition.component.component,
                                   out_error_ptr) == false)
        {
            goto end;
        }

        out_condition_vec_ptr->push_back(condition);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_scene_overrides(const Utils::Json::JsonValue& in_array,
                                                           const std::string&            in_path,
                                                           std::vector<SceneComfort>*    out_override_vec_ptr,
                                                           std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_array.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path + ": expected an array";

        goto end;
    }

    for (size_t n_entry = 0;
                n_entry < in_array.item_vec.size();
              ++n_entry)
    {
        const auto&       entry       = in_array.item_vec.at(n_entry);
        const std::string entry_path  = in_path + "[" + std::to_string(n_entry) + "]";
        const bool        is_measured = (entry.find_ptr("nothing_nearer_than") != nullptr);
        SceneComfort      scene_comfort;
        const auto*       shape_ptr   = entry.find_ptr("shape");
        uint32_t          n_names     = 0; /* ways in which the entry says which scene it means */

        if (entry.type != Utils::Json::JsonValueType::OBJECT)
        {
            *out_error_ptr = entry_path + ": expected an object";

            goto end;
        }

        if (check_keys(entry,
                       {"balance_convergence", "convergence_distance", "max_far_parallax", "max_near_parallax", "max_separation", "nothing_nearer_than", "shape", "unwritten_depth"},
                       entry_path,
                       out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_optional_bool(entry,
                                entry_path,
                                "balance_convergence",
                               &scene_comfort.balances_convergence,
                                out_error_ptr) == false)
        {
            goto end;
        }

        if (parse_optional_bool(entry,
                                entry_path,
                                "unwritten_depth",
                               &scene_comfort.is_depth_unwritten,
                                out_error_ptr) == false)
        {
            goto end;
        }

        n_names += (is_measured)                      ? 1 : 0;
        n_names += (scene_comfort.is_depth_unwritten) ? 1 : 0;
        n_names += (shape_ptr != nullptr)             ? 1 : 0;

        if (n_names == 0)
        {
            *out_error_ptr = entry_path + ".shape is missing";

            goto end;
        }

        if (n_names > 1)
        {
            *out_error_ptr = entry_path +
                             ": shape, nothing_nearer_than and unwritten_depth cannot be used together";

            goto end;
        }

        if (shape_ptr != nullptr)
        {
            if (parse_hex_key(*shape_ptr,
                              entry_path + ".shape",
                             &scene_comfort.shape_key,
                              out_error_ptr) == false)
            {
                goto end;
            }
        }

        for (const auto& other : *out_override_vec_ptr)
        {
            const bool is_other_measured = (other.nothing_nearer_than > 0.0f);

            if (is_other_measured        == is_measured                      &&
                other.is_depth_unwritten == scene_comfort.is_depth_unwritten &&
                other.shape_key          == scene_comfort.shape_key)
            {
                *out_error_ptr = entry_path                                                         +
                                 ((is_measured)                      ? ".nothing_nearer_than"
                                : (scene_comfort.is_depth_unwritten) ? ".unwritten_depth"
                                                                     : ".shape")                    +
                                 ": the scene is said twice";

                goto end;
            }
        }

        {
            /* A number field: where its value goes, its name, and its maximum. A fraction of the picture width is at most 1. */
            struct NumberField
            {
                float*      destination_ptr;
                double      max_value;
                const char* name_ptr;
            };

            const NumberField field_array[] =
            {
                {&scene_comfort.convergence_distance, static_cast<double>(FLT_MAX), "convergence_distance"},
                {&scene_comfort.max_far_parallax,     1.0,                          "max_far_parallax"},
                {&scene_comfort.max_near_parallax,    1.0,                          "max_near_parallax"},
                {&scene_comfort.max_separation,       static_cast<double>(FLT_MAX), "max_separation"},
                {&scene_comfort.nothing_nearer_than,  static_cast<double>(FLT_MAX), "nothing_nearer_than"}
            };

            for (const auto& field : field_array)
            {
                const auto* number_ptr = entry.find_ptr(field.name_ptr);

                if (number_ptr != nullptr)
                {
                    const bool is_finite = (::isfinite(number_ptr->number_value) != 0);

                    if (number_ptr->type         != Utils::Json::JsonValueType::NUMBER ||
                        is_finite                == false                              ||
                        number_ptr->number_value <= 0.0                                ||
                        number_ptr->number_value >  field.max_value)
                    {
                        *out_error_ptr = entry_path + "." + field.name_ptr + ": expected a number above zero (and up to " + std::to_string(field.max_value) + ")";

                        goto end;
                    }

                    *field.destination_ptr = static_cast<float>(number_ptr->number_value);
                }
            }
        }

        if (scene_comfort.balances_convergence        &&
            scene_comfort.convergence_distance > 0.0f)
        {
            *out_error_ptr = entry_path +
                             ": balance_convergence and convergence_distance cannot be used together";

            goto end;
        }

        out_override_vec_ptr->push_back(scene_comfort);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_screen_parallax(const Utils::Json::JsonValue& in_value,
                                                           const std::string&            in_path,
                                                           ScreenParallaxSettings*       out_screen_parallax_ptr,
                                                           std::string*                  out_error_ptr)
{
    /* An angle of view of 180 degrees or more cannot form a picture, so it is refused. */
    constexpr double MAX_FIELD_OF_VIEW_DEGREES = 180.0;

    bool result = false;

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path + ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"convergence_distance", "field_of_view_degrees"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    {
        const auto* distance_ptr = in_value.find_ptr("convergence_distance");
        const auto* fov_ptr      = in_value.find_ptr("field_of_view_degrees");

        /* The distance is required, because for pre-transformed vertices there is no other way to find it. */
        if (distance_ptr == nullptr)
        {
            *out_error_ptr = in_path + ".convergence_distance is missing";

            goto end;
        }

        bool is_distance_valid = false;

        if (distance_ptr->type == Utils::Json::JsonValueType::NUMBER)
        {
            const bool is_distance_finite = (::isfinite(distance_ptr->number_value) != 0);

            is_distance_valid = (is_distance_finite &&
                                 distance_ptr->number_value > 0.0);
        }

        if (is_distance_valid == false)
        {
            *out_error_ptr = in_path + ".convergence_distance: expected a number above zero (the distance at which the eyes converge, in the "
                                       "units of the camera of the application)";

            goto end;
        }

        out_screen_parallax_ptr->convergence_distance = static_cast<float>(distance_ptr->number_value);

        if (fov_ptr != nullptr)
        {
            bool is_fov_valid = false;

            if (fov_ptr->type == Utils::Json::JsonValueType::NUMBER)
            {
                const bool is_fov_finite = (::isfinite(fov_ptr->number_value) != 0);

                is_fov_valid = (is_fov_finite                                         &&
                                fov_ptr->number_value > 0.0                           &&
                                fov_ptr->number_value < MAX_FIELD_OF_VIEW_DEGREES);
            }

            if (is_fov_valid == false)
            {
                *out_error_ptr = in_path + ".field_of_view_degrees: expected a number above zero and below 180 (the angle of view of the width of the picture)";

                goto end;
            }

            out_screen_parallax_ptr->field_of_view_degrees = static_cast<float>(fov_ptr->number_value);
        }

        out_screen_parallax_ptr->is_enabled = true;
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_sha256(const Utils::Json::JsonValue& in_object,
                                                  const std::string&            in_path,
                                                  const std::string&            in_key,
                                                  std::string*                  out_hash_hex_ptr,
                                                  std::string*                  out_error_ptr)
{
    bool              result    = false;
    const auto* const value_ptr = in_object.find_ptr(in_key);

    if (value_ptr != nullptr)
    {
        *out_hash_hex_ptr = value_ptr->string_value;
        result            = Utils::Files::Sha256::is_hash_hex(*out_hash_hex_ptr);
    }

    if (result == false)
    {
        *out_error_ptr = in_path                                                       +
                         "."                                                           +
                         in_key                                                        +
                         ": expected a SHA-256 of 64 lower-case hexadecimal characters";
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_shader_binding(const Utils::Json::JsonValue& in_value,
                                                          const std::string&            in_path,
                                                          const ShaderBindingKind&      in_kind,
                                                          ShaderBinding*                out_binding_ptr,
                                                          std::string*                  out_error_ptr)
{
    constexpr uint32_t N_REGISTERS = 1;

    bool result = false;

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path +
                         ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"binding", "register"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    result = parse_shader_register(in_value,
                                   in_path,
                                   in_kind,
                                   N_REGISTERS,
                                   out_binding_ptr,
                                   out_error_ptr);

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_shader_component(const Utils::Json::JsonValue& in_value,
                                                            const std::string&            in_path,
                                                            uint32_t*                     out_component_ptr,
                                                            std::string*                  out_error_ptr)
{
    static const std::string COMPONENT_NAMES = "xyzw";

    const size_t n_component = (in_value.string_value.size() == 1) ? COMPONENT_NAMES.find(in_value.string_value)
                                                                   : std::string::npos;
    const bool   result      = (n_component != std::string::npos);

    if (result)
    {
        *out_component_ptr = static_cast<uint32_t>(n_component);
    }
    else
    {
        *out_error_ptr = in_path +
                         ": expected \"x\", \"y\", \"z\" or \"w\"";
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_shader_components(const Utils::Json::JsonValue& in_array,
                                                             const std::string&            in_path,
                                                             std::vector<uint32_t>*        out_component_vec_ptr,
                                                             std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_array.type != Utils::Json::JsonValueType::ARRAY ||
        in_array.item_vec.empty() )
    {
        *out_error_ptr = in_path +
                         ": expected an array that has at least one component";

        goto end;
    }

    for (const auto& component_value : in_array.item_vec)
    {
        uint32_t component = 0;

        if (parse_shader_component(component_value,
                                   in_path,
                                  &component,
                                   out_error_ptr) == false)
        {
            goto end;
        }

        out_component_vec_ptr->push_back(component);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_shader_edit(const Utils::Json::JsonValue& in_value,
                                                       const std::string&            in_path,
                                                       ShaderEdit*                   out_edit_ptr,
                                                       std::string*                  out_error_ptr)
{
    const auto*       at_word_ptr  = in_value.find_ptr("at_word");
    const std::string at_word_path = in_path +
                                     ".at_word";
    const auto*       expect_ptr   = in_value.find_ptr("expect");
    const std::string expect_path  = in_path +
                                     ".expect";
    const auto*       note_ptr     = in_value.find_ptr("note");
    const auto*       op_ptr       = in_value.find_ptr("op");
    bool              result       = false;
    const auto*       words_ptr    = in_value.find_ptr("words");
    const std::string words_path   = in_path +
                                     ".words";

    *out_edit_ptr = ShaderEdit();

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path +
                         ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"at_word", "expect", "note", "op", "words"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (at_word_ptr == nullptr ||
        note_ptr    == nullptr ||
        op_ptr      == nullptr ||
        words_ptr   == nullptr)
    {
        *out_error_ptr = in_path +
                         ": at_word, note, op and words are all needed";

        goto end;
    }

    if (op_ptr->type          != Utils::Json::JsonValueType::STRING ||
        (op_ptr->string_value != "insert"                           &&
         op_ptr->string_value != "replace") )
    {
        *out_error_ptr = in_path +
                         ".op: expected \"insert\" or \"replace\"";

        goto end;
    }

    /* Nobody can read what the words do. */
    if (note_ptr->type != Utils::Json::JsonValueType::STRING ||
        note_ptr->string_value.empty() )
    {
        *out_error_ptr = in_path +
                         ".note: expected a text that says what the words do";

        goto end;
    }

    if (parse_unsigned(*at_word_ptr,
                       at_word_path,
                      &out_edit_ptr->position,
                       out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_shader_words(*words_ptr,
                           words_path,
                          &out_edit_ptr->word_vec,
                           out_error_ptr) == false)
    {
        goto end;
    }

    if (op_ptr->string_value == "insert")
    {
        out_edit_ptr->kind = ShaderEditKind::INSERT;

        if (expect_ptr != nullptr)
        {
            *out_error_ptr = expect_path +
                             ": only replace has it";

            goto end;
        }

        if (out_edit_ptr->word_vec.empty() )
        {
            *out_error_ptr = words_path +
                             ": the list is empty, so nothing would be inserted";

            goto end;
        }
    }
    else
    {
        out_edit_ptr->kind = ShaderEditKind::REPLACE;

        if (expect_ptr == nullptr)
        {
            *out_error_ptr = expect_path +
                             " is missing (the words that are replaced)";

            goto end;
        }

        if (parse_shader_words(*expect_ptr,
                               expect_path,
                              &out_edit_ptr->expected_word_vec,
                               out_error_ptr) == false)
        {
            goto end;
        }

        if (out_edit_ptr->expected_word_vec.empty() )
        {
            *out_error_ptr = expect_path +
                             ": the list is empty, so nothing would be replaced";

            goto end;
        }
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_shader_edit_set(const Utils::Json::JsonValue& in_value,
                                                           const std::string&            in_path,
                                                           ShaderEditSet*                out_edit_set_ptr,
                                                           std::string*                  out_error_ptr)
{
    const auto*       eye_shift_ptr           = in_value.find_ptr("eye_shift");
    const std::string eye_shift_path          = in_path +
                                                ".eye_shift";
    const auto*       format_ptr              = in_value.find_ptr("format");
    bool              has_edited_pixel_shader = false;
    bool              has_limit_input         = false;
    bool              has_shift_input         = false;
    const auto*       near_limit_ptr          = in_value.find_ptr("near_parallax_limit");
    const auto*       pixel_eye_shift_ptr     = in_value.find_ptr("pixel_eye_shift");
    const std::string pixel_eye_shift_path    = in_path +
                                                ".pixel_eye_shift";
    const auto*       pixel_shaders_ptr       = in_value.find_ptr("pixel_shaders");
    const std::string pixel_shaders_path      = in_path +
                                                ".pixel_shaders";
    bool              result                  = false;
    const auto*       shaders_ptr             = in_value.find_ptr("shaders");
    const std::string shaders_path            = in_path +
                                                ".shaders";

    *out_edit_set_ptr = ShaderEditSet();

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path +
                         ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"eye_shift", "format", "near_parallax_limit", "pixel_eye_shift", "pixel_shaders", "shaders"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (eye_shift_ptr == nullptr ||
        format_ptr    == nullptr ||
        shaders_ptr   == nullptr)
    {
        *out_error_ptr = in_path +
                         ": eye_shift, format and shaders are all needed";

        goto end;
    }

    if (format_ptr->type         != Utils::Json::JsonValueType::STRING ||
        format_ptr->string_value != "d3d9_bytecode")
    {
        *out_error_ptr = in_path +
                         ".format: expected \"d3d9_bytecode\"";

        goto end;
    }

    out_edit_set_ptr->format = ShaderFormat::D3D9_BYTECODE;

    if (parse_shader_binding(*eye_shift_ptr,
                             eye_shift_path,
                             ShaderBindingKind::VS_FLOAT_CONSTANT,
                            &out_edit_set_ptr->eye_shift_binding,
                             out_error_ptr) == false)
    {
        goto end;
    }

    if (near_limit_ptr != nullptr)
    {
        if (parse_near_parallax_limit(*near_limit_ptr,
                                      in_path + ".near_parallax_limit",
                                      out_edit_set_ptr->eye_shift_binding,
                                     &out_edit_set_ptr->near_parallax_limit,
                                      out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (pixel_shaders_ptr != nullptr)
    {
        if (parse_pixel_shaders(*pixel_shaders_ptr,
                                pixel_shaders_path,
                               &out_edit_set_ptr->pixel_shader_vec,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    for (const auto& pixel_shader : out_edit_set_ptr->pixel_shader_vec)
    {
        has_edited_pixel_shader |= (pixel_shader.edit_vec.empty() == false);
    }

    if (has_edited_pixel_shader != (pixel_eye_shift_ptr != nullptr) )
    {
        *out_error_ptr = pixel_eye_shift_path +
                         ": a list with an edited pixel shader needs it, and no other has it";

        goto end;
    }

    if (pixel_eye_shift_ptr != nullptr)
    {
        if (parse_shader_binding(*pixel_eye_shift_ptr,
                                 pixel_eye_shift_path,
                                 ShaderBindingKind::PS_FLOAT_CONSTANT,
                                &out_edit_set_ptr->pixel_eye_shift_binding,
                                 out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (shaders_ptr->type != Utils::Json::JsonValueType::ARRAY ||
        shaders_ptr->item_vec.empty() )
    {
        *out_error_ptr = shaders_path +
                         ": expected an array that has at least one shader";

        goto end;
    }

    for (size_t n_shader = 0;
                n_shader < shaders_ptr->item_vec.size();
              ++n_shader)
    {
        EditedShader      shader;
        const std::string shader_path  = shaders_path             +
                                         "["                      +
                                         std::to_string(n_shader) +
                                         "]";
        const auto&       shader_value = shaders_ptr->item_vec.at(n_shader);

        if (parse_edited_shader(shader_value,
                                shader_path,
                               &shader,
                                out_edit_set_ptr,
                                out_error_ptr) == false)
        {
            goto end;
        }

        for (const auto& other_shader : out_edit_set_ptr->shader_vec)
        {
            if (other_shader.code_hash == shader.code_hash)
            {
                *out_error_ptr = shader_path +
                                 ".hash: the shader is in the list already";

                goto end;
            }
        }

        /* A draw with a pixel shader that is not in the list of the section would stop the application. */
        for (const auto& pixel_shader_shift : shader.pixel_shader_shift_map)
        {
            const bool is_listed = (out_edit_set_ptr->pixel_shader_vec.empty()                                                  ||
                                    ShaderBytecodePatcher::find_pixel_shader_ptr(*out_edit_set_ptr,
                                                                                 pixel_shader_shift.first) != nullptr);

            if (is_listed == false)
            {
                *out_error_ptr = shader_path                                          +
                                 ".pixel_shaders: a pixel shader is not in the list " +
                                 pixel_shaders_path;

                goto end;
            }
        }

        out_edit_set_ptr->shader_vec.push_back(shader);
    }

    /* The shift is written for each draw, so a changed input there would be lost. */
    for (const auto& pixel_shader : out_edit_set_ptr->pixel_shader_vec)
    {
        if (has_edited_pixel_shader)
        {
            has_shift_input |= has_resolution_input(pixel_shader.resolution_input_vec,
                                                    out_edit_set_ptr->pixel_eye_shift_binding);
        }
    }

    for (const auto& shader : out_edit_set_ptr->shader_vec)
    {
        has_shift_input |= has_resolution_input(shader.resolution_input_vec,
                                                out_edit_set_ptr->eye_shift_binding);

        if (shader.limits_near_parallax)
        {
            has_limit_input |= has_resolution_input(shader.resolution_input_vec,
                                                    out_edit_set_ptr->near_parallax_limit.binding);
        }
    }

    if (has_limit_input)
    {
        *out_error_ptr = in_path +
                         ": the resolution_inputs of a shader have the register that the near_parallax_limit is in";

        goto end;
    }

    if (has_shift_input)
    {
        *out_error_ptr = in_path +
                         ": the resolution_inputs of a shader have the register that the shift is in";

        goto end;
    }

    out_edit_set_ptr->is_enabled = true;
    result                       = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_shader_edits(const Utils::Json::JsonValue& in_array,
                                                        const std::string&            in_path,
                                                        std::vector<ShaderEdit>*      out_edit_vec_ptr,
                                                        std::string*                  out_error_ptr)
{
    bool result = false;

    out_edit_vec_ptr->clear();

    if (in_array.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path +
                         ": expected an array";

        goto end;
    }

    for (size_t n_edit = 0;
                n_edit < in_array.item_vec.size();
              ++n_edit)
    {
        ShaderEdit        edit;
        const std::string edit_path  = in_path                +
                                       "["                    +
                                       std::to_string(n_edit) +
                                       "]";
        const auto&       edit_value = in_array.item_vec.at(n_edit);

        if (parse_shader_edit(edit_value,
                              edit_path,
                             &edit,
                              out_error_ptr) == false)
        {
            goto end;
        }

        if (out_edit_vec_ptr->empty() == false)
        {
            const ShaderEdit& previous_edit         = out_edit_vec_ptr->back();
            const uint64_t    previous_end_position = static_cast<uint64_t>(previous_edit.position) + previous_edit.expected_word_vec.size();

            if (edit.position <= previous_edit.position ||
                edit.position <  previous_end_position)
            {
                *out_error_ptr = edit_path +
                                 ".at_word: the edits must be in ascending order, and must not change the same word twice";

                goto end;
            }
        }

        out_edit_vec_ptr->push_back(edit);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_shader_matrix(const Utils::Json::JsonValue&                       in_value,
                                                         const std::string&                                  in_path,
                                                         const uint64_t&                                     in_shader_hash,
                                                         const ShaderBinding&                                in_eye_shift_binding,
                                                         Analysis::APIDumpAnalysis::ShaderPositionMatrixMap* inout_matrix_map_ptr,
                                                         std::string*                                        out_error_ptr)
{
    constexpr uint32_t N_REGISTERS = Analysis::APIDumpAnalysis::DrawMeasurer::N_MATRIX_CONSTANTS;

    ShaderBinding                                   binding;
    const auto*                                     layout_ptr = in_value.find_ptr("layout");
    Analysis::APIDumpAnalysis::ShaderPositionMatrix matrix;
    bool                                            result     = false;

    if (in_value.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path +
                         ": expected an object";

        goto end;
    }

    if (check_keys(in_value,
                   {"binding", "layout", "register"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (layout_ptr == nullptr)
    {
        *out_error_ptr = in_path +
                         ": binding, layout and register are all needed";

        goto end;
    }

    if (layout_ptr->type         != Utils::Json::JsonValueType::STRING ||
        layout_ptr->string_value != "rows")
    {
        *out_error_ptr = in_path +
                         ".layout: expected \"rows\"";

        goto end;
    }

    if (parse_shader_register(in_value,
                              in_path,
                              ShaderBindingKind::VS_FLOAT_CONSTANT,
                              N_REGISTERS,
                             &binding,
                              out_error_ptr) == false)
    {
        goto end;
    }

    if (in_eye_shift_binding.index >= binding.index               &&
        in_eye_shift_binding.index <  binding.index + N_REGISTERS)
    {
        *out_error_ptr = in_path +
                         ".register: the matrix has the register of the eye shift";

        goto end;
    }

    matrix.first_constant = binding.index;
    matrix.layout         = Analysis::APIDumpAnalysis::ShaderMatrixLayout::ROWS;

    (*inout_matrix_map_ptr)[in_shader_hash] = matrix;

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_shader_register(const Utils::Json::JsonValue& in_value,
                                                           const std::string&            in_path,
                                                           const ShaderBindingKind&      in_kind,
                                                           const uint32_t&               in_n_registers,
                                                           ShaderBinding*                out_binding_ptr,
                                                           std::string*                  out_error_ptr)
{
    /* Of the hardware of Direct3D 9, for shader model 3. */
    constexpr uint32_t N_PS_FLOAT_CONSTANTS = 224;
    constexpr uint32_t N_VS_FLOAT_CONSTANTS = 256;

    const bool        is_of_pixel_shader = (in_kind == ShaderBindingKind::PS_FLOAT_CONSTANT);
    const std::string binding_name       = (is_of_pixel_shader) ? "ps_float_constant"
                                                                : "vs_float_constant";
    const auto*       binding_ptr        = in_value.find_ptr("binding");
    const uint32_t    n_constants        = (is_of_pixel_shader) ? N_PS_FLOAT_CONSTANTS
                                                                : N_VS_FLOAT_CONSTANTS;
    const auto*       register_ptr       = in_value.find_ptr("register");
    const std::string register_path      = in_path +
                                           ".register";
    bool              result             = false;
    const std::string shader_name        = (is_of_pixel_shader) ? "a pixel shader"
                                                                : "a vertex shader";

    *out_binding_ptr = ShaderBinding();

    if (binding_ptr  == nullptr ||
        register_ptr == nullptr)
    {
        *out_error_ptr = in_path +
                         ": binding and register are both needed";

        goto end;
    }

    if (binding_ptr->type         != Utils::Json::JsonValueType::STRING ||
        binding_ptr->string_value != binding_name)
    {
        *out_error_ptr = in_path                 +
                         ".binding: expected \"" +
                         binding_name            +
                         "\"";

        goto end;
    }

    if (parse_unsigned(*register_ptr,
                       register_path,
                      &out_binding_ptr->index,
                       out_error_ptr) == false)
    {
        goto end;
    }

    if (out_binding_ptr->index > n_constants - in_n_registers)
    {
        *out_error_ptr = register_path                    +
                         ": "                             +
                         shader_name                      +
                         " has the float constants 0 to " +
                         std::to_string(n_constants - 1)  +
                         ", and "                         +
                         std::to_string(in_n_registers)   +
                         " are needed";

        goto end;
    }

    out_binding_ptr->kind = in_kind;
    result                = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_shader_words(const Utils::Json::JsonValue& in_array,
                                                        const std::string&            in_path,
                                                        std::vector<uint32_t>*        out_word_vec_ptr,
                                                        std::string*                  out_error_ptr)
{
    constexpr int    HEX_BASE     = 16;
    constexpr size_t N_HEX_DIGITS = 8;

    bool result = false;

    out_word_vec_ptr->clear();

    if (in_array.type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = in_path +
                         ": expected an array of words such as \"800F000B\"";

        goto end;
    }

    for (size_t n_word = 0;
                n_word < in_array.item_vec.size();
              ++n_word)
    {
        const auto& item     = in_array.item_vec.at(n_word);
        bool        is_valid = (item.type                == Utils::Json::JsonValueType::STRING &&
                                item.string_value.size() == N_HEX_DIGITS);

        for (const char& character : item.string_value)
        {
            const int is_hex_digit = ::isxdigit(static_cast<unsigned char>(character) );

            is_valid = (is_valid          &&
                        is_hex_digit != 0);
        }

        if (is_valid == false)
        {
            *out_error_ptr = in_path                                       +
                             "["                                           +
                             std::to_string(n_word)                        +
                             "]: expected a word such as \"800F000B\"";

            goto end;
        }

        const uint32_t word = static_cast<uint32_t>(::strtoul(item.string_value.c_str(),
                                                              nullptr,
                                                              HEX_BASE) );

        out_word_vec_ptr->push_back(word);
    }

    result = true;

end:
    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_state(const Utils::Json::JsonValue& in_value,
                                                 const std::string&            in_path,
                                                 const CallDescriptor&         in_call,
                                                 uint32_t*                     out_state_ptr,
                                                 std::string*                  out_error_ptr)
{
    struct StateName
    {
        const char* name;
        uint32_t    value;
    };

    static const StateName D3D7_STATE_NAME_ARRAY[] =
    {
        {"D3DTRANSFORMSTATE_PROJECTION", Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_PROJECTION},
        {"D3DTRANSFORMSTATE_TEXTURE0",   Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_TEXTURE0},
        {"D3DTRANSFORMSTATE_TEXTURE1",   Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_TEXTURE1},
        {"D3DTRANSFORMSTATE_TEXTURE2",   Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_TEXTURE2},
        {"D3DTRANSFORMSTATE_TEXTURE3",   Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_TEXTURE3},
        {"D3DTRANSFORMSTATE_TEXTURE4",   Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_TEXTURE4},
        {"D3DTRANSFORMSTATE_TEXTURE5",   Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_TEXTURE5},
        {"D3DTRANSFORMSTATE_TEXTURE6",   Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_TEXTURE6},
        {"D3DTRANSFORMSTATE_TEXTURE7",   Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_TEXTURE7},
        {"D3DTRANSFORMSTATE_VIEW",       Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_VIEW},
        {"D3DTRANSFORMSTATE_WORLD",      Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_WORLD},
        {"D3DTRANSFORMSTATE_WORLD1",     Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_WORLD1},
        {"D3DTRANSFORMSTATE_WORLD2",     Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_WORLD2},
        {"D3DTRANSFORMSTATE_WORLD3",     Interception::Core::D3D7Utils::D3DTRANSFORMSTATE_WORLD3}
    };

    static const StateName D3D8_STATE_NAME_ARRAY[] =
    {
        {"D3DTS_PROJECTION", Interception::Hooks::D3D8::D3DTS_PROJECTION},
        {"D3DTS_TEXTURE0",   Interception::Hooks::D3D8::D3DTS_TEXTURE0},
        {"D3DTS_TEXTURE1",   Interception::Hooks::D3D8::D3DTS_TEXTURE1},
        {"D3DTS_TEXTURE2",   Interception::Hooks::D3D8::D3DTS_TEXTURE2},
        {"D3DTS_TEXTURE3",   Interception::Hooks::D3D8::D3DTS_TEXTURE3},
        {"D3DTS_TEXTURE4",   Interception::Hooks::D3D8::D3DTS_TEXTURE4},
        {"D3DTS_TEXTURE5",   Interception::Hooks::D3D8::D3DTS_TEXTURE5},
        {"D3DTS_TEXTURE6",   Interception::Hooks::D3D8::D3DTS_TEXTURE6},
        {"D3DTS_TEXTURE7",   Interception::Hooks::D3D8::D3DTS_TEXTURE7},
        {"D3DTS_VIEW",       Interception::Hooks::D3D8::D3DTS_VIEW},
        {"D3DTS_WORLD",      Interception::Hooks::D3D8::D3DTS_WORLD},
        {"D3DTS_WORLD1",     Interception::Hooks::D3D8::D3DTS_WORLD1},
        {"D3DTS_WORLD2",     Interception::Hooks::D3D8::D3DTS_WORLD2},
        {"D3DTS_WORLD3",     Interception::Hooks::D3D8::D3DTS_WORLD3}
    };

    bool result = false;

    if (in_value.type == Utils::Json::JsonValueType::NUMBER)
    {
        result = parse_unsigned(in_value,
                                in_path,
                                out_state_ptr,
                                out_error_ptr);
    }
    else
    if (in_value.type == Utils::Json::JsonValueType::STRING)
    {
        const bool       is_d3d7    = (in_call.api == RuleApi::D3D7);
        const StateName* name_array = (is_d3d7) ? D3D7_STATE_NAME_ARRAY
                                                : D3D8_STATE_NAME_ARRAY;
        const size_t     n_names    = (is_d3d7) ? sizeof(D3D7_STATE_NAME_ARRAY) / sizeof(D3D7_STATE_NAME_ARRAY[0])
                                                : sizeof(D3D8_STATE_NAME_ARRAY) / sizeof(D3D8_STATE_NAME_ARRAY[0]);

        for (size_t n_name = 0;
                    n_name < n_names;
                  ++n_name)
        {
            if (in_value.string_value == name_array[n_name].name)
            {
                *out_state_ptr = name_array[n_name].value;

                result = true;
            }
        }

        if (result == false)
        {
            *out_error_ptr = in_path + ": \"" + in_value.string_value + "\" is not a transform state";
        }
    }
    else
    {
        *out_error_ptr = in_path + ": expected a transform state such as \"D3DTS_VIEW\", or a number";
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_target_size(const Utils::Json::JsonValue& in_object,
                                                       const std::string&            in_path,
                                                       const EyeDrawMode&            in_draw_mode,
                                                       ResolutionMode*               out_mode_ptr,
                                                       std::string*                  out_error_ptr)
{
    const std::string key    = "target_size";
    bool              result = true;

    *out_mode_ptr = (in_draw_mode == EyeDrawMode::ONCE) ? ResolutionMode::FIXED
                                                        : ResolutionMode::FOLLOWS_PICTURE;

    if (in_object.find_ptr(key) != nullptr)
    {
        result = parse_resolution_mode(in_object,
                                       in_path,
                                       key,
                                       out_mode_ptr,
                                       out_error_ptr);
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_unsigned(const Utils::Json::JsonValue& in_value,
                                                    const std::string&            in_path,
                                                    uint32_t*                     out_value_ptr,
                                                    std::string*                  out_error_ptr)
{
    const double floor_value = ::floor(in_value.number_value);
    bool         result      = false;

    if (in_value.type         != Utils::Json::JsonValueType::NUMBER ||
        in_value.number_value <  0.0                                ||
        in_value.number_value >  static_cast<double>(UINT32_MAX)    ||
        in_value.number_value != floor_value)
    {
        *out_error_ptr = in_path + ": expected a whole number";
    }
    else
    {
        *out_value_ptr = static_cast<uint32_t>(in_value.number_value);

        result = true;
    }

    return result;
}

bool Analysis::Recipe::RecipeLoader::parse_when(const Utils::Json::JsonValue& in_when,
                                                const std::string&            in_path,
                                                const CallDescriptor&         in_call,
                                                MatrixRule*                   inout_rule_ptr,
                                                std::string*                  out_error_ptr)
{
    bool result = false;

    if (in_when.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path + ": expected an object";

        goto end;
    }

    if (check_keys(in_when,
                   {"matrix", "pass_keys", "shape_keys", "state"},
                   in_path,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (in_when.find_ptr("state") != nullptr)
    {
        ArgumentCondition condition;

        condition.argument_index = in_call.state_argument_index;

        if (parse_state(in_when.at("state"),
                        in_path + ".state",
                        in_call,
                       &condition.value,
                        out_error_ptr) == false)
        {
            goto end;
        }

        inout_rule_ptr->argument_condition_vec.push_back(condition);
    }

    if (in_when.find_ptr("matrix") != nullptr)
    {
        const auto& matrix = in_when.at("matrix");

        if (matrix.type          != Utils::Json::JsonValueType::STRING ||
            (matrix.string_value != "any"                              &&
             matrix.string_value != "orthographic"                     &&
             matrix.string_value != "perspective"))
        {
            *out_error_ptr = in_path + ".matrix: expected \"any\", \"orthographic\" or \"perspective\"";

            goto end;
        }

        if (matrix.string_value == "orthographic")
        {
            inout_rule_ptr->matrix_kind = MatrixKind::ORTHOGRAPHIC;
        }
        else
        if (matrix.string_value == "perspective")
        {
            inout_rule_ptr->matrix_kind = MatrixKind::PERSPECTIVE;
        }
    }

    if (in_when.find_ptr("pass_keys") != nullptr)
    {
        if (parse_hex_key_array(in_when.at("pass_keys"),
                                in_path + ".pass_keys",
                               &inout_rule_ptr->pass_key_vec,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    if (in_when.find_ptr("shape_keys") != nullptr)
    {
        if (parse_hex_key_array(in_when.at("shape_keys"),
                                in_path + ".shape_keys",
                               &inout_rule_ptr->shape_key_vec,
                                out_error_ptr) == false)
        {
            goto end;
        }
    }

    result = true;

end:
    return result;
}
