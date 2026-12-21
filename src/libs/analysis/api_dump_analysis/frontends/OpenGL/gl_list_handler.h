/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Handles the OpenGL display lists: the lists of the program (shared by all contexts), the calls that are stored in a list while it is recorded (together
 * with the data they refer to, so that the list keeps the data after the workload that held it is released), whether a list depends on the eye, and the
 * calls of a list when it is called. A list that was generated and never compiled is empty, and calling it does nothing. The front end executes the calls of a called list in the same way as the calls of the program. The handler receives
 * the function that does this, because a list may call another list. A run of vertex calls in a row is offered to the front end as a count first, because a list may hold hundreds of thousands of them.
 */
#ifndef APIDUMPANALYSIS_FRONTENDS_OPENGL_GL_LIST_HANDLER_H
#define APIDUMPANALYSIS_FRONTENDS_OPENGL_GL_LIST_HANDLER_H

#include "analysis/api_dump_analysis/frontends/OpenGL/gl_context_state.h"
#include "capture/api_dump_loader/api_dump_loader.h"
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdint.h>
#include <vector>

namespace Analysis
{
    namespace APIDumpAnalysis
    {
        namespace Frontends
        {
            class GLListHandler
            {
            public:
                /* How the front end executes a call, whether the call comes from the program or from a stored list. */
                typedef std::function<void(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                           const Capture::APIDumpLoader::Workload&      in_workload)> CallFunc;

                /* Takes a run of vertex calls in one step. Returns false if the front end needs the calls one by one (it keeps the positions of the vertices, or it is recording a list). */
                typedef std::function<bool(const uint32_t& in_n_vertices)> VertexRunFunc;

                GLListHandler();

                /* Returns whether the list depends on the eye (see GLListEyeDependence). Returns false if there is no such list. */
                bool find_list_eye_dependence(const uint32_t&      in_list,
                                              GLListEyeDependence* out_dependence_ptr) const;

                /* The number of list calls that are not followed. The front end continues without them. */
                uint64_t get_n_unfollowed_calls() const;

                /* A glCallList call: the calls stored in the list are executed. A run of vertex calls is first offered to the vertex run function as a count. */
                void handle_call_list(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                      const CallFunc&                              in_call_func,
                                      const VertexRunFunc&                         in_vertex_run_func);

                /* A glDeleteLists call: the lists are deleted. */
                void handle_delete_lists(const Capture::APIDumpLoader::DumpedAPICall& in_call);

                /* A glEndList call: the list being recorded is complete. Its calls are executed whenever it is called. */
                void handle_end_list(GLContextState* inout_state_ptr);

                /* A glGenLists call: the lists it returns are known, empty until a glNewList compiles them. */
                void handle_gen_lists(const Capture::APIDumpLoader::DumpedAPICall& in_call);

                /* A glNewList call: the calls made until glEndList are stored in the list, and also executed if the mode says so. */
                void handle_new_list(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                     GLContextState*                              inout_state_ptr);

                /* Stores the call, with the data it refers to, in the list that the context is recording. A value for the vertices that follow (a normal, a color, a texture
                 * coordinate) is not stored, as the front end does nothing with it.
                 */
                void record_call(const Capture::APIDumpLoader::DumpedAPICall& in_call,
                                 const Capture::APIDumpLoader::Workload&      in_workload,
                                 GLContextState*                              inout_state_ptr);

            private:
                /* Returns whether a stored call depends on the eye. For a call of another list, this is the dependence of that list. */
                GLListEyeDependence get_call_eye_dependence(const APIInterceptor::APIFunction&                      in_function,
                                                            const std::vector<APIInterceptor::APIFunctionArgument>& in_argument_vec) const;

                /* Divides the calls of a complete list into the stretches of vertex calls and the stretches of other calls (GLDisplayList::segment_vec). */
                static void build_segments(GLDisplayList* inout_list_ptr);

                std::map<uint32_t, std::shared_ptr<GLDisplayList> > m_display_list_map; /* by list number; all contexts share them */
                std::set<uint32_t>                                  m_generated_list_set; /* the numbers that glGenLists returned and glDeleteLists did not take back */
                uint32_t                                            m_list_depth;       /* nesting depth of the lists being called */
                uint64_t                                            m_n_unfollowed_calls;
            };
        }
    }
}

#endif /* APIDUMPANALYSIS_FRONTENDS_OPENGL_GL_LIST_HANDLER_H */
