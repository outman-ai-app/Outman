// Local presentation preferences only. Tasks and workspace state belong to the service.
int restoreWidth = 1380, restoreHeight = 880, preferredPane = 0;
bool wrapCode = true, pageMotion = true;
bool restoreMaximized = false, dialogOpen = false;
bool topmost = false;
bool themeUpdateQueued = false;
bool restoreSessions = true, continueOnUpdate = true, followLanguage = false;
bool notifyApproval = true, notifyComplete = true, notifyError = true, notifyBudget = true, notifySound = false;
bool firstSnapshot = true, buildChanged = false;
wstring restoreProject, restoreTask, restorePinned, restoreRunning;
wstring savedWorkspace;
static wstring buildStamp()
{
    return wstring(to_hstring(__DATE__ " " __TIME__));
}
static bool systemEnglish()
{
    return PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_CHINESE;
}
wstring runningId()
{
    if (!selected || !busy(get(selected, L"status")))
        return {};
    auto runs = selected.GetNamedArray(L"runs");
    return runs.Size() ? get(runs.GetAt(runs.Size() - 1).GetObject(), L"id") : L"";
}
void storeWorkspace()
{
    if (!ready || firstSnapshot || !restoreSessions)
        return;
    auto signature = activeProjectId() + L"/" + sessionId() + L"/" + pinned + L"/" + runningId();
    if (signature == savedWorkspace)
        return;
    savedWorkspace = signature;
    savePreferences();
}
void restoreWorkspace()
{
    firstSnapshot = false;
    if (restoreSessions && selected && sessionId() == restoreTask && restoreProject == activeProjectId())
    {
        if (!isChat() && !restorePinned.empty())
            for (auto v : tasks)
            {
                auto peer = v.GetObject();
                if (get(peer, L"id") == restorePinned && get(peer, L"projectId") == restoreProject &&
                    !peer.GetNamedBoolean(L"archived", false) && get(peer, L"mode") != L"chat")
                    pinned = restorePinned;
            }
        // Only prepare a new, editable turn. Never replay a command, permission or paid request.
        if (buildChanged && continueOnUpdate && !restoreRunning.empty() && goal().Text().empty() &&
            !selected.GetNamedBoolean(L"archived", false) && !historyOnly() &&
            get(selected, L"status") == L"interrupted")
        {
            auto runs = selected.GetNamedArray(L"runs");
            bool expired = false;
            for (auto v : selected.GetNamedArray(L"approvals", JsonArray()))
                if (get(v.GetObject(), L"runId") == restoreRunning && get(v.GetObject(), L"decision") == L"expired")
                    expired = true;
            if (!expired && runs.Size() && get(runs.GetAt(runs.Size() - 1).GetObject(), L"id") == restoreRunning &&
                get(runs.GetAt(runs.Size() - 1).GetObject(), L"status") == L"interrupted")
                goal().Text(english ? L"Check the last result and continue from where the previous turn stopped."
                                    : L"请先核对上次的进展，再从中断处继续。");
        }
    }
    restoreTask.clear();
    restoreProject.clear();
    restorePinned.clear();
    restoreRunning.clear();
}
void loadPreferences()
{
    std::ifstream file(dataDir / L"window.json", std::ios::binary | std::ios::ate);
    if (!file || file.tellg() > 2048)
        return;
    try
    {
        file.seekg(0);
        std::string raw((std::istreambuf_iterator<char>(file)), {});
        auto json = JsonObject::Parse(to_hstring(raw));
        if (json.GetNamedNumber(L"version", 0) != 1)
            return;
        auto theme = json.GetNamedString(L"theme", L"light");
        auto dimension = [&](hstring key, int fallback, int minimum) {
            double n = json.GetNamedNumber(key, fallback);
            return n >= minimum && n <= 16384 ? (int)n : fallback;
        };
        restoreWidth = dimension(L"width", restoreWidth, workspaceLayout::minWidth);
        restoreHeight = dimension(L"height", restoreHeight, workspaceLayout::minHeight);
        preferredPane = std::min(workspaceLayout::maxPane, dimension(L"paneWidth", 0, workspaceLayout::minPane));
        restoreMaximized = json.GetNamedBoolean(L"maximized", false);
        auto language = json.GetNamedString(L"language", L"zh-CN");
        followLanguage = language == L"system";
        english = followLanguage ? systemEnglish() : language == L"en-US";
        restoreSessions = json.GetNamedBoolean(L"restoreSessions", true);
        continueOnUpdate = json.GetNamedBoolean(L"continueOnUpdate", true);
        tray.ask = json.GetNamedBoolean(L"confirmExit", true);
        notifyApproval = json.GetNamedBoolean(L"notifyApproval", true);
        notifyComplete = json.GetNamedBoolean(L"notifyComplete", true);
        notifyError = json.GetNamedBoolean(L"notifyError", true);
        notifyBudget = json.GetNamedBoolean(L"notifyBudget", true);
        notifySound = json.GetNamedBoolean(L"notifySound", false);
        auto close = get(json, L"closeAction");
        tray.close = close == L"hide" ? Tray::Close::Hide : close == L"exit" ? Tray::Close::Exit : Tray::Close::Auto;
        topmost = json.GetNamedBoolean(L"topmost", false);
        buildChanged = !get(json, L"build").empty() && get(json, L"build") != buildStamp();
        includeUsageLogs = !demo && json.GetNamedBoolean(L"usageLogs",false);
        wrapCode = json.GetNamedBoolean(L"wrapCode", true);
        pageMotion = json.GetNamedBoolean(L"pageMotion", true);
        nav = json.GetNamedBoolean(L"sidebar", true);
        if (restoreSessions)
        {
            restoreProject = get(json, L"projectId");
            restoreTask = get(json, L"taskId");
            restorePinned = get(json, L"pinnedId");
            restoreRunning = get(json, L"runningId");
        }
        root.RequestedTheme(theme == L"system" ? X::ElementTheme::Default
                            : theme == L"dark" ? X::ElementTheme::Dark
                                               : X::ElementTheme::Light);
    }
    catch (...)
    {
        diagnostic("Cannot read window preferences");
    }
}
bool savePreferences() noexcept
{
    try
    {
        WINDOWPLACEMENT placement{sizeof(placement)};
        int dpi = GetDpiForWindow(hwnd);
        if (dpi && GetWindowPlacement(hwnd, &placement))
        {
            auto r = placement.rcNormalPosition;
            restoreWidth = MulDiv(r.right - r.left, 96, dpi);
            restoreHeight = MulDiv(r.bottom - r.top, 96, dpi);
            restoreMaximized = IsZoomed(hwnd) || (IsIconic(hwnd) && (placement.flags & WPF_RESTORETOMAXIMIZED));
        }
        JsonObject json;
        json.SetNamedValue(L"version", JsonValue::CreateNumberValue(1));
        json.SetNamedValue(L"usageLogs",JsonValue::CreateBooleanValue(includeUsageLogs));
        field(json, L"build", buildStamp());
        json.SetNamedValue(L"restoreSessions", JsonValue::CreateBooleanValue(restoreSessions));
        json.SetNamedValue(L"continueOnUpdate", JsonValue::CreateBooleanValue(continueOnUpdate));
        json.SetNamedValue(L"confirmExit", JsonValue::CreateBooleanValue(tray.ask));
        json.SetNamedValue(L"notifyApproval", JsonValue::CreateBooleanValue(notifyApproval));
        json.SetNamedValue(L"notifyComplete", JsonValue::CreateBooleanValue(notifyComplete));
        json.SetNamedValue(L"notifyError", JsonValue::CreateBooleanValue(notifyError));
        json.SetNamedValue(L"notifyBudget", JsonValue::CreateBooleanValue(notifyBudget));
        json.SetNamedValue(L"notifySound", JsonValue::CreateBooleanValue(notifySound));
        json.SetNamedValue(L"topmost", JsonValue::CreateBooleanValue(topmost));
        field(json, L"closeAction", tray.close == Tray::Close::Hide ? L"hide" : tray.close == Tray::Close::Exit ? L"exit" : L"auto");
        if (restoreSessions)
        {
            field(json, L"projectId", firstSnapshot ? restoreProject : activeProjectId());
            field(json, L"taskId", firstSnapshot ? restoreTask : sessionId());
            field(json, L"pinnedId", firstSnapshot ? restorePinned : pinned);
            field(json, L"runningId", firstSnapshot ? restoreRunning : runningId());
        }
        auto theme = root.RequestedTheme();
        json.SetNamedValue(L"theme", JsonValue::CreateStringValue(theme == X::ElementTheme::Default ? L"system"
                                                                  : theme == X::ElementTheme::Dark ? L"dark"
                                                                                                   : L"light"));
        json.SetNamedValue(L"language", JsonValue::CreateStringValue(followLanguage ? L"system" : english ? L"en-US" : L"zh-CN"));
        json.SetNamedValue(L"wrapCode", JsonValue::CreateBooleanValue(wrapCode));
        json.SetNamedValue(L"pageMotion", JsonValue::CreateBooleanValue(pageMotion));
        json.SetNamedValue(L"sidebar", JsonValue::CreateBooleanValue(nav));
        json.SetNamedValue(L"width", JsonValue::CreateNumberValue(restoreWidth));
        json.SetNamedValue(L"height", JsonValue::CreateNumberValue(restoreHeight));
        json.SetNamedValue(L"paneWidth", JsonValue::CreateNumberValue(preferredPane));
        json.SetNamedValue(L"maximized", JsonValue::CreateBooleanValue(restoreMaximized));
        auto tmp = dataDir / L"window.json.tmp";
        std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
        file << to_string(json.Stringify());
        file.close();
        if (!file)
            diagnostic("Cannot write window preferences temporary file");
        else if (!MoveFileExW(tmp.c_str(), (dataDir / L"window.json").c_str(), MOVEFILE_REPLACE_EXISTING))
            diagnostic("Cannot replace window preferences", HRESULT_FROM_WIN32(GetLastError()));
        else
            return true;
    }
    catch (hresult_error const &e)
    {
        diagnostic("Cannot save window preferences", e.code());
    }
    catch (...)
    {
        diagnostic("Cannot save window preferences");
    }
    return false;
}
static constexpr const wchar_t *navigationRows[] = {
    L"New", L"Overview", L"Inbox", L"Artifacts", L"Schedule", L"Market", L"Usage", L"Options",
    L"Pref0", L"Pref1", L"Pref2", L"Pref3", L"Pref4", L"Pref5"
};
static bool isNavigationRow(wstring const &name)
{
    return std::find(std::begin(navigationRows), std::end(navigationRows), name) != std::end(navigationRows);
}
void connectNavigationHover()
{
    for (auto id : navigationRows)
    {
        auto row = button(id);
        X::Vector3Transition transition;
        transition.Duration(std::chrono::milliseconds(125));
        row.ScaleTransition(transition);
        row.PointerEntered([this](auto const &sender, auto const &) {
            auto b = sender.template as<C::Button>();
            BOOL motion = FALSE;
            if (!pageMotion || !SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &motion, 0) || !motion)
                return;
            b.CenterPoint({float(b.ActualWidth() / 2), float(b.ActualHeight() / 2), 0.f});
            b.Scale({1.035f, 1.035f, 1.f});
        });
        auto reset = [](auto const &sender, auto const &) {
            sender.template as<C::Button>().Scale({1.f, 1.f, 1.f});
        };
        row.PointerExited(reset);
        row.PointerCanceled(reset);
        row.Unloaded(reset);
    }
}
void reveal(X::FrameworkElement const &node, bool horizontal = false)
{
    namespace A = X::Media::Animation;
    BOOL enabled = FALSE;
    if (!pageMotion || !SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) || !enabled ||
        node.Visibility() != X::Visibility::Visible)
        return;
    X::Media::TranslateTransform move;
    node.RenderTransform(move);
    A::Storyboard storyboard;
    auto tween = [&](X::DependencyObject const &target, hstring property, double from, double to) {
        A::DoubleAnimation animation;
        animation.Duration(X::DurationHelper::FromTimeSpan(std::chrono::milliseconds(155)));
        animation.From(from);
        animation.To(to);
        A::CubicEase easing;
        easing.EasingMode(A::EasingMode::EaseOut);
        animation.EasingFunction(easing);
        A::Storyboard::SetTarget(animation, target);
        A::Storyboard::SetTargetProperty(animation, property);
        storyboard.Children().Append(animation);
    };
    tween(node, L"Opacity", 0.45, 1);
    tween(move, horizontal ? L"X" : L"Y", horizontal ? -16. : 7., 0.);
    storyboard.FillBehavior(A::FillBehavior::Stop);
    storyboard.Begin();
}
void chooseTheme(X::ElementTheme theme)
{
    root.RequestedTheme(theme);
    savePreferences();
}
void updateThemeState()
{
    updateChrome();
    render();
}
void updateChrome()
{
    caption();
    auto icon = button(L"Theme").Content().as<C::FontIcon>();
    icon.Glyph(root.ActualTheme() == X::ElementTheme::Dark ? L"\uE708" : L"\uE706");
}
