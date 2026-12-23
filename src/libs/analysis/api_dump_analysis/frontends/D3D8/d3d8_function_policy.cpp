/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The groups and their reasons are what matters. The tables are maintained by hand.
 */
#include "analysis/api_dump_analysis/frontends/D3D8/d3d8_function_policy.h"

#include "analysis/api_dump_analysis/frontends/shared/d3d_function_policy.h"
#include "analysis/api_dump_analysis/frontends/shared/function_policy_reason_table.h"
#include <iterator>

const char* Analysis::APIDumpAnalysis::Frontends::D3D8FunctionPolicy::get_unsupported_reason_ptr(const APIInterceptor::APIFunction& in_function)
{
    static constexpr char SHADER_CONSTANTS[] = "sets constants that shaders read, which can be the matrices that a replay for the other eye has to change, and the front end follows no constant";
    static constexpr char STATE_BLOCKS[]     = "records or plays back state blocks, which are calls that the front end does not follow";
    static constexpr char VOLUME_WRITES[]    = "writes the texels of a volume, which the front end does not follow";

    /* The functions that are in Direct3D 8 only, or that only its front end does not follow. Sorted by name. */
    static const FunctionPolicyReasonTable::Entry unsupported_entry_array[] =
    {
        {"ApplyStateBlock",                    STATE_BLOCKS},
        {"CaptureStateBlock",                  STATE_BLOCKS},
        {"DeleteStateBlock",                   STATE_BLOCKS},
        {"GetFrontBuffer",                     "copies the screen into a surface, with what no call of the workload made"},
        {"IDirect3DSwapChain8::Present",       "presents a swap chain, whose frames the front end does not follow"},
        {"IDirect3DVolume8::UnlockBox",        VOLUME_WRITES},
        {"IDirect3DVolumeTexture8::UnlockBox", VOLUME_WRITES},
        {"SetPixelShaderConstant",             SHADER_CONSTANTS},
        {"SetVertexShaderConstant",            SHADER_CONSTANTS}
    };

    const char* reason_ptr = FunctionPolicyReasonTable::find_reason_ptr(unsupported_entry_array,
                                                                        std::size(unsupported_entry_array),
                                                                        in_function);

    return (reason_ptr != nullptr) ? reason_ptr
                                   : D3DFunctionPolicy::get_unsupported_reason_ptr(in_function);
}

bool Analysis::APIDumpAnalysis::Frontends::D3D8FunctionPolicy::is_left_out_by_design(const APIInterceptor::APIFunction& in_function)
{
    /* The functions that are in Direct3D 8 only. Sorted by name. */
    static const FunctionPolicyReasonTable::Entry left_out_entry_array[] =
    {
        {"Direct3DCreate8",             "makes the object that the later calls name"},
        {"ResourceManagerDiscardBytes", "is a hint of where the driver keeps a resource, and changes no content"}
    };

    const char* reason_ptr = FunctionPolicyReasonTable::find_reason_ptr(left_out_entry_array,
                                                                        std::size(left_out_entry_array),
                                                                        in_function);

    return (reason_ptr != nullptr ||
            D3DFunctionPolicy::is_left_out_by_design(in_function) );
}
