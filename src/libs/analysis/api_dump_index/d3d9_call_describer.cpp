/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/api_dump_index/d3d9_call_describer.h"

Analysis::APIDumpIndex::CallClass Analysis::APIDumpIndex::D3D9CallDescriber::describe(const Capture::APIDumpLoader::DumpedAPICall& in_call)
{
    return get_function_class(in_call.func);
}

Analysis::APIDumpIndex::CallClass Analysis::APIDumpIndex::D3D9CallDescriber::get_function_class(const APIInterceptor::APIFunction& in_function)
{
    CallClass result = CallClass::STATE;

    switch (in_function)
    {
        #define D3D_CONTENT_METHOD(INTERFACE, METHOD) case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3D##INTERFACE##9_##METHOD:
        #include "d3d_content_methods.inl"
        #undef D3D_CONTENT_METHOD

        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_COLORFILL:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_GETRENDERTARGETDATA:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_STRETCHRECT:
        case APIInterceptor::APIFUNCTION_D3D9_IDIRECT3DDEVICE9_UPDATESURFACE:
        {
            result = CallClass::CONTENT;

            break;
        }

        default:
        {
            break;
        }
    }

    return result;
}

Capture::APIDumpLoader::APIGroup Analysis::APIDumpIndex::D3D9CallDescriber::get_group() const
{
    return Capture::APIDumpLoader::APIGroup::D3D9;
}
