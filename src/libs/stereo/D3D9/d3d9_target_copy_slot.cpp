/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "stereo/D3D9/d3d9_target_copy_slot.h"

#include "common/vtable.h"

Stereo::D3D9::D3D9TargetCopySlot::D3D9TargetCopySlot()
    :m_object_ptr(nullptr),
     m_target_ptr(nullptr)
{
    /* Stub */
}

bool Stereo::D3D9::D3D9TargetCopySlot::bind(const TargetCopyId& in_copy_id,
                                            const SetFunction&  in_set_func)
{
    bool result = true;

    if ( (in_copy_id == m_bound_copy_id) == false)
    {
        const bool is_own_bound  = m_bound_copy_id.is_of_application();
        const bool is_own_wanted = in_copy_id.is_of_application     ();

        if (is_own_bound)
        {
            APIInterceptor::add_object_reference(m_object_ptr);
        }

        const HRESULT hresult = in_set_func(m_target_ptr->get_objects(in_copy_id) );

        if (is_own_wanted)
        {
            APIInterceptor::release_object(m_object_ptr);
        }

        m_bound_copy_id = in_copy_id;
        result          = (hresult >= 0);
    }

    return result;
}

const Stereo::D3D9::TargetCopyId& Stereo::D3D9::D3D9TargetCopySlot::get_bound_copy_id() const
{
    return m_bound_copy_id;
}

void* Stereo::D3D9::D3D9TargetCopySlot::get_object_ptr() const
{
    return m_object_ptr;
}

Stereo::D3D9::D3D9EyeTargetTable::Target* Stereo::D3D9::D3D9TargetCopySlot::get_target_ptr() const
{
    return m_target_ptr;
}

void Stereo::D3D9::D3D9TargetCopySlot::on_object_bound(void*                       in_object_ptr,
                                                       D3D9EyeTargetTable::Target* in_target_ptr)
{
    const bool is_own_bound = m_bound_copy_id.is_of_application();

    if (is_own_bound == false)
    {
        APIInterceptor::release_object(m_object_ptr);
    }

    m_bound_copy_id = TargetCopyId();
    m_object_ptr    = in_object_ptr;
    m_target_ptr    = in_target_ptr;
}

void Stereo::D3D9::D3D9TargetCopySlot::on_target_found(D3D9EyeTargetTable::Target* in_target_ptr)
{
    m_target_ptr = in_target_ptr;
}
