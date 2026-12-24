// Give composition, open pickers and the shell priority over workspace accelerators.
void labelInputs()
{
    using A = X::Automation::AutomationProperties;
    root.Language(english ? L"en-US" : L"zh-CN");
    for (auto id : {L"Search", L"MarketSearch", L"Line"})
    {
        auto box = control<C::TextBox>(id);
        A::SetName(box, box.PlaceholderText());
    }
    A::SetName(agent(), english ? L"Choose agent" : L"选择 Agent");
    A::SetName(control<C::ComboBox>(L"ComposerChannel"), english ? L"Provider" : L"服务商");
    auto model = control<C::ComboBox>(L"ComposerModel");
    auto refreshLabel = hstring(english ? L"Refresh models using saved credentials" : L"使用已保存的凭据刷新模型列表");
    A::SetName(button(L"RefreshModels"), refreshLabel);
    C::ToolTipService::SetToolTip(button(L"RefreshModels"), box_value(refreshLabel));
    A::SetName(model, english ? L"Model for new chat" : L"新会话模型");
    model.PlaceholderText(english ? L"Choose or type a model" : L"选择或输入模型");
    C::ToolTipService::SetToolTip(model, box_value(hstring(english ? L"Choose or enter a model ID. Availability depends on your provider."
                                                                  : L"可选择或直接输入模型 ID，实际可用范围由服务商决定。")));
    A::SetName(list(), english ? L"Recent tasks" : L"最近任务");
    A::SetName(control<C::ComboBox>(L"Scope"), english ? L"Usage scope" : L"用量范围");
    A::SetHelpText(goal(), control<C::TextBlock>(L"SubmitHelp").Text());
    auto grip = control<C::Primitives::Thumb>(L"ResizePane");
    A::SetName(grip, english ? L"Details width" : L"详情栏宽度");
    auto tip = hstring(english ? L"Drag or use ← → to resize. Home resets the width."
                               : L"拖动或用 ← → 调整宽度，按 Home 恢复默认。");
    A::SetHelpText(grip, tip);
    C::ToolTipService::SetToolTip(grip, box_value(tip));
    for (auto const &[id, keys] : std::map<wstring, wstring>{
             {L"New", L"Ctrl+N"}, {L"Search", L"Ctrl+K"}, {L"Options", L"Ctrl+,"}, {L"Sidebar", L"Ctrl+B"},
             {L"Start", L"Ctrl+Enter"}, {L"Send", L"Ctrl+Enter"}, {L"Stop", L"Ctrl+Shift+F6"},
             {L"SavePlan", L"Ctrl+S"}, {L"GoBack", L"Alt+Left"}, {L"GoForward", L"Alt+Right"}})
        A::SetAcceleratorKey(control<X::FrameworkElement>(hstring(id)), hstring(keys));
}
bool paneHovered = false;
void connectPane()
{
    control<C::Border>(L"NavShade").Tapped([this](auto &&, auto &&args) {
        args.Handled(true);
        if (smallNav)
            action(L"Sidebar");
    });
    auto grip = control<C::Primitives::Thumb>(L"ResizePane");
    auto paint = [this](auto &&, auto &&) {
        auto handle = control<C::Primitives::Thumb>(L"ResizePane");
        bool active = paneHovered || handle.IsDragging() || handle.FocusState() == X::FocusState::Keyboard;
        handle.Background(tone(active ? L"BlueBrush" : L"History"));
        handle.Opacity(active ? 1. : .35);
    };
    paint(nullptr, nullptr);
    grip.PointerEntered([this, paint](auto &&, auto &&) {
        paneHovered = true;
        paint(nullptr, nullptr);
    });
    grip.PointerExited([this, paint](auto &&, auto &&) {
        paneHovered = false;
        paint(nullptr, nullptr);
    });
    grip.GotFocus(paint);
    grip.LostFocus(paint);
    auto resize = [this](double change) {
        auto width = control<C::Border>(L"RightPane").Width();
        if (!pane || singleColumn() || !(width >= workspaceLayout::minPane))
            return;
        preferredPane = change == 0 ? 0 : std::clamp((int)(width - change + .5),
                                                     workspaceLayout::minPane, workspaceLayout::maxPane);
        layout();
        // Save the reachable width, even if the window constrained this drag.
        if (preferredPane)
            preferredPane = (int)control<C::Border>(L"RightPane").Width();
    };
    grip.DragDelta([resize](auto &&, auto &&args) {
        if (args.HorizontalChange() != 0)
            resize(args.HorizontalChange());
    });
    grip.DragCompleted([this, paint](auto &&, auto &&) {
        paint(nullptr, nullptr);
        savePreferences();
    });
    grip.KeyDown([this, resize](auto &&, X::Input::KeyRoutedEventArgs const &args) {
        using Key = winrt::Windows::System::VirtualKey;
        if (inputBusy() || (args.Key() != Key::Left && args.Key() != Key::Right && args.Key() != Key::Home))
            return;
        args.Handled(true);
        resize(args.Key() == Key::Left ? -24 : args.Key() == Key::Right ? 24 : 0);
        savePreferences();
    });
}
C::TextBox composing{nullptr};
uint64_t compositionGeneration = 0;
bool inputBusy()
{
    if (dialogOpen || composing)
        return true;
    for (auto popup : X::Media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root.XamlRoot()))
        if (popup.IsLightDismissEnabled() || popup.Child().try_as<C::ContentDialog>())
            return true;
    return false;
}
void focusEditor()
{
    if (page == L"Workspace")
        goal().Focus(X::FocusState::Keyboard);
    else
        button(L"Sidebar").Focus(X::FocusState::Keyboard);
}
int searchIndex = -1;
void highlightResult(int index)
{
    auto items = list().Items();
    if (searchIndex >= 0 && searchIndex < (int)items.Size())
        items.GetAt(searchIndex).as<C::StackPanel>().Background(nullptr);
    searchIndex = index;
    auto search = control<C::TextBox>(L"Search");
    if (index >= 0 && index < (int)items.Size())
    {
        auto row = items.GetAt(index).as<C::StackPanel>();
        row.Background(control<C::Border>(L"ActiveBrush").Background());
        X::Automation::AutomationProperties::SetItemStatus(search, X::Automation::AutomationProperties::GetName(row));
    }
    else
        X::Automation::AutomationProperties::SetItemStatus(search, L"");
}
bool canSubmit()
{
    if (!ready || !project || !gitReady)
        return false;
    if (demo)
        return true;
    if (!selected)
        return agent().SelectedIndex() >= 0;
    for (auto a : installed)
        if (get(a.GetObject(), L"id") == get(selected, L"agent"))
            return a.GetObject().GetNamedBoolean(L"available");
    return false;
}
void updateDraft()
{
    auto draft = goal().Text();
    bool enabled = canSubmit() && std::wstring_view(draft).find_first_not_of(L" \t\r\n") != std::wstring_view::npos;
    button(L"Start").IsEnabled(enabled && !selected);
    button(L"Send").IsEnabled(enabled && selected && !busy(get(selected, L"status")));
    auto size = draft.size();
    show(L"SubmitHelp", size > 0 && size < 14000 && goal().FocusState() != X::FocusState::Unfocused &&
                            control<C::Grid>(L"MainPanel").ActualHeight() >= 520);
    show(L"DraftSize", size >= 14000);
    if (size >= 14000)
    {
        text(L"DraftSize", std::to_wstring(size) + L" / 16000");
        control<C::TextBlock>(L"DraftSize").Foreground(tone(size > 16000 ? L"FailColor" : L"History"));
    }
}
void connectInput()
{
    using Key = winrt::Windows::System::VirtualKey;
    for (auto id :
         {L"Goal", L"Line", L"Search", L"PlanName", L"PlanTime", L"PlanGoal", L"MarketSearch", L"BaseRef",
          L"ChannelName", L"Endpoint", L"Model", L"TaskName", L"Seconds", L"Cap", L"Rates"})
    {
        auto box = control<C::TextBox>(id);
        box.TextCompositionStarted([this](C::TextBox const &sender, auto &&) {
            ++compositionGeneration;
            composing = sender;
        });
        box.TextCompositionEnded([this](C::TextBox const &sender, auto &&) {
            // Keep the Enter that commits an IME candidate out of the accelerator and shell handlers.
            // A newly started composition must survive an older queued completion.
            if (composing == sender)
                queue.TryEnqueue([this, sender, generation = compositionGeneration] {
                    if (generation == compositionGeneration && composing == sender)
                        composing = nullptr;
                });
        });
        box.LostFocus([this](auto const &sender, auto &&) {
            if (composing && composing == sender.template try_as<C::TextBox>())
                composing = nullptr;
        });
    }
    for (auto id : {L"ChannelName", L"Model", L"Endpoint"})
        control<C::TextBox>(id).TextChanged([this](auto &&, auto &&) {
            if (!channelError.empty() && channelError != L"interrupted")
                channelIssue(L"");
        });
    control<C::PasswordBox>(L"Secret").PasswordChanged([this](auto &&, auto &&) {
        if (channelError == L"key" || (channelError == L"interrupted" && ready))
            channelIssue(L"");
    });
    goal().TextChanged([this](auto &&, auto &&) { updateDraft(); });
    // A multiline TextBox can consume Enter before a window accelerator sees it.
    // Keep this binding local so terminal, dialog and IME input cannot submit a task.
    goal().PreviewKeyDown([this](auto &&, X::Input::KeyRoutedEventArgs const &args) {
        if (args.Key() != Key::Enter || page != L"Workspace" || smallNav || inputBusy() ||
            GetKeyState(VK_CONTROL) >= 0 || GetKeyState(VK_SHIFT) < 0 || GetKeyState(VK_MENU) < 0 ||
            GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0)
            return;
        args.Handled(true);
        if (!args.KeyStatus().WasKeyDown)
            action(L"Send");
    });
    goal().GotFocus([this](auto &&, auto &&) {
        show(L"ComposerFocus", true);
        updateDraft();
    });
    goal().LostFocus([this](auto &&, auto &&) {
        show(L"ComposerFocus", false);
        show(L"SubmitHelp", false);
    });
    control<C::TextBox>(L"MarketSearch").KeyDown([this](auto &&, X::Input::KeyRoutedEventArgs const &args) {
        if (page != L"Market" || inputBusy() || (args.Key() != Key::Enter && args.Key() != Key::Down))
            return;
        drawCatalog();
        if (templateCards.empty())
            return;
        args.Handled(true);
        auto const &[index, card] = *templateCards.begin();
        if (args.Key() == Key::Down)
            card.Focus(X::FocusState::Keyboard);
        else if (!args.KeyStatus().WasKeyDown)
        {
            detail = index;
            drawCatalog();
            button(L"ApplyTemplate").Focus(X::FocusState::Keyboard);
            control<C::ScrollViewer>(L"MarketView").ChangeView(nullptr, 0.0, nullptr, true);
        }
    });
    auto search = control<C::TextBox>(L"Search");
    search.GotFocus([this](auto &&, auto &&) { show(L"SearchKey", false); });
    search.LostFocus([this](auto &&, auto &&) {
        show(L"SearchKey", control<C::TextBox>(L"Search").Text().empty());
        highlightResult(-1);
    });
    search.TextChanged([this](auto &&, auto &&) {
        auto field = control<C::TextBox>(L"Search");
        show(L"SearchKey", field.Text().empty() && field.FocusState() == X::FocusState::Unfocused);
        if (!field.Text().empty())
            historyOpen = true;
        searchIndex = -1;
        render();
    });
    search.KeyDown([this](auto &&, X::Input::KeyRoutedEventArgs const &args) {
        if (inputBusy() || visible.empty())
            return;
        if (args.Key() == Key::Enter)
        {
            args.Handled(true);
            auto t = visible[searchIndex >= 0 && searchIndex < (int)visible.size() ? searchIndex : 0];
            selectTask(t);
            focusEditor();
            return;
        }
        if (args.Key() != Key::Up && args.Key() != Key::Down)
            return;
        args.Handled(true);
        historyOpen = true;
        drawHistory();
        int size = (int)visible.size();
        highlightResult(args.Key() == Key::Down ? (searchIndex + 1) % size
                        : searchIndex <= 0      ? size - 1
                                                : searchIndex - 1);
        list().ScrollIntoView(list().Items().GetAt(searchIndex));
    });
    control<C::TextBox>(L"Line").KeyDown([this](auto &&, X::Input::KeyRoutedEventArgs const &args) {
        if (args.Key() != Key::Enter || inputBusy() || tab != L"Console")
            return;
        args.Handled(true);
        if (!args.KeyStatus().WasKeyDown)
            action(L"Enter");
    });
}
void setupLogView()
{
    logUpdates = queue.CreateTimer();
    logUpdates.Interval(std::chrono::milliseconds(60));
    logUpdates.IsRepeating(false);
    logUpdates.Tick([this](auto &&, auto &&) {
        if (tab != L"Console" || !selected)
            return;
        auto key = sessionId();
        if (clippedLogs.contains(key))
            text(L"PaneNote",
                 english ? L"Showing the latest 64,000 characters." : L"仅保留最近的 64,000 个字符。");
        text(L"Details", output[key]);
        scrollLog();
    });
    auto log = control<C::ScrollViewer>(L"LogView");
    log.ViewChanged([this](auto const &sender, auto &&) {
        auto view = sender.template as<C::ScrollViewer>();
        if (tab != L"Console" || !pane || view.ViewportHeight() <= 0)
            return;
        // Reflow and an in-flight ChangeView can leave the old bottom above the new bottom.
        // Only an actual move up should interrupt live output.
        double offset = view.VerticalOffset();
        if (view.ScrollableHeight() - offset < 24)
            followLog = true;
        else if (offset + 1 < lastLogOffset)
            followLog = false;
        lastLogOffset = offset;
        show(L"LogLatest", !followLog);
    });
    control<C::TextBlock>(L"Details").SizeChanged([this](auto &&, auto &&) { scrollLog(); });
    log.SizeChanged([this](auto &&, auto &&) { scrollLog(); });
}
winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer logUpdates{nullptr};
double lastLogOffset = 0;
bool followLog = true;
wstring logTask;
void scrollLog()
{
    if (!followLog || tab != L"Console" || !pane)
        return;
    queue.TryEnqueue([this] {
        if (!followLog || tab != L"Console" || !pane)
            return;
        auto view = control<C::ScrollViewer>(L"LogView");
        view.ChangeView(nullptr, view.ScrollableHeight(), nullptr, true);
        show(L"LogLatest", false);
    });
}
