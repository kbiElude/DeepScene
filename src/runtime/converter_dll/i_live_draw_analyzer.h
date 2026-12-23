/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_I_LIVE_DRAW_ANALYZER_H
#define STEREO_CONVERTERDLL_I_LIVE_DRAW_ANALYZER_H

#include "analysis/api_dump_analysis/types.h"
#include "analysis/recipe/types.h"
#include "common/api_function_argument.h"
#include "common/types.h"
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Finds out what the draws of an application are while it runs. A renderer asks it and does not know how it finds out, so an application that is harder to understand can
         * get another implementation. The recipe says which one is used (see Analysis::Recipe::LiveAnalysisKind).
         */
        class ILiveDrawAnalyzer
        {
        public:
            virtual ~ILiveDrawAnalyzer()
            {
                /* Stub */
            }

            /* What the recipe makes of the draw that the application is about to make. Returns false, with the reason in the error, if that cannot be said. */
            virtual bool classify_draw(Analysis::Recipe::DrawClass* out_draw_class_ptr,
                                       std::string*                 out_error_ptr) = 0;

            /* The perspective projection of the draw that the application is about to make. The index of the call is not set. Returns false if the draw has none, or none that is known. */
            virtual bool find_projection(Analysis::APIDumpAnalysis::DrawProjection* out_projection_ptr) = 0;

            /* The scene of the frame that ended last, by the key that the recipe has for it. 0 if the analyzer does not tell scenes apart. */
            virtual uint64_t get_scene_key() const = 0;

            /* Whether the analyzer is to be given the calls of the function. A function that nobody follows costs the application nothing. */
            virtual bool is_followed(const APIInterceptor::APIFunction& in_function) const = 0;

            /* A call of a followed function is about to be made. The data chunks of the arguments are valid until the function returns. */
            virtual void on_call(const APIInterceptor::APIFunction&         in_function,
                                 const uint32_t&                            in_n_arguments,
                                 const APIInterceptor::APIFunctionArgument* in_arguments_ptr) = 0;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_I_LIVE_DRAW_ANALYZER_H */
