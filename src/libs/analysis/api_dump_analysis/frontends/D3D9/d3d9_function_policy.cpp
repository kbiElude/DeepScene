/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The groups and their reasons are what matters. The tables are maintained by hand.
 */
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_function_policy.h"

#include "analysis/api_dump_analysis/frontends/shared/d3d_function_policy.h"
#include "analysis/api_dump_analysis/frontends/shared/function_policy_reason_table.h"
#include <iterator>

const char* Analysis::APIDumpAnalysis::Frontends::D3D9FunctionPolicy::get_unsupported_reason_ptr(const APIInterceptor::APIFunction& in_function)
{
    static constexpr char GDI[]           = "lets the application draw into a surface with GDI, and what it draws is in no call of the workload";
    static constexpr char SCREEN_COPIES[] = "copies the screen into a surface, with what no call of the workload made";
    static constexpr char STATE_BLOCKS[]  = "records or plays back state blocks, which are calls that the front end does not follow";

    /* The functions that are in Direct3D 9 only, or that only its front end does not follow. Sorted by name. */
    static const FunctionPolicyReasonTable::Entry unsupported_entry_array[] =
    {
        {"GetFrontBufferData",            SCREEN_COPIES},
        {"IDirect3DStateBlock9::Apply",   STATE_BLOCKS},
        {"IDirect3DStateBlock9::Capture", STATE_BLOCKS},
        {"IDirect3DSurface9::GetDC",      GDI},
        {"IDirect3DSurface9::ReleaseDC",  GDI},
        {"IDirect3DSwapChain9::Present",  "presents a swap chain, whose frames the front end does not follow"},
        {"IDirect3DVolume9::UnlockBox",   "writes the texels of a level of a volume texture, and the front end follows only what is written through the texture"}
    };

    const char* reason_ptr = FunctionPolicyReasonTable::find_reason_ptr(unsupported_entry_array,
                                                                        std::size(unsupported_entry_array),
                                                                        in_function);

    return (reason_ptr != nullptr) ? reason_ptr
                                   : D3DFunctionPolicy::get_unsupported_reason_ptr(in_function);
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9FunctionPolicy::is_left_out_by_design(const APIInterceptor::APIFunction& in_function)
{
    static constexpr char LOOKS_ONLY[]       = "changes how a draw looks, and not which surface it writes";
    static constexpr char QUERIES[]          = "asks the driver about its work, and writes nothing";
    static constexpr char SHADER_CONSTANTS[] = "sets numbers that a shader reads. They change where and how a draw appears, and not which surface it writes";

    /* The functions that are in Direct3D 9 only. Sorted by name. */
    static const FunctionPolicyReasonTable::Entry left_out_entry_array[] =
    {
        {"CreateQuery",                 QUERIES},
        {"Direct3DCreate9",             "makes the object that the later calls name"},
        {"EvictManagedResources",       "is a hint of where the driver keeps a resource, and changes no content"},
        {"GenerateMipSubLevels",        "makes the smaller levels of a texture from the largest one, which the front end follows"},
        {"IDirect3DQuery9::Issue",      QUERIES},
        {"SetAutoGenFilterType",        LOOKS_ONLY},
        {"SetDialogBoxMode",            "only changes how the display shows the screen, and no surface"},
        {"SetNPatchMode",               LOOKS_ONLY},
        {"SetPixelShaderConstantB",     SHADER_CONSTANTS},
        {"SetPixelShaderConstantF",     SHADER_CONSTANTS},
        {"SetPixelShaderConstantI",     SHADER_CONSTANTS},
        {"SetSoftwareVertexProcessing", "says who processes the vertices, and not what is drawn"},
        {"SetVertexShaderConstantB",    SHADER_CONSTANTS},
        {"SetVertexShaderConstantF",    SHADER_CONSTANTS},
        {"SetVertexShaderConstantI",    SHADER_CONSTANTS}
    };

    const char* reason_ptr = FunctionPolicyReasonTable::find_reason_ptr(left_out_entry_array,
                                                                        std::size(left_out_entry_array),
                                                                        in_function);

    return (reason_ptr != nullptr ||
            D3DFunctionPolicy::is_left_out_by_design(in_function) );
}
