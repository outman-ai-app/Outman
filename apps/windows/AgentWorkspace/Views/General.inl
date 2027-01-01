// Window options do not require a connection to the local workspace service.
bool syncingGeneral = false;
startup::State loginState = startup::State::Off;
bool loginError = false;
fs::path startupFolder()
{
    return isolatedProfile || demo ? dataDir / L"TestStartup" : fs::path{};
}
void setTopmost(bool on)
{
    if (SetWindowPos(hwnd, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER))
        topmost = on;
    else
        topmost = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
}
void drawGeneral()
{
    if (syncingGeneral)
        return;
    syncingGeneral = true;
    using A = X::Automation::AutomationProperties;
    auto search = control<C::AutoSuggestBox>(L"SettingsSearch");
    search.PlaceholderText(english ? L"Search settings" : L"搜索设置");
    A::SetName(search, search.PlaceholderText());
    A::SetAcceleratorKey(search, L"Ctrl+F");
    text(L"GeneralTitle", english ? L"General" : L"通用");
    text(L"GeneralDescription", english ? L"Choose your language and how Outman starts and closes."
                                        : L"设置界面语言、启动方式和窗口行为。");
    text(L"LanguageHeading", english ? L"Language" : L"语言");
    text(L"StartupHeading", english ? L"Startup" : L"启动");
    text(L"WindowHeading", english ? L"Window" : L"窗口");
    auto describe = [this](hstring id, hstring title, hstring help) {
        text(id + L"Label", title);
        text(id + L"Help", help);
        auto node = control<C::Control>(id);
        X::Automation::AutomationProperties::SetName(node, title);
        X::Automation::AutomationProperties::SetHelpText(node, help);
    };
    describe(L"UiLanguage", english ? L"Display language" : L"界面语言",
             english ? L"Changes menus and messages in Outman. Agents use the language of your prompts."
                     : L"用于菜单、设置和应用提示。智能体仍按你提问的语言回复。");
    auto loginHelp = english ? L"Open Outman when you sign in to Windows." : L"登录 Windows 后自动打开 Outman。";
    if (demo)
        loginHelp = english ? L"Available in local mode only." : L"请在本机模式下设置开机自启动。";
    else if (loginState == startup::State::Conflict)
        loginHelp = english ? L"Another Outman shortcut exists in the Startup folder. Check it in Windows."
                            : L"启动文件夹中有其他同名快捷方式，请先在 Windows 中核对。";
    else if (loginError || loginState == startup::State::Unavailable)
        loginHelp = english ? L"Cannot change the startup shortcut. Check the Startup folder permissions."
                            : L"无法更改启动快捷方式，请检查启动文件夹权限。";
    describe(L"StartAtLogin", english ? L"Launch at sign-in" : L"开机自启动", loginHelp);
    describe(L"RestoreSessions", english ? L"Restore the last session" : L"启动时恢复上次的会话",
             english ? L"Reopen the last project and both panes of a split workspace."
                     : L"重新打开上次的项目和会话，双栏工作区会一并恢复。");
    describe(L"ContinueUpdate", english ? L"Prepare to resume after an update" : L"更新重启后准备继续会话",
             !restoreSessions ? (english ? L"Turn on session restore first." : L"请先开启「启动时恢复上次的会话」。")
             : english ? L"Prepare a follow-up for an interrupted turn. Nothing is sent until you confirm. Pending approvals are skipped."
                       : L"上次会话在运行中被打断时，自动填好续聊草稿，确认发送后再执行。跳过等待审批的会话。");
    describe(L"StayOnTop", english ? L"Always on top" : L"窗口置顶",
             english ? L"Keep Outman above other windows. Toggle with Ctrl+Shift+P."
                     : L"让 Outman 保持在其他窗口上方。按 Ctrl+Shift+P 可随时切换。");
    describe(L"CloseAction", english ? L"When closing the window" : L"关闭窗口时",
             tray.close == Tray::Close::Auto
                 ? (english ? L"Hide when tasks are running or schedules are enabled. Otherwise, exit Outman." : L"有任务运行或已启用定时计划时隐藏到通知区域，其余情况退出。")
             : tray.close == Tray::Close::Hide
                 ? (english ? L"Work continues in the background. Right-click the tray icon to exit." : L"任务会在后台继续运行。右键点击托盘图标可退出。")
                 : (english ? L"Exit Outman and stop tasks, terminals and scheduling." : L"退出 Outman，停止任务、终端和定时调度。"));
    describe(L"ConfirmExit", english ? L"Ask before quitting" : L"退出前先询问",
             english ? L"Ask when tasks or commands are running or schedules are enabled." : L"有任务或终端命令正在运行，或已启用定时计划时询问。");
    auto choices = [this](hstring id, std::initializer_list<hstring> names, int selectedIndex) {
        auto box = control<C::ComboBox>(id);
        auto items = box.Items();
        if (items.Size() != names.size() || unbox_value<hstring>(items.GetAt(0)) != *names.begin())
        {
            items.Clear();
            for (auto const &name : names)
                items.Append(box_value(name));
        }
        if (box.SelectedIndex() != selectedIndex)
            box.SelectedIndex(selectedIndex);
    };
    choices(L"UiLanguage", {english ? (systemEnglish() ? L"System (English)" : L"System (简体中文)")
                                    : (systemEnglish() ? L"跟随系统（English）" : L"跟随系统（简体中文）"),
                             L"简体中文", L"English"}, followLanguage ? 0 : english ? 2 : 1);
    choices(L"CloseAction", {english ? L"Automatic" : L"根据运行状态决定",
                             english ? L"Hide in system tray" : L"隐藏到通知区域",
                             english ? L"Exit Outman" : L"退出 Outman"}, static_cast<int>(tray.close));
    auto toggle = [this](hstring id, bool on, bool enabled = true) {
        auto sw = control<C::ToggleSwitch>(id);
        sw.IsEnabled(enabled);
        if (sw.IsOn() != on)
            sw.IsOn(on);
    };
    toggle(L"StartAtLogin", loginState == startup::State::On,
           (!demo || isolatedProfile) && loginState != startup::State::Conflict);
    toggle(L"RestoreSessions", restoreSessions);
    toggle(L"ContinueUpdate", restoreSessions && continueOnUpdate, restoreSessions);
    toggle(L"StayOnTop", topmost);
    toggle(L"ConfirmExit", tray.ask);
    A::SetAcceleratorKey(control<C::ToggleSwitch>(L"StayOnTop"), L"Ctrl+Shift+P");
    syncingGeneral = false;
}
void readLogin()
{
    loginError = false;
    if (!demo)
        loginState = startup::shortcut(startupFolder());
}
void changeLanguage(bool system, bool useEnglish)
{
    followLanguage = system;
    english = useEnglish;
    savePreferences();
    localize();
    if (control<C::ComboBox>(L"ComposerChannel").Items().Size())
    {
        rememberRoute();
        syncRoute(true);
        drawProviders();
    }
    actionError(lastError);
    showConnection();
    render();
    refresh();
}
struct SettingsMatch
{
    wstring label, section, target;
};
std::vector<SettingsMatch> settingMatches;
void searchSettings(wstring query)
{
    settingMatches.clear();
    auto search = control<C::AutoSuggestBox>(L"SettingsSearch");
    auto items = single_threaded_vector<winrt::Windows::Foundation::IInspectable>();
    auto match = [&](wstring label, wstring section, wstring target, wstring keywords) {
        if (query.empty() || !StrStrIW((label + L" " + keywords).c_str(), query.c_str()))
            return;
        settingMatches.push_back({label, section, target});
        items.Append(box_value(hstring(label)));
    };
    for (auto id : {L"UiLanguage", L"StartAtLogin", L"RestoreSessions", L"ContinueUpdate", L"StayOnTop", L"CloseAction", L"ConfirmExit"})
    {
        auto label = wstring(id);
        match(wstring(control<C::TextBlock>(hstring(label + L"Label")).Text()), L"Pref0", id,
              wstring(control<C::TextBlock>(hstring(label + L"Help")).Text()) +
              (label == L"CloseAction" ? L" 托盘 隐藏 退出 tray hide exit" : L""));
    }
    match(english ? L"Appearance" : L"工作区外观", L"Pref0", L"SetLight", L"主题 深色 浅色 颜色 theme dark light");
    match(english ? L"Code wrapping" : L"代码换行", L"Pref0", L"WrapOn", L"横向滚动 wrap");
    match(english ? L"Page animations" : L"页面动效", L"Pref0", L"MotionSystem", L"motion");
    match(english ? L"Concurrency" : L"并发任务数", L"Pref0", L"Concurrency", L"parallel");
    match(english ? L"Shortcuts" : L"键盘快捷键", L"Pref0", L"ShortcutTitle", L"keyboard");
    for (auto id : {L"Pref0", L"Pref1", L"Pref2", L"Pref4", L"Pref3", L"Pref5"})
    {
        auto key = wstring(id);
        match(wstring(control<C::TextBlock>(hstring(key + L"Label")).Text()), key, id,
              key == L"Pref1" ? L"检查 准备 检出 分支 check branch" : key == L"Pref2" ? L"CLI Codex Claude 登录"
              : key == L"Pref4" ? L"渠道 供应商 CodeProxy 模型 key provider" : key == L"Pref3" ? L"预算 费用 返工 budget"
              : key == L"Pref5" ? L"通知 提醒 审批 完成 错误 预算 声音 notification reminder approval complete error sound" : L"");
    }
    search.ItemsSource(items);
}
void connectGeneral()
{
    auto search = control<C::AutoSuggestBox>(L"SettingsSearch");
    search.TextChanged([this](auto const &box, C::AutoSuggestBoxTextChangedEventArgs const &args) {
        if (args.Reason() == C::AutoSuggestionBoxTextChangeReason::UserInput)
            searchSettings(wstring(box.Text()));
    });
    search.QuerySubmitted([this](C::AutoSuggestBox const &box, C::AutoSuggestBoxQuerySubmittedEventArgs const &args) {
        auto query = wstring(args.QueryText());
        if (query.empty())
            return;
        searchSettings(query);
        if (settingMatches.empty())
        {
            box.IsSuggestionListOpen(false);
            return;
        }
        auto item = settingMatches.front();
        for (auto const &m : settingMatches)
            if (m.label == query)
                item = m;
        box.Text(L"");
        box.IsSuggestionListOpen(false);
        action(item.section);
        queue.TryEnqueue([this, item] {
            if (page != L"Options" || pref != item.section)
                return;
            root.UpdateLayout();
            auto node = control<X::FrameworkElement>(hstring(item.target));
            if (auto b = node.try_as<C::Control>(); b && b.IsEnabled())
                b.Focus(X::FocusState::Keyboard);
            node.StartBringIntoView();
        });
    });
    control<C::ComboBox>(L"UiLanguage").SelectionChanged([this](auto &&, auto &&) {
        int idx = pick(L"UiLanguage");
        if (!syncingGeneral && idx >= 0)
            changeLanguage(idx == 0, idx == 0 ? systemEnglish() : idx == 2);
    });
    control<C::ComboBox>(L"CloseAction").SelectionChanged([this](auto &&, auto &&) {
        int idx = pick(L"CloseAction");
        if (!syncingGeneral && idx >= 0 && idx <= 2)
        {
            tray.close = static_cast<Tray::Close>(idx);
            savePreferences();
            drawGeneral();
        }
    });
    for (auto id : {L"StartAtLogin", L"RestoreSessions", L"ContinueUpdate", L"StayOnTop", L"ConfirmExit"})
        control<C::ToggleSwitch>(id).Toggled([this, key = wstring(id)](auto const &sender, auto &&) {
            auto sw = sender.template as<C::ToggleSwitch>();
            if (syncingGeneral || !sw.IsEnabled())
                return;
            bool on = sw.IsOn();
            if (key == L"StartAtLogin")
            {
                if (demo && !isolatedProfile)
                    return;
                loginState = startup::shortcut(startupFolder(), on);
                loginError = loginState == startup::State::Unavailable;
                if (loginError)
                    loginState = startup::shortcut(startupFolder());
            }
            else if (key == L"RestoreSessions") restoreSessions = on;
            else if (key == L"ContinueUpdate") continueOnUpdate = on;
            else if (key == L"StayOnTop") setTopmost(on);
            else if (key == L"ConfirmExit") tray.ask = on;
            savePreferences();
            drawGeneral();
        });
}
