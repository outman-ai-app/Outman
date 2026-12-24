#pragma once
#include <shellapi.h>
#include "resource.h"
#include "WorkspaceLayout.h"
#include <commctrl.h>
#pragma comment(lib, "comctl32.lib")
// Only install a tray icon while work is running or the window is hidden.
struct Tray
{
    NOTIFYICONDATAW icon{sizeof(icon)};
    bool installed = false, leaving = false;
    wstring active;
    std::function<void()> stop, saveWindow;
    void remove()
    {
        if (installed)
            Shell_NotifyIconW(NIM_DELETE, &icon);
        installed = false;
    }
    void show()
    {
        ShowWindow(icon.hWnd, SW_RESTORE);
        SetForegroundWindow(icon.hWnd);
        if (active.empty())
            remove();
    }
    void update(wstring names)
    {
        active = names;
        if (active.empty())
        {
            if (IsWindowVisible(icon.hWnd))
                remove();
            return;
        }
        if (!installed)
            installed = Shell_NotifyIconW(NIM_ADD, &icon);
    }
    static LRESULT CALLBACK callback(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR ref)
    {
        auto &tray = *reinterpret_cast<Tray *>(ref);
        if (message == WM_GETMINMAXINFO)
        {
            auto result = DefSubclassProc(window, message, w, l);
            auto &minimum = reinterpret_cast<MINMAXINFO *>(l)->ptMinTrackSize;
            int dpi = GetDpiForWindow(window);
            minimum.x = std::max<LONG>(minimum.x, workspaceLayout::pixels(workspaceLayout::minWidth, dpi));
            minimum.y = std::max<LONG>(minimum.y, workspaceLayout::pixels(workspaceLayout::minHeight, dpi));
            return result;
        }
        if (message == WM_CLOSE && tray.saveWindow)
            tray.saveWindow();
        if (message == WM_CLOSE && tray.installed && !tray.leaving && !tray.active.empty())
        {
            ShowWindow(window, SW_HIDE);
            return 0;
        }
        if (message == WM_APP + 71)
        {
            if (l == WM_LBUTTONUP)
                tray.show();
            if (l == WM_RBUTTONUP)
            {
                POINT pt;
                GetCursorPos(&pt);
                auto menu = CreatePopupMenu();
                AppendMenuW(menu, MF_STRING, 1, L"打开 Outman / Open");
                AppendMenuW(menu, MF_STRING, 2, L"退出 Outman / Exit");
                SetForegroundWindow(window);
                auto id = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, pt.x, pt.y, 0,
                                         window, nullptr);
                DestroyMenu(menu);
                if (id == 1)
                    tray.show();
                if (id == 2)
                {
                    if (!tray.active.empty() &&
                        MessageBoxW(window, (L"停止以下任务并退出？ / Stop and exit?\n" + tray.active).c_str(),
                                    L"Outman", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
                        return 0;
                    if (!tray.active.empty())
                        tray.stop();
                    else
                    {
                        tray.leaving = true;
                        PostMessageW(window, WM_CLOSE, 0, 0);
                    }
                }
            }
            return 0;
        }
        if (message == WM_DESTROY)
        {
            tray.remove();
            RemoveWindowSubclass(window, callback, 1);
        }
        return DefSubclassProc(window, message, w, l);
    }
    void attach(HWND window, std::function<void()> onStop)
    {
        stop = onStop;
        icon.hWnd = window;
        icon.uID = 1;
        icon.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
        auto load = [window](int metric) {
            auto side = GetSystemMetricsForDpi(metric, GetDpiForWindow(window));
            return static_cast<HICON>(check_pointer(LoadImageW(GetModuleHandleW(nullptr),
                MAKEINTRESOURCEW(IDI_OUTMAN), IMAGE_ICON, side, side, LR_SHARED)));
        };
        icon.hIcon = load(SM_CXSMICON);
        SendMessageW(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon.hIcon));
        SendMessageW(window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(load(SM_CXICON)));
        icon.uCallbackMessage = WM_APP + 71;
        wcscpy_s(icon.szTip, L"Outman");
        check_bool(SetWindowSubclass(window, callback, 1, reinterpret_cast<DWORD_PTR>(this)));
    }
};
