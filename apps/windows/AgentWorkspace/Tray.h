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
    enum class Close { Auto, Hide, Exit };
    Close close = Close::Auto;
    bool ask = true, stopping = false, english = false;
    std::function<bool()> playSound;
    wstring active;
    std::function<wstring()> terminalWork;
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
    void requestExit(bool fromTray)
    {
        if (stopping || leaving)
            return;
        auto work = active + (terminalWork ? terminalWork() : L"");
        if (!fromTray && (close == Close::Hide || (close == Close::Auto && !work.empty())))
        {
            if (!installed)
                installed = Shell_NotifyIconW(NIM_ADD, &icon);
            if (installed)
                ShowWindow(icon.hWnd, SW_HIDE);
            else
                MessageBoxW(icon.hWnd, english ? L"Cannot hide Outman. Check the notification area."
                                                : L"无法隐藏 Outman，请检查系统通知区域。", L"Outman", MB_ICONWARNING);
            return;
        }
        if (!work.empty())
        {
            auto question = (english ? L"Stop the following work and exit?\n\n" : L"停止以下任务并退出？\n\n") + work;
            if (ask && MessageBoxW(icon.hWnd, question.c_str(), L"Outman",
                                   MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
                return;
            stopping = true;
            stop();
            return;
        }
        leaving = true;
        PostMessageW(icon.hWnd, WM_CLOSE, 0, 0);
    }
    void notify(wstring title, wstring body)
    {
        if (!installed)
            installed = Shell_NotifyIconW(NIM_ADD, &icon);
        if (!installed)
            return;
        title.resize(std::min<size_t>(title.size(), 63));
        body.resize(std::min<size_t>(body.size(), 255));
        icon.uFlags = NIF_INFO;
        // Use Outman's own icon in the balloon instead of Windows' generic blue info glyph.
        icon.hBalloonIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_OUTMAN), IMAGE_ICON,
                                       GetSystemMetricsForDpi(SM_CXICON, GetDpiForWindow(icon.hWnd)),
                                       GetSystemMetricsForDpi(SM_CYICON, GetDpiForWindow(icon.hWnd)), LR_SHARED));
        icon.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
        icon.uTimeout = 8000;
        wcscpy_s(icon.szInfoTitle, title.c_str());
        wcscpy_s(icon.szInfo, body.c_str());
        Shell_NotifyIconW(NIM_MODIFY, &icon);
        icon.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
        SetTimer(icon.hWnd, 0x4157, 9000, nullptr);
        if (playSound && playSound())
            MessageBeep(MB_ICONASTERISK);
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
        if (message == WM_TIMER && w == 0x4157)
        {
            KillTimer(window, 0x4157);
            if (tray.active.empty() && IsWindowVisible(window))
                tray.remove();
            return 0;
        }
        if (message == WM_CLOSE && tray.saveWindow)
            tray.saveWindow();
        if (message == WM_CLOSE && !tray.leaving)
        {
            tray.requestExit(false);
            return 0;
        }
        static const UINT explorerRestart = RegisterWindowMessageW(L"TaskbarCreated");
        if (explorerRestart && message == explorerRestart)
        {
            tray.installed = false;
            if (!IsWindowVisible(window) || !tray.active.empty())
                tray.installed = Shell_NotifyIconW(NIM_ADD, &tray.icon);
            if (!tray.installed && !IsWindowVisible(window))
                tray.show();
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
                    tray.requestExit(true);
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
