#pragma once
#include <shellapi.h>
#include "resource.h"
#include "WorkspaceLayout.h"
#include <commctrl.h>
#pragma comment(lib, "comctl32.lib")
// Keep enabled schedules reachable even between runs.
struct Tray
{
    NOTIFYICONDATAW icon{sizeof(icon)};
    bool installed = false, leaving = false;
    enum class Close { Auto, Hide, Exit };
    Close close = Close::Auto;
    bool ask = true, stopping = false, english = false;
    std::function<bool()> playSound;
    wstring active;
    wstring nextRun;
    int enabledPlans{}, pendingPlans{}, activeCount{}, approvals{};
    bool offline{}, confirming{};
    bool resident() const { return !active.empty() || enabledPlans || pendingPlans; }
    std::function<void()> openPlans, openApprovals, resume;
    std::function<wstring()> terminalWork;
    std::function<void()> stop, saveWindow;
    std::function<void()> balloonClick;
    bool balloonActive{};
    void remove()
    {
        if (installed)
            Shell_NotifyIconW(NIM_DELETE, &icon);
        installed = false;
        balloonActive = false;
        balloonClick = {};
    }
    void show()
    {
        ShowWindow(icon.hWnd, SW_RESTORE);
        SetForegroundWindow(icon.hWnd);
        if (!resident())
            remove();
    }
    void update(wstring names, int count = 0, int waiting = 0)
    {
        active = std::move(names);
        activeCount = count;
        approvals = waiting;
        sync();
    }
    void sync()
    {
        if (!icon.hWnd) return;
        if (!resident())
        {
            if (IsWindowVisible(icon.hWnd) && !balloonActive)
                remove();
            return;
        }
        if (!installed)
            installed = Shell_NotifyIconW(NIM_ADD, &icon);
    }
    void requestExit(bool fromTray)
    {
        if (stopping || leaving || confirming)
            return;
        auto work = active + (terminalWork ? terminalWork() : L"");
        if (!fromTray && (close == Close::Hide || (close == Close::Auto && (resident() || !work.empty()))))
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
        if (pendingPlans)
            work += (english ? L"Submitting schedules · " : L"定时任务提交中 · ") + std::to_wstring(pendingPlans) + L"\n";
        if (!work.empty() || enabledPlans)
        {
            wstring question = work.empty() ? (english ? L"Exit Outman?" : L"退出 Outman？")
                : (english ? L"Stop the following work and exit?\n\n" : L"停止以下任务并退出？\n\n") + work;
            if (enabledPlans)
                question += (english ? L"\n\nEnabled schedules: " : L"\n\n已启用的定时计划 · ") +
                    std::to_wstring(enabledPlans) + (english ? L"\nSchedules will stop until you reopen Outman. Missed times are skipped."
                                                            : L"\n退出后定时任务会停止，重新打开后恢复。错过的时间不会补跑。");
            if (ask)
            {
                confirming = true;
                auto answer = MessageBoxW(icon.hWnd, question.c_str(), L"Outman", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING);
                confirming = false;
                if (answer != IDYES) return;
            }
            stopping = true;
            stop();
            return;
        }
        leaving = true;
        PostMessageW(icon.hWnd, WM_CLOSE, 0, 0);
    }
    void notify(wstring title, wstring body, std::function<void()> onClick = {})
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
        balloonActive = Shell_NotifyIconW(NIM_MODIFY, &icon);
        balloonClick = balloonActive ? std::move(onClick) : std::function<void()>{};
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
            tray.balloonActive = false;
            if (!tray.resident() && IsWindowVisible(window))
                tray.remove();
            return 0;
        }
        if (message == WM_POWERBROADCAST && (w == PBT_APMRESUMEAUTOMATIC || w == PBT_APMRESUMESUSPEND) && tray.resume)
            tray.resume();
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
            if (!IsWindowVisible(window) || tray.resident())
                tray.installed = Shell_NotifyIconW(NIM_ADD, &tray.icon);
            if (!tray.installed && !IsWindowVisible(window))
                tray.show();
        }
        if (message == WM_APP + 71)
        {
            if (l == NIN_BALLOONUSERCLICK)
            {
                auto open = std::move(tray.balloonClick);
                tray.show();
                if (open) open();
                return 0;
            }
            if (l == WM_LBUTTONUP)
                tray.show();
            if (l == WM_RBUTTONUP)
            {
                POINT pt;
                GetCursorPos(&pt);
                auto menu = CreatePopupMenu();
                auto line = [&](wstring label) { AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, label.c_str()); };
                auto count = [](const wchar_t *label, int n) { return label + std::to_wstring(n); };
                AppendMenuW(menu, MF_STRING, 1, tray.english ? L"Open Outman" : L"打开 Outman");
                if (tray.offline) line(tray.english ? L"Disconnected" : L"本机服务连接已断开");
                else line(count(tray.english ? L"Active tasks · " : L"活动任务 · ", tray.activeCount));
                if (tray.approvals)
                    AppendMenuW(menu, MF_STRING, 4, count(tray.english ? L"Pending approvals · " : L"待审批 · ",tray.approvals).c_str());
                AppendMenuW(menu, MF_STRING, 3, count(tray.english ? L"Enabled schedules · " : L"已启用计划 · ",tray.enabledPlans).c_str());
                if (tray.pendingPlans) line(count(tray.english ? L"Submitting · " : L"正在提交 · ",tray.pendingPlans));
                if (!tray.nextRun.empty() && !tray.offline)
                    line((tray.english ? L"Next · " : L"下次运行 · ") + tray.nextRun);
                AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(menu, MF_STRING, 2, tray.english ? L"Exit Outman" : L"退出 Outman");
                SetForegroundWindow(window);
                auto id = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, pt.x, pt.y, 0,
                                         window, nullptr);
                DestroyMenu(menu);
                if (id == 1)
                    tray.show();
                if (id == 2)
                    tray.requestExit(true);
                if (id == 3 || id == 4)
                {
                    tray.show();
                    auto open = id == 3 ? tray.openPlans : tray.openApprovals;
                    if (open) open();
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
