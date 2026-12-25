// Local presentation preferences only. Tasks and workspace state belong to the service.
int restoreWidth = 1380, restoreHeight = 880, preferredPane = 0;
bool wrapCode = true, pageMotion = true;
bool restoreMaximized = false, dialogOpen = false;
wstring restoreProject, restoreTask;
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
        english = json.GetNamedString(L"language", L"zh-CN") == L"en-US";
        includeUsageLogs = !demo && json.GetNamedBoolean(L"usageLogs",false);
        wrapCode = json.GetNamedBoolean(L"wrapCode", true);
        pageMotion = json.GetNamedBoolean(L"pageMotion", true);
        nav = json.GetNamedBoolean(L"sidebar", true);
        restoreProject = get(json, L"projectId");
        restoreTask = get(json, L"taskId");
        root.RequestedTheme(theme == L"system" ? X::ElementTheme::Default
                            : theme == L"dark" ? X::ElementTheme::Dark
                                               : X::ElementTheme::Light);
    }
    catch (...)
    {
        diagnostic("Cannot read window preferences");
    }
}
void savePreferences() noexcept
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
        if (!demo && ready)
        {
            field(json, L"projectId", activeProjectId());
            field(json, L"taskId", sessionId());
        }
        auto theme = root.RequestedTheme();
        json.SetNamedValue(L"theme", JsonValue::CreateStringValue(theme == X::ElementTheme::Default ? L"system"
                                                                  : theme == X::ElementTheme::Dark ? L"dark"
                                                                                                   : L"light"));
        json.SetNamedValue(L"language", JsonValue::CreateStringValue(english ? L"en-US" : L"zh-CN"));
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
        if (!file || !MoveFileExW(tmp.c_str(), (dataDir / L"window.json").c_str(), MOVEFILE_REPLACE_EXISTING))
            diagnostic("Cannot save window preferences");
    }
    catch (...)
    {
        diagnostic("Cannot save window preferences");
    }
}
static constexpr const wchar_t *navigationRows[] = {
    L"New", L"Overview", L"Inbox", L"Artifacts", L"Schedule", L"Market", L"Usage", L"Options",
    L"Pref0", L"Pref1", L"Pref2", L"Pref3", L"Pref4"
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
    caption();
    render();
    savePreferences();
}
void updateChrome()
{
    caption();
    auto icon = button(L"Theme").Content().as<C::FontIcon>();
    icon.Glyph(root.ActualTheme() == X::ElementTheme::Dark ? L"\uE708" : L"\uE706");
}
