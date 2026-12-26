/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_TARGET_COPY_SLOT_H
#define STEREO_D3D9_D3D9_TARGET_COPY_SLOT_H

#include "stereo/D3D9/d3d9_eye_target_table.h"
#include <functional>

namespace Stereo
{
    namespace D3D9
    {
        /* A place of the device where an application has bound a render target, a depth buffer or a texture, and where a copy of that is bound for an eye (see D3D9EyeTargetTable).
         *
         * The application can give up its own reference to an object that it has bound, because the device has one. The device has none while it has a copy, so the slot has it then.
         */
        class D3D9TargetCopySlot
        {
        public:
            /* Gives the device the copy. */
            typedef std::function<HRESULT(const D3D9EyeTargetTable::CopyObjects&)> SetFunction;

            D3D9TargetCopySlot();

            /* Has the device given the copy of the target, unless it is bound. The slot must have a target, and the target the copy. Returns false if the device refuses. */
            bool bind(const TargetCopyId& in_copy_id,
                      const SetFunction&  in_set_func);

            const TargetCopyId& get_bound_copy_id() const;

            /* What the application has bound. */
            void* get_object_ptr() const;

            /* nullptr if the application does not draw to what it has bound. */
            D3D9EyeTargetTable::Target* get_target_ptr() const;

            /* The application has bound the object, which the device has now; nullptr: nothing. The target can be nullptr. */
            void on_object_bound(void*                       in_object_ptr,
                                 D3D9EyeTargetTable::Target* in_target_ptr);

            /* What the application has bound turns out to be a target. */
            void on_target_found(D3D9EyeTargetTable::Target* in_target_ptr);

        private:
            TargetCopyId                m_bound_copy_id;
            void*                       m_object_ptr;
            D3D9EyeTargetTable::Target* m_target_ptr;
        };
    }
}

#endif /* STEREO_D3D9_D3D9_TARGET_COPY_SLOT_H */
