/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_D3D9_WINDOW_HIDER_H
#define STEREO_CONVERTERDLL_D3D9_WINDOW_HIDER_H

#include "interception/hooks/D3D9/types.h"
#include "invisible_window_manager.h"
#include <string>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* Makes the windows of a Direct3D 9 device invisible while a viewer shows its images (see InvisibleWindowManager). Does nothing until it is enabled. */
        class D3D9WindowHider
        {
        public:
            D3D9WindowHider();

            /* Hides the windows of the device. To be called when the device is made and each time it is reset. Returns false, with the reason in the error, if the device fills the screen, which
             * would stay black, or if it does not tell its windows.
             */
            bool hide_windows_of(Interception::Hooks::D3D9::IDirect3DDevice9* in_device_ptr,
                                 std::string*                                 out_error_ptr);

            /* Hides the windows again if the application has changed their styles. To be called for each frame. */
            void keep_windows_invisible();

            void set_is_enabled(const bool& in_is_enabled);

        private:
            InvisibleWindowManager m_invisible_window_manager;
            bool                   m_is_enabled;
        };
    }
}

#endif /* STEREO_CONVERTERDLL_D3D9_WINDOW_HIDER_H */
