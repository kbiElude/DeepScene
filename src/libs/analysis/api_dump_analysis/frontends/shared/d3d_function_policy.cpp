/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The groups and their reasons are what matters. The tables are maintained by hand.
 */
#include "analysis/api_dump_analysis/frontends/shared/d3d_function_policy.h"

#include "analysis/api_dump_analysis/frontends/shared/function_policy_reason_table.h"
#include <iterator>

const char* Analysis::APIDumpAnalysis::Frontends::D3DFunctionPolicy::get_unsupported_reason_ptr(const APIInterceptor::APIFunction& in_function)
{
    static constexpr char PALETTES[]     = "makes or changes a palette, which gives the colors of the pixels of a texture, and the front end follows no palette";
    static constexpr char PATCHES[]      = "draws or deletes a patch, whose triangles the driver makes, and the front end does not follow them";
    static constexpr char STATE_BLOCKS[] = "records or plays back state blocks, which are calls that the front end does not follow";

    /* Sorted by name. */
    static const FunctionPolicyReasonTable::Entry unsupported_entry_array[] =
    {
        {"BeginStateBlock",           STATE_BLOCKS},
        {"CreateAdditionalSwapChain", "makes a swap chain, whose frames the front end does not follow"},
        {"CreateStateBlock",          STATE_BLOCKS},
        {"DeletePatch",               PATCHES},
        {"DrawRectPatch",             PATCHES},
        {"DrawTriPatch",              PATCHES},
        {"EndStateBlock",             STATE_BLOCKS},
        {"MultiplyTransform",         "multiplies a transform into the current one, and the front end follows only the matrices that are set"},
        {"ProcessVertices",           "transforms vertices into a buffer, which is then in no call of the workload"},
        {"RegisterSoftwareDevice",    "adds a rasterizer that the workload does not carry"},
        {"SetCurrentTexturePalette",  PALETTES},
        {"SetPaletteEntries",         PALETTES}
    };

    return FunctionPolicyReasonTable::find_reason_ptr(unsupported_entry_array,
                                                      std::size(unsupported_entry_array),
                                                      in_function);
}

bool Analysis::APIDumpAnalysis::Frontends::D3DFunctionPolicy::is_left_out_by_design(const APIInterceptor::APIFunction& in_function)
{
    static constexpr char DISPLAY_ONLY[]     = "only changes how the display shows the screen, and no surface";
    static constexpr char DRIVER_HINT[]      = "is a hint of where the driver keeps a resource, and changes no content";
    static constexpr char PRIVATE_DATA[]     = "is data that the application keeps for itself";
    static constexpr char STORED_ELSEWHERE[] = "is not where the data of what the application writes is stored: it is with the Unlock that follows";

    /* Sorted by name. */
    static const FunctionPolicyReasonTable::Entry left_out_entry_array[] =
    {
        {"AddDirtyBox",          "tells the driver which part of a managed texture changed, and its data is with the Unlock"},
        {"AddDirtyRect",         "tells the driver which part of a managed texture changed, and its data is with the Unlock"},
        {"AddRef",               "counts references to an object"},
        {"BeginScene",           "brackets the calls of a frame, and writes nothing"},
        {"EndScene",             "brackets the calls of a frame, and writes nothing"},
        {"FreePrivateData",      PRIVATE_DATA},
        {"Lock",                 STORED_ELSEWHERE},
        {"LockBox",              STORED_ELSEWHERE},
        {"LockRect",             STORED_ELSEWHERE},
        {"PreLoad",              DRIVER_HINT},
        {"QueryInterface",       "asks for another interface of an object, which the front end follows by the pointer that the call returns"},
        {"SetClipPlane",         "cuts the geometry with a plane, and writes the same surface"},
        {"SetClipStatus",        "is a record of the extents that the application keeps, and writes nothing"},
        {"SetCursorPosition",    DISPLAY_ONLY},
        {"SetCursorProperties",  DISPLAY_ONLY},
        {"SetGammaRamp",         DISPLAY_ONLY},
        {"SetLOD",               DRIVER_HINT},
        {"SetMaterial",          "changes how a draw looks, and not which surface it writes"},
        {"SetPriority",          DRIVER_HINT},
        {"SetPrivateData",       PRIVATE_DATA},
        {"ShowCursor",           DISPLAY_ONLY},
        {"TestCooperativeLevel", "asks whether the device can be used, and changes nothing"},
        {"ValidateDevice",       "asks whether a draw can be made, and changes nothing"}
    };

    const char* reason_ptr = FunctionPolicyReasonTable::find_reason_ptr(left_out_entry_array,
                                                                        std::size(left_out_entry_array),
                                                                        in_function);

    return (reason_ptr != nullptr ||
            FunctionPolicyReasonTable::is_query(in_function) );
}
