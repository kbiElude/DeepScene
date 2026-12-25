/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_I_D3D9_CALL_ARGUMENTS_H
#define STEREO_D3D9_I_D3D9_CALL_ARGUMENTS_H

#include <stddef.h>
#include <stdint.h>
#include <string>

namespace Stereo
{
    namespace D3D9
    {
        /* Reads the arguments of one call of an application, whether the application is making the call now or a workload has it. An argument is known by its index; the object that the
         * method belongs to is the first one.
         */
        class ID3D9CallArguments
        {
        public:
            virtual ~ID3D9CallArguments()
            {
                /* Stub */
            }

            /* The object that the call has made; nullptr if it has made none. Returns false, with the reason in the error, if the object is not known. */
            virtual bool get_created_object(const size_t& in_n_argument,
                                            void**        out_object_ptr_ptr,
                                            std::string*  out_error_ptr) const = 0;

            /* The memory that the call is given, which is at least as large as asked for; nullptr if it is given none. Valid as long as the arguments are. Returns false, with the reason in
             * the error, if the memory is not known.
             */
            virtual bool get_data(const size_t& in_n_argument,
                                  const size_t& in_n_bytes,
                                  const void**  out_data_ptr_ptr,
                                  std::string*  out_error_ptr) const = 0;

            /* The object that the call is given; nullptr if it is given none. Returns false, with the reason in the error, if the object is not known. */
            virtual bool get_object(const size_t& in_n_argument,
                                    void**        out_object_ptr_ptr,
                                    std::string*  out_error_ptr) const = 0;

            virtual uint32_t get_u32(const size_t& in_n_argument) const = 0;
        };
    }
}

#endif /* STEREO_D3D9_I_D3D9_CALL_ARGUMENTS_H */
