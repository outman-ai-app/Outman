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
             {L"Start", L"Shift+Enter"}, {L"Send", L"Shift+Enter"}, {L"Stop", L"Ctrl+Shift+F6"},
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
std::set<wstring> pendingSends;
std::map<wstring, wstring> draftSendErrors;
bool submittingDraft()
{
    return pendingSends.contains(draftKey());
}
wstring chatHint()
{
    if (agent().SelectedIndex() < 0 && !selected)
        return english ? L"Choose a CLI in Settings → Agents." : L"请在设置 → 智能体中选择所需的 CLI。";
    if (!selected && pick(L"ComposerChannel") <= 0)
        return channels.Size() ? (english ? L"Select a saved provider to chat without a project." : L"请选择已保存的服务商，直接开始对话。")
                               : (english ? L"Add a provider in Settings to start chatting." : L"请先在设置 → 模型服务商中添加渠道。");
    return english ? L"Only messages are shared with your provider. No project files or tools."
                   : L"仅向所选服务商发送对话内容，不读取项目文件或执行命令。";
}
bool canSubmit()
{
    if ((selected && selected.GetNamedBoolean(L"archived")) || historyOnly() || submittingDraft() || !ready || (!isChat() && (!project || !gitReady)))
        return false;
    if (demo)
        return true;
    if (!selected)
        return agent().SelectedIndex() >= 0 && (!isChat() || pick(L"ComposerChannel") > 0);
    for (auto a : installed)
        if (get(a.GetObject(), L"id") == get(selected, L"agent"))
            return a.GetObject().GetNamedBoolean(L"available");
    return false;
}
wstring retryDraft;
void updateDraft()
{
    auto draft = goal().Text();
    auto sendError = draftSendErrors.find(draftKey());
    bool showSendError = sendError != draftSendErrors.end() && !draft.empty();
    show(L"DraftSendError", showSendError);
    if (showSendError)
    {
        auto message = (english ? L"Send failed. "s : L"发送失败。 "s) + actionErrorMessage(sendError->second);
        auto notice = control<C::TextBlock>(L"DraftSendError");
        if (notice.Text() != message)
            notice.Text(message);
    }
    if (ready && isChat())
        text(L"Hint", chatHint());
    if (!retryDraft.empty() && (retryDraft != draftKey() || draft.empty()))
        retryDraft.clear();
    show(L"RetryHint", !retryDraft.empty());
    if (!retryDraft.empty())
        text(L"RetryHint", english ? L"Only the failed message was copied. Review the model before sending."
                                  : L"仅带入失败消息，不复制会话历史和工作目录改动。发送前请核对模型。");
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
struct ComposerSettings
{
    int permission = 1, effort = 0;
    bool plan = false, fast = false;
    wstring model;
};
std::map<wstring, ComposerSettings> settingsByDraft;
// Reopening an inspection must never silently switch it to a writable turn.
static ComposerSettings safeSettings(JsonObject const &run)
{
    ComposerSettings opts;
    if (run.HasKey(L"options"))
    {
        auto original = run.GetNamedObject(L"options");
        opts.plan = get(original, L"collaborationMode") == L"plan";
        if (!opts.plan && get(original, L"permissionMode") == L"read-only")
            opts.permission = 0;
    }
    return opts;
}
bool codexComposer()
{
    if (demo)
        return false;
    if (selected)
        return get(selected, L"agent") == L"codex" && !busy(get(selected, L"status"));
    return agent().SelectedIndex() >= 0 && unbox_value<hstring>(agent().SelectedItem()) == L"codex";
}
wstring permissionName(int i)
{
    static const wchar_t *zh[] = {L"只读", L"工作区访问", L"自动审查", L"完全访问"};
    static const wchar_t *en[] = {L"Read only", L"Workspace", L"Auto review", L"Full access"};
    return english ? en[i] : zh[i];
}
static constexpr const wchar_t *effortIds[] = {L"", L"low", L"medium", L"high", L"xhigh", L"max",
                                               L"ultra", L"persistent", L"none", L"minimal"};
wstring cliModel;
struct ModelOptions
{
    wstring model;
    std::set<wstring> efforts{L""};
    bool fast = false, known = false;
};
ModelOptions activeOptions()
{
    ModelOptions result;
    result.model = pick(L"ComposerChannel") > 0 || (selected && !get(selected, L"provider").empty())
        ? wstring(control<C::ComboBox>(L"ComposerModel").Text()) : cliModel;
    if (result.model.empty())
        return result;
    for (auto entry : installed)
    {
        auto info = entry.GetObject();
        if (get(info, L"id") != L"codex" || !info.HasKey(L"models"))
            continue;
        for (auto row : info.GetNamedArray(L"models"))
        {
            auto model = row.GetObject();
            if (get(model, L"model") != result.model)
                continue;
            result.known = true;
            result.fast = model.GetNamedBoolean(L"fast", false);
            for (auto effort : model.GetNamedArray(L"efforts"))
                result.efforts.insert(wstring(effort.GetString()));
            return result;
        }
    }
    return result;
}
void reconcileOptions(ComposerSettings &opts, ModelOptions const &model)
{
    // A priority request must never follow a model switch implicitly.
    if (model.model != opts.model || !model.fast)
        opts.fast = false;
    opts.model = model.model;
    if (!model.efforts.contains(effortIds[opts.effort]))
        opts.effort = 0;
}
wstring effortName(int i)
{
    static const wchar_t *zh[] = {L"自动", L"低", L"中", L"高", L"极高", L"最大 · Max", L"超强 · Ultra",
                                  L"持续 · Persistent", L"关闭", L"最低"};
    static const wchar_t *en[] = {L"Auto", L"Low", L"Medium", L"High", L"Extra high", L"Max", L"Ultra",
                                  L"Persistent", L"Off", L"Minimal"};
    return english ? en[i] : zh[i];
}
void updateRunSettings()
{
    bool visible = codexComposer();
    for (auto key : {L"PermissionPicker", L"CollaborationPicker", L"RunOptions"})
        button(key).IsEnabled(!submittingDraft());
    show(L"RunSettings", visible || isChat());
    show(L"ChatBadge", isChat());
    text(L"ChatLabel", english ? L"Chat" : L"普通对话");
    show(L"PermissionPicker", !isChat());
    show(L"CollaborationPicker", !isChat());
    show(L"RunOptions", visible);
    if (!visible)
        return;
    auto [it, inserted] = settingsByDraft.try_emplace(draftKey());
    if (inserted && selected)
    {
        auto runs = selected.GetNamedArray(L"runs");
        if (runs.Size())
            it->second = safeSettings(runs.GetAt(runs.Size() - 1).GetObject());
    }
    auto &opts = it->second;
    reconcileOptions(opts, activeOptions());
    auto access = permissionName(opts.plan ? 0 : opts.permission);
    auto mode = opts.plan ? (english ? L"Plan" : L"计划") : (english ? L"Default" : L"默认");
    auto effort = effortName(opts.effort);
    bool compact = control<C::Grid>(L"MainPanel").ActualWidth() < 550;
    text(L"PermissionLabel", access);
    text(L"CollaborationLabel", mode);
    text(L"RunOptionsLabel", (compact ? L""s : english ? L"Reasoning · "s : L"思考强度 · "s) + effort);
    show(L"FastIndicator", opts.fast);
    using A = X::Automation::AutomationProperties;
    A::SetName(button(L"PermissionPicker"), (english ? L"Permissions · "s : L"权限模式 · "s) + access);
    A::SetName(button(L"CollaborationPicker"), (english ? L"Collaboration · "s : L"协作模式 · "s) + mode);
    A::SetName(button(L"RunOptions"), (english ? L"Reasoning · "s : L"思考强度 · "s) + effort +
                 (opts.fast ? (english ? L" · Fast" : L" · 快速模式") : L""));
    button(L"PermissionPicker").Foreground(tone(!opts.plan && opts.permission == 3 ? L"FailColor" : L"History"));
    button(L"CollaborationPicker").Foreground(tone(opts.plan ? L"BlueBrush" : L"History"));
}
void showRunMenu(hstring id)
{
    if (!codexComposer() || submittingDraft() || (isChat() && id != L"RunOptions"))
        return;
    auto key = draftKey();
    auto model = activeOptions();
    auto &opts = settingsByDraft[key];
    reconcileOptions(opts, model);
    C::MenuFlyout menu;
    auto choice = [&](wstring uid, wstring title, bool checked, std::function<void(ComposerSettings &)> change,
                      bool danger = false, hstring glyph = L"") {
        C::MenuFlyoutItem item;
        item.Text(title);
        X::Automation::AutomationProperties::SetAutomationId(item, uid);
        if (!glyph.empty())
        {
            C::FontIcon icon;
            icon.Glyph(glyph);
            item.Icon(icon);
        }
        if (checked)
        {
            item.KeyboardAcceleratorTextOverride(L"✓");
            item.Foreground(tone(L"BlueBrush"));
        }
        if (danger)
            item.Foreground(tone(L"FailColor"));
        item.Click([this, key, change](auto &&, auto &&) {
            if (key != draftKey() || !codexComposer())
                return;
            change(settingsByDraft[key]);
            updateRunSettings();
        });
        menu.Items().Append(item);
    };
    auto heading = [&](wstring title) {
        C::MenuFlyoutItem item;
        item.Text(title);
        item.IsEnabled(false);
        menu.Items().Append(item);
    };
    if (id == L"PermissionPicker")
    {
        heading(english ? L"Permissions     Shift+Tab" : L"权限模式     Shift+Tab 切换");
        static const wchar_t *icons[] = {L"\xEA18", L"\xE70F", L"\xE9D5", L"\xE7BA"};
        for (int i = 0; i < 4; ++i)
        {
            if (i == 3)
                menu.Items().Append(C::MenuFlyoutSeparator());
            choice(L"Permission" + std::to_wstring(i), permissionName(i), (opts.plan ? 0 : opts.permission) == i,
                   [i](auto &o) { o.permission = i; if (i != 0) o.plan = false; }, i == 3, icons[i]);
        }
        if (opts.plan)
            heading(english ? L"Changing access exits Plan" : L"选择其他权限会退出计划模式");
    }
    else if (id == L"CollaborationPicker")
    {
        heading(english ? L"Collaboration" : L"协作模式");
        choice(L"ModeDefault", english ? L"Default" : L"默认", !opts.plan, [](auto &o) { o.plan = false; });
        choice(L"ModePlan", english ? L"Plan · read only" : L"计划 · 先做计划再改动", opts.plan,
               [](auto &o) { o.plan = true; if (o.permission > 1) o.permission = 1; });
    }
    else
    {
        heading(english ? L"Reasoning effort" : L"思考强度");
        for (int i : {0, 8, 9, 1, 2, 3, 4, 5, 6, 7})
            if (model.efforts.contains(effortIds[i]))
                choice(L"Effort" + std::to_wstring(i), effortName(i), opts.effort == i, [i](auto &o) { o.effort = i; });
        menu.Items().Append(C::MenuFlyoutSeparator());
        C::ToggleMenuFlyoutItem fast;
        fast.Text(english ? L"Fast mode" : L"快速模式");
        C::FontIcon bolt;
        bolt.Glyph(L"\xE945");
        fast.Icon(bolt);
        fast.IsChecked(opts.fast);
        fast.IsEnabled(model.fast);
        X::Automation::AutomationProperties::SetAutomationId(fast, L"FastMode");
        fast.Click([this, key, id = model.model](auto &&, auto &&) {
            if (key != draftKey() || !codexComposer() || activeOptions().model != id)
                return;
            auto &o = settingsByDraft[key];
            o.fast = !o.fast;
            updateRunSettings();
        });
        menu.Items().Append(fast);
        if (!model.known)
            heading(model.model.empty() ? (english ? L"Select a model first" : L"请先选择模型")
                                        : (english ? L"Capabilities unknown · Auto only" : L"未识别模型能力，仅使用自动档"));
        else if (!model.fast)
            heading(english ? L"No priority tier for this model" : L"此模型未提供快速模式");
        else
            heading(english ? L"Priority may cost more" : L"需渠道支持，可能产生额外费用");
    }
    menu.ShowAt(button(id));
}
static JsonObject requestOptions(ComposerSettings opts)
{
    static const wchar_t *permissions[] = {L"read-only", L"workspace-write", L"auto-review", L"full-access"};
    JsonObject result;
    field(result, L"permissionMode", permissions[opts.plan ? 0 : opts.permission]);
    field(result, L"collaborationMode", opts.plan ? L"plan" : L"default");
    if (opts.effort)
        field(result, L"reasoningEffort", effortIds[opts.effort]);
    result.SetNamedValue(L"fastMode", JsonValue::CreateBooleanValue(opts.fast));
    return result;
}
void connectInput()
{
    root.GotFocus([this](auto &&, auto &&) { ++inputIntent; });
    connectPlanEditor();
    using Key = winrt::Windows::System::VirtualKey;
    for (auto id :
         {L"Goal", L"Line", L"Search", L"PlanName", L"PlanTime", L"PlanGoal", L"PlanCron", L"PlanInterval", L"MarketSearch", L"BaseRef",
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
                    if (generation != compositionGeneration || composing != sender) return;
                    if (sender.Name() == L"Line" && page == L"Workspace" && tab == L"Console" && selected &&
                        output[sessionId()].alternateScreen && !sender.Text().empty() && shellIds.contains(sessionId()))
                    {
                        terminals.at(sessionId())->send(to_string(sender.Text()));
                        sender.Text(L"");
                    }
                    composing = nullptr;
                });
        });
        box.LostFocus([this](auto const &sender, auto &&) {
            if (composing && composing == sender.template try_as<C::TextBox>())
                composing = nullptr;
        });
    }
    control<C::TextBox>(L"Line").TextChanged([this](auto &&sender, auto &&) {
        auto box = sender.template as<C::TextBox>();
        auto key = sessionId();
        if (box.Text().empty() || page != L"Workspace" || tab != L"Console" || !selected ||
            !shellIds.contains(key) || !output[key].alternateScreen || (composing && composing == sender))
            return;
        auto value = box.Text();
        if (!terminalText::validInput(std::wstring_view(value))) return;
        terminals.at(key)->send(to_string(value));
        box.Text(L"");
    });
    for (auto id : {L"ChannelName", L"Model", L"Endpoint"})
        control<C::TextBox>(id).TextChanged([this](auto &&, auto &&) {
            if (!channelError.empty() && channelError != L"interrupted")
                channelIssue(L"");
        });
    control<C::PasswordBox>(L"Secret").PasswordChanged([this](auto &&, auto &&) {
        if (channelError == L"key" || (channelError == L"interrupted" && ready))
            channelIssue(L"");
    });
    for (auto id : {L"PermissionPicker", L"CollaborationPicker", L"RunOptions"})
        button(id).Click([this, id](auto &&, auto &&) { showRunMenu(id); });
    control<C::ComboBox>(L"ComposerModel").RegisterPropertyChangedCallback(
        C::ComboBox::TextProperty(), [this](auto &&, auto &&) {
            if (ready && !updatingRoute && codexComposer())
                updateRunSettings();
        });
    agent().SelectionChanged([this](auto &&, auto &&) { fitComposer(); updateDraft(); });
    goal().TextChanged([this](auto &&, auto &&) { ++inputIntent; updateDraft(); });
    // A multiline TextBox can consume Enter before a window accelerator sees it.
    // Keep this binding local so terminal, dialog and IME input cannot submit a task.
    goal().PreviewKeyDown([this](auto &&, X::Input::KeyRoutedEventArgs const &args) {
        if (args.Key() == Key::Tab && GetKeyState(VK_SHIFT) < 0 && GetKeyState(VK_CONTROL) >= 0 &&
            GetKeyState(VK_MENU) >= 0 && page == L"Workspace" && !inputBusy() && !isChat() && !submittingDraft() && codexComposer())
        {
            args.Handled(true);
            if (!args.KeyStatus().WasKeyDown)
            {
                auto &o = settingsByDraft[draftKey()];
                o.permission = o.plan ? 1 : (o.permission + 1) % 3;
                o.plan = false;
                updateRunSettings();
            }
            return;
        }
        if (args.Key() != Key::Enter || page != L"Workspace" || smallNav || inputBusy() ||
            GetKeyState(VK_SHIFT) >= 0 || GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0 ||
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
        highlightResult(-1);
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
    control<C::TextBox>(L"Line").Paste([this](auto &&, C::TextControlPasteEventArgs const &args) {
        args.Handled(true);
        pasteShell();
    });
    control<C::TextBox>(L"Line").PreviewKeyDown([this](auto &&, X::Input::KeyRoutedEventArgs const &args) {
        auto key = sessionId();
        if (page == L"Workspace" && tab == L"Console" && selected && shellIds.contains(key) &&
            output[key].alternateScreen && !args.KeyStatus().WasKeyDown)
        {
            using Key = winrt::Windows::System::VirtualKey;
            std::string sequence;
            int modifier = 1 + (GetKeyState(VK_SHIFT) < 0 ? 1 : 0) +
                           (GetKeyState(VK_MENU) < 0 ? 2 : 0) +
                           (GetKeyState(VK_CONTROL) < 0 ? 4 : 0);
            auto modified = [&](char final) {
                return std::string("\x1b[1;") + std::to_string(modifier) + final;
            };
            auto navigation = output[key].applicationCursor ? std::string("\x1bO") : std::string("\x1b[");
            switch (args.Key())
            {
            case Key::Up: sequence = modifier == 1 ? navigation + "A" : modified('A'); break;
            case Key::Down: sequence = modifier == 1 ? navigation + "B" : modified('B'); break;
            case Key::Right: sequence = modifier == 1 ? navigation + "C" : modified('C'); break;
            case Key::Left: sequence = modifier == 1 ? navigation + "D" : modified('D'); break;
            case Key::Home: sequence = modifier == 1 ? "\x1b[H" : modified('H'); break;
            case Key::End: sequence = modifier == 1 ? "\x1b[F" : modified('F'); break;
            case Key::Insert: sequence = modifier == 1 ? "\x1b[2~" : "\x1b[2;" + std::to_string(modifier) + "~"; break;
            case Key::Delete: sequence = modifier == 1 ? "\x1b[3~" : "\x1b[3;" + std::to_string(modifier) + "~"; break;
            case Key::PageUp: sequence = modifier == 1 ? "\x1b[5~" : "\x1b[5;" + std::to_string(modifier) + "~"; break;
            case Key::PageDown: sequence = modifier == 1 ? "\x1b[6~" : "\x1b[6;" + std::to_string(modifier) + "~"; break;
            case Key::Tab: sequence = GetKeyState(VK_SHIFT) < 0 ? "\x1b[Z" : "\t"; break;
            case Key::Back: sequence = GetKeyState(VK_MENU) < 0 ? "\x1b\x7f" : "\x7f"; break;
            case Key::Escape: sequence = "\x1b"; break;
            case Key::F1: sequence = modifier == 1 ? "\x1bOP" : modified('P'); break;
            case Key::F2: sequence = modifier == 1 ? "\x1bOQ" : modified('Q'); break;
            case Key::F3: sequence = modifier == 1 ? "\x1bOR" : modified('R'); break;
            case Key::F4: sequence = modifier == 1 ? "\x1bOS" : modified('S'); break;
            case Key::F5: sequence = modifier == 1 ? "\x1b[15~" : "\x1b[15;" + std::to_string(modifier) + "~"; break;
            case Key::F6: sequence = modifier == 1 ? "\x1b[17~" : "\x1b[17;" + std::to_string(modifier) + "~"; break;
            case Key::F7: sequence = modifier == 1 ? "\x1b[18~" : "\x1b[18;" + std::to_string(modifier) + "~"; break;
            case Key::F8: sequence = modifier == 1 ? "\x1b[19~" : "\x1b[19;" + std::to_string(modifier) + "~"; break;
            case Key::F9: sequence = modifier == 1 ? "\x1b[20~" : "\x1b[20;" + std::to_string(modifier) + "~"; break;
            case Key::F10: sequence = modifier == 1 ? "\x1b[21~" : "\x1b[21;" + std::to_string(modifier) + "~"; break;
            case Key::F11: sequence = modifier == 1 ? "\x1b[23~" : "\x1b[23;" + std::to_string(modifier) + "~"; break;
            case Key::F12: sequence = modifier == 1 ? "\x1b[24~" : "\x1b[24;" + std::to_string(modifier) + "~"; break;
            default: break;
            }
            auto virtualKey = (int)args.Key();
            if (sequence.empty() && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 &&
                virtualKey >= 'A' && virtualKey <= 'Z')
                sequence.push_back((char)(virtualKey - 'A' + 1));
            else if (sequence.empty() && GetKeyState(VK_MENU) < 0 && virtualKey >= 'A' && virtualKey <= 'Z')
                sequence = std::string("\x1b") + (char)(virtualKey + (GetKeyState(VK_SHIFT) < 0 ? 32 : 0));
            if (!sequence.empty())
            {
                args.Handled(true);
                terminals.at(key)->send(sequence);
                return;
            }
        }
        if (args.Key() == Key::C && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 &&
            GetKeyState(VK_SHIFT) >= 0 && !inputBusy() && tab == L"Console" &&
            !control<C::TextBox>(L"Line").SelectionLength())
        {
            args.Handled(true);
            if (!args.KeyStatus().WasKeyDown)
                action(L"Break");
            return;
        }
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
        paintShell(sessionId());
        scrollLog();
    });
    auto log = control<C::ScrollViewer>(L"LogView");
    log.ViewChanged([this](auto const &sender, auto &&) {
        auto view = sender.template as<C::ScrollViewer>();
        if (tab == L"Diff" && diffReady && pane && !diffPositioning && view.ViewportHeight() > 0)
            (rawDiff ? rawOffset : fileOffset) = view.VerticalOffset();
        if (tab != L"Console" || !pane || view.ViewportHeight() <= 0 || restoringShell ||
            logTask.empty() || logTask != sessionId())
            return;
        // Reflow and an in-flight ChangeView can leave the old bottom above the new bottom.
        // Only an actual move up should interrupt live output.
        double offset = view.VerticalOffset();
        if (view.ScrollableHeight() - offset < 24)
            followLog = true;
        else if (offset + 1 < lastLogOffset)
            followLog = false;
        lastLogOffset = offset;
        if (followLog) shellOffsets.erase(logTask);
        else shellOffsets[logTask] = offset;
        show(L"LogLatest", !followLog);
    });
    control<C::TextBlock>(L"Details").SizeChanged([this](auto &&, auto &&) { scrollLog(); });
    log.SizeChanged([this](auto &&, auto &&) { resizeShell(); scrollLog(); });
}
void resizeShell()
{
    if (!selected || tab != L"Console" || !pane || page != L"Workspace")
        return;
    auto shell = terminals.find(sessionId());
    auto view = control<C::ScrollViewer>(L"LogView");
    if (shell == terminals.end() || view.ActualWidth() < 100 || view.ActualHeight() < 100)
        return;
    auto details = control<C::TextBlock>(L"Details");
    C::TextBlock ruler;
    ruler.FontFamily(details.FontFamily());
    ruler.FontSize(details.FontSize());
    ruler.Text(L"0000000000");
    ruler.Measure({1000, 1000});
    double cell = std::max(1., ruler.DesiredSize().Width / 10.);
    auto cols = (short)std::clamp((view.ActualWidth() - 40.) / cell, 10., 1000.);
    auto rows = (short)std::clamp((view.ActualHeight() - 80.) / details.LineHeight(), 2., 500.);
    try
    {
        shell->second->resize(cols, rows);
        output[sessionId()].screenRows = rows;
        output[sessionId()].screenColumns = cols;
        X::Automation::AutomationProperties::SetItemStatus(
            view, to_hstring(cols) + L"x" + to_hstring(rows) +
            (output[sessionId()].alternateScreen ? L" · screen" : L" · log"));
    }
    catch (hresult_error const &)
    {
        text(L"Status", english ? L"Could not resize terminal" : L"终端尺寸调整失败");
    }
}
winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer logUpdates{nullptr};
double lastLogOffset = 0;
bool followLog = true;
wstring logTask;
std::map<wstring, double> shellOffsets;
uint64_t logGeneration = 0;
bool restoringShell = false;
void bindShellLog()
{
    auto key = tab == L"Console" && selected ? sessionId() : L""s;
    if (key == logTask) return;
    logTask = key;
    ++logGeneration;
    followLog = !shellOffsets.contains(key);
    lastLogOffset = followLog ? 0 : shellOffsets.at(key);
    restoringShell = !followLog;
    if (!restoringShell) return;
    queue.TryEnqueue([this, generation = logGeneration] {
        if (generation != logGeneration) return;
        if (!followLog && tab == L"Console" && logTask == sessionId())
        {
            auto view = control<C::ScrollViewer>(L"LogView");
            view.UpdateLayout();
            view.ChangeView(nullptr, std::min(lastLogOffset, view.ScrollableHeight()), nullptr, true);
        }
        restoringShell = false;
    });
}
void scrollLog()
{
    if (!followLog || tab != L"Console" || !pane)
        return;
    queue.TryEnqueue([this, generation = logGeneration] {
        if (generation != logGeneration || !followLog || tab != L"Console" || !pane)
            return;
        auto view = control<C::ScrollViewer>(L"LogView");
        view.ChangeView(nullptr, view.ScrollableHeight(), nullptr, true);
        show(L"LogLatest", false);
    });
}
