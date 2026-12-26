/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "invisible_window_manager.h"

void Stereo::ConverterDLL::InvisibleWindowManager::add(const HWND& in_window)
{
    if (in_window != nullptr)
    {
        m_window_set.insert(in_window);

        /* Without this, Windows shows a visible copy of the window while the application does not handle messages for some seconds (a loading screen). */
        ::DisableProcessWindowsGhosting();

        make_invisible(in_window);
        keep_active   (in_window);
    }
}

Stereo::ConverterDLL::InvisibleWindowManager::Subclasses& Stereo::ConverterDLL::InvisibleWindowManager::get_subclasses()
{
    static Subclasses result;

    return result;
}

LRESULT CALLBACK Stereo::ConverterDLL::InvisibleWindowManager::handle_message(HWND   in_window,
                                                                        UINT   in_message,
                                                                        WPARAM in_w_param,
                                                                        LPARAM in_l_param)
{
    LRESULT result    = 0;
    WNDPROC procedure = nullptr;
    WPARAM  w_param   = in_w_param;

    {
        auto&                       subclasses             = get_subclasses();
        std::lock_guard<std::mutex> lock(subclasses.mutex);
        const auto                  iterator               = subclasses.procedure_map.find(in_window);

        if (iterator != subclasses.procedure_map.end() )
        {
            procedure = iterator->second;
        }
    }

    if (procedure == nullptr)
    {
        result = ::DefWindowProcW(in_window,
                                  in_message,
                                  in_w_param,
                                  in_l_param);

        goto end;
    }

    switch (in_message)
    {
        case WM_ACTIVATE:
        {
            /* The low word of the parameter is the activation state, the high word is the minimized flag. The window is active and not minimized. */
            w_param = WA_ACTIVE;

            break;
        }

        case WM_ACTIVATEAPP:
        case WM_NCACTIVATE:
        {
            w_param = TRUE;

            break;
        }

        case WM_KILLFOCUS:
        {
            /* The application must not learn that it lost the focus, because it might pause. The message is not passed on. */
            goto end;
        }

        case WM_NCDESTROY:
        {
            auto&                       subclasses = get_subclasses();
            std::lock_guard<std::mutex> lock(subclasses.mutex);

            subclasses.procedure_map.erase(in_window);

            break;
        }

        default:
        {
            break;
        }
    }

    result = ::CallWindowProcW(procedure,
                               in_window,
                               in_message,
                               w_param,
                               in_l_param);

end:
    return result;
}

void Stereo::ConverterDLL::InvisibleWindowManager::keep_active(const HWND& in_window)
{
    auto& subclasses = get_subclasses();
    bool  is_new     = false;

    {
        std::lock_guard<std::mutex> lock(subclasses.mutex);

        if (subclasses.procedure_map.count(in_window) == 0)
        {
            const WNDPROC procedure = reinterpret_cast<WNDPROC>(::GetWindowLongPtrW(in_window,
                                                                                    GWLP_WNDPROC) );

            if (procedure != nullptr)
            {
                subclasses.procedure_map[in_window] = procedure;

                is_new = true;
            }
        }
    }

    if (is_new)
    {
        ::SetWindowLongPtrW(in_window,
                            GWLP_WNDPROC,
                            reinterpret_cast<LONG_PTR>(&handle_message) );

        /* These messages are what the application would receive if its window came to the front. It may be waiting for them. */
        ::PostMessageW(in_window,
                       WM_ACTIVATEAPP,
                       TRUE,
                       0);
        ::PostMessageW(in_window,
                       WM_ACTIVATE,
                       WA_ACTIVE,
                       0);
        ::PostMessageW(in_window,
                       WM_SETFOCUS,
                       0,
                       0);
    }
}

void Stereo::ConverterDLL::InvisibleWindowManager::keep_invisible()
{
    for (const auto& window : m_window_set)
    {
        make_invisible(window);
    }
}

void Stereo::ConverterDLL::InvisibleWindowManager::make_invisible(const HWND& in_window)
{
    const LONG_PTR style  = ::GetWindowLongPtrW(in_window,
                                                GWL_EXSTYLE);
    const LONG_PTR wanted = style | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT;

    /* The styles are set again only if the application has removed them. */
    if (style != wanted)
    {
        ::SetWindowLongPtrW         (in_window,
                                     GWL_EXSTYLE,
                                     wanted);
        ::SetLayeredWindowAttributes(in_window,
                                     0, /* crKey */
                                     0, /* bAlpha */
                                     LWA_ALPHA);
    }
}
