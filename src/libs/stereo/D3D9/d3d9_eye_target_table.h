/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_D3D9_D3D9_EYE_TARGET_TABLE_H
#define STEREO_D3D9_D3D9_EYE_TARGET_TABLE_H

#include "interception/hooks/D3D9/types.h"
#include "stereo/core/resolution_policy.h"
#include "stereo/D3D9/types.h"
#include <array>
#include <memory>
#include <stdint.h>
#include <string>
#include <unordered_map>

namespace Stereo
{
    namespace D3D9
    {
        /* Knows render targets and depth buffers of an application, and makes the copies that the eyes need of them (see TargetCopyId). The application's own object is one of the copies
         * and never changes, so the application sees nothing of this.
         *
         * The class holds references only to what it makes, unless it is told otherwise: the application decides when its own objects go.
         */
        class D3D9EyeTargetTable
        {
        public:
            /* What the device knows a copy by. */
            struct CopyObjects
            {
                Interception::Hooks::D3D9::IDirect3DSurface9* surface_ptr = nullptr; /* nullptr: there is no such copy                */
                Interception::Hooks::D3D9::IDirect3DTexture9* texture_ptr = nullptr; /* nullptr: the surface is not that of a texture */
            };

            struct Target
            {
                std::array<CopyObjects, 4>                 copy_objects_array;          /* see get_objects()                                                */
                Interception::Hooks::D3D9::D3DSURFACE_DESC description        = {};     /* of the application's own                                         */
                bool                                       is_copyable        = false;  /* false: a face of a cube, or a texture with more than one level   */
                bool                                       is_depth           = false;
                bool                                       is_kept            = false;  /* the table holds a reference to the application's own             */

                /* The surface that the application has made. It names the target. */
                Interception::Hooks::D3D9::IDirect3DSurface9* get_application_surface_ptr() const;

                CopyObjects&       get_objects(const TargetCopyId& in_copy_id);
                const CopyObjects& get_objects(const TargetCopyId& in_copy_id) const;

                bool has_copy(const TargetCopyId& in_copy_id) const;
            };

            D3D9EyeTargetTable();
            ~D3D9EyeTargetTable();

            /* Copies the picture of one copy to another, which must both exist. Returns false, with the reason in the error, if the device refuses. */
            static bool copy_picture(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                     const Target&                                in_target,
                                     const TargetCopyId&                          in_source_id,
                                     const TargetCopyId&                          in_destination_id,
                                     std::string*                                 out_error_ptr);

            /* Does nothing if there is one already. Returns false, with the reason in the error, if there can be none. */
            bool create_copy(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                             const TargetCopyId&                          in_copy_id,
                             Target*                                      inout_target_ptr,
                             std::string*                                 out_error_ptr) const;

            /* nullptr if the table does not know the surface. */
            Target* find_target_ptr(const void* in_surface_ptr) const;

            /* nullptr if the table does not know a surface of the texture. */
            Target* find_texture_target_ptr(const void* in_texture_ptr) const;

            /* Forgets the target, and releases its copies. */
            void forget(const void* in_surface_ptr);

            uint32_t get_n_right_copies() const;

            /* How much larger the larger copies are than the application's own. */
            const Core::ResolutionPolicy& get_resolution_policy() const;

            /* Looks at the surface if it is a new one. The target stays where it is until it is forgotten. */
            Target* get_target_ptr(Interception::Hooks::D3D9::IDirect3DSurface9* in_surface_ptr);

            /* Holds a reference to the application's own object until the target is forgotten. For an owner that is not told about new objects: no other one can get the address then. */
            static void keep_application_object(Target* inout_target_ptr);

            /* Forgets all targets, and releases their copies: to be called before the device is reset or released. */
            void release();

            /* Must not be called while there are larger copies. */
            void set_resolution_policy(const Core::ResolutionPolicy& in_policy);

        private:
            D3D9EyeTargetTable           (const D3D9EyeTargetTable&) = delete;
            D3D9EyeTargetTable& operator=(const D3D9EyeTargetTable&) = delete;

            /* Finds out what the surface is part of. */
            static void find_container(Target* inout_target_ptr);

            static size_t get_copy_index(const TargetCopyId& in_copy_id);

            static void release_copies (Target*      inout_target_ptr);
            static void release_objects(CopyObjects* inout_objects_ptr);

            Core::ResolutionPolicy                                    m_resolution_policy;
            std::unordered_map<const void*, std::unique_ptr<Target> > m_target_by_surface_map;
            std::unordered_map<const void*, Target*>                  m_target_by_texture_map; /* those that are the surface of a texture */
        };
    }
}

#endif /* STEREO_D3D9_D3D9_EYE_TARGET_TABLE_H */
