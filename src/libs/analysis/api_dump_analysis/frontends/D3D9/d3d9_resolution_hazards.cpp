/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_analysis/frontends/D3D9/d3d9_resolution_hazards.h"

#include "analysis/api_dump_analysis/frontends/shared/fixed_function_vertex_format.h"
#include "interception/hooks/D3D9/types.h"

bool Analysis::APIDumpAnalysis::Frontends::D3D9ResolutionHazards::classify(const APIInterceptor::APIFunction&         in_function,
                                                                           const uint32_t&                            in_n_arguments,
                                                                           const APIInterceptor::APIFunctionArgument* in_arguments_ptr,
                                                                           ResolutionHazard*                          out_hazard_ptr)
{
    /* What decides is the first argument after the object: the number of rectangles, the render state or the format of the vertices. */
    constexpr uint32_t VALUE_ARGUMENT_INDEX = 1;

    bool result = true;

    switch (in_function)
    {
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CLEAR:
        {
            *out_hazard_ptr = ResolutionHazard::CLEARS_WITH_RECTANGLES;
            result          = (in_n_arguments > VALUE_ARGUMENT_INDEX                      &&
                               in_arguments_ptr[VALUE_ARGUMENT_INDEX].get_u32()      != 0);

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_COLORFILL:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATESURFACE:
        {
            *out_hazard_ptr = ResolutionHazard::COPIES_WITH_RECTANGLES;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEPIXELSHADER:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_CREATEVERTEXSHADER:
        {
            *out_hazard_ptr = ResolutionHazard::SHADER_CREATIONS;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGETDATA:
        {
            *out_hazard_ptr = ResolutionHazard::PIXEL_READBACKS;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETVIEWPORT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DSURFACE9_GETDESC:
        {
            *out_hazard_ptr = ResolutionHazard::SIZE_QUERIES;

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETFVF:
        {
            *out_hazard_ptr = ResolutionHazard::SCREEN_SPACE_VERTICES;
            result          = (in_n_arguments > VALUE_ARGUMENT_INDEX                                                           &&
                               FixedFunctionVertexFormat::is_pre_transformed(in_arguments_ptr[VALUE_ARGUMENT_INDEX].get_u32() ) );

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETRENDERSTATE:
        {
            *out_hazard_ptr = ResolutionHazard::POINT_SIZE_STATES;
            result          = (in_n_arguments > VALUE_ARGUMENT_INDEX                                      &&
                               is_point_size_state(in_arguments_ptr[VALUE_ARGUMENT_INDEX].get_u32() ) );

            break;
        }

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_SETSCISSORRECT:
        {
            *out_hazard_ptr = ResolutionHazard::SCISSOR_BOXES;

            break;
        }

        default:
        {
            result = false;

            break;
        }
    }

    return result;
}

bool Analysis::APIDumpAnalysis::Frontends::D3D9ResolutionHazards::is_point_size_state(const uint32_t& in_state)
{
    bool result = false;

    switch (in_state)
    {
        #define D3D_POINT_SIZE_STATE(state) case Interception::Hooks::D3D9::state:
        #include "analysis/api_dump_analysis/frontends/shared/d3d_shared_states.inl"
        {
            result = true;

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}
