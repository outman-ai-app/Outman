// Shared native prompt. Keyboard confirmation always defaults to the non-destructive action.
C::ContentDialog prompt(hstring title, hstring glyph, hstring primary, bool warning = false)
{
    C::ContentDialog dialog;
    dialog.XamlRoot(root.XamlRoot());
    dialog.RequestedTheme(root.ActualTheme());
    dialog.CornerRadius({16, 16, 16, 16});
    C::Grid heading;
    heading.ColumnSpacing(12);
    C::ColumnDefinition fit;
    fit.Width({1, X::GridUnitType::Auto});
    heading.ColumnDefinitions().Append(fit);
    heading.ColumnDefinitions().Append(C::ColumnDefinition());
    C::Border badge;
    badge.Width(36);
    badge.Height(36);
    badge.CornerRadius({11, 11, 11, 11});
    badge.Background(control<C::Border>(L"ActiveBrush").Background());
    C::FontIcon icon;
    icon.Glyph(glyph);
    icon.FontSize(19);
    icon.Foreground(tone(warning ? L"FailColor" : L"BlueBrush"));
    badge.Child(icon);
    heading.Children().Append(badge);
    auto name = note(wstring(title), 19);
    name.VerticalAlignment(X::VerticalAlignment::Center);
    C::Grid::SetColumn(name, 1);
    heading.Children().Append(name);
    dialog.Title(heading);
    X::Automation::AutomationProperties::SetName(dialog, title);
    dialog.PrimaryButtonText(primary);
    dialog.PrimaryButtonStyle(button(L"Deny").Style());
    dialog.CloseButtonStyle(button(L"Allow").Style());
    dialog.CloseButtonText(primary.empty() ? (english ? L"Close" : L"关闭") : (english ? L"Cancel" : L"取消"));
    dialog.DefaultButton(C::ContentDialogButton::Close);
    return dialog;
}
C::ScrollViewer preview(wstring value)
{
    C::ScrollViewer scroll;
    scroll.MaxHeight(155);
    scroll.Padding({14, 12, 14, 12});
    scroll.Background(control<C::Grid>(L"NoticePanel").Background());
    scroll.CornerRadius({9, 9, 9, 9});
    scroll.Content(prose(value, true));
    return scroll;
}
void styleDecision(C::ContentDialog const &dialog)
{
    dialog.PrimaryButtonStyle(button(L"Allow").Style());
    dialog.CloseButtonStyle(button(L"Deny").Style());
    auto surface = control<C::Grid>(L"DragRegion").Background();
    dialog.Background(surface);
    // WinUI uses AccentButtonStyle for the default (Cancel) action.
    auto colors = dialog.Resources();
    colors.Insert(box_value(L"AccentButtonBackground"), surface);
    colors.Insert(box_value(L"AccentButtonForeground"), tone(L"Title"));
    colors.Insert(box_value(L"AccentButtonBorderBrush"), control<C::Border>(L"Composer").BorderBrush());
}
winrt::fire_and_forget reviewCurrent()
{
    if (dialogOpen || !ready || !selected || get(selected, L"status") != L"needs_review") co_return;
    auto reports = selected.GetNamedArray(L"reports");
    if (!reports.Size()) co_return;
    auto report = reports.GetAt(reports.Size() - 1).GetObject();
    auto taskId = sessionId();
    auto taskVersion = selected.GetNamedNumber(L"version");
    auto generation = connectionGeneration;
    dialogOpen = true;
    try
    {
        auto dialog = prompt(english ? L"Review latest result" : L"验收最新结果", L"\uE9D5",
                             english ? L"Accept" : L"确认通过");
        styleDecision(dialog);
        dialog.SecondaryButtonText(english ? L"Return" : L"退回修改");
        C::StackPanel body;
        body.Spacing(10);
        body.Children().Append(note(english ? L"Request for this turn" : L"本轮要求", 13, true));
        body.Children().Append(preview(reviewGoal(selected, report)));
        auto checks = report.GetNamedArray(L"checks"), files = report.GetNamedArray(L"files");
        wstring evidence = std::to_wstring(files.Size()) + (english ? L" changed files" : L" 个文件变更");
        evidence += checks.Size() ? (english ? L" · Automated checks passed" : L" · 自动检查已通过")
                                  : (english ? L" · No automated checks ran" : L" · 未执行自动检查");
        body.Children().Append(note(evidence, 14));
        C::TextBox reason;
        reason.MaxLength(500);
        reason.Header(box_value(hstring(english ? L"Review notes" : L"验收意见")));
        reason.PlaceholderText(english ? L"What did you verify or what needs work?" : L"写下核对结果或需要修改的地方");
        reason.TextWrapping(X::TextWrapping::Wrap);
        X::Automation::AutomationProperties::SetAutomationId(reason, L"ReviewNotes");
        body.Children().Append(reason);
        body.Children().Append(note(english ? L"Only this snapshot is reviewed. If you return it, notes are sent when you request a repair."
                                           : L"结论只针对本次快照。退回后，手动发起修复时才会将意见交给模型。", 13, true));
        dialog.Content(body);
        auto result = co_await dialog.ShowAsync();
        if (result != C::ContentDialogResult::None)
        {
            if (!ready || generation != connectionGeneration || taskId != sessionId() ||
                !selected || taskVersion != selected.GetNamedNumber(L"version"))
                actionError(L"STALE_VERSION");
            else
            {
                bool accept = result == C::ContentDialogResult::Primary;
                wstring notes(reason.Text());
                if (notes.find_first_not_of(L" \t\r\n") == wstring::npos)
                    notes = english ? L"No notes added" : L"未填写意见";
                action(accept ? L"ApproveReview" : L"RejectReview", L"", notes);
            }
        }
    }
    catch (...) { actionError(L"REVIEW_FAILED"); }
    dialogOpen = false;
}
// Bind the decision to the exact folder and service instance shown in the dialog.
winrt::fire_and_forget confirmProject(wstring path)
{
    if (dialogOpen || !ready || path.empty())
        co_return;
    dialogOpen = true;
    try
    {
        auto api = service;
        auto generation = connectionGeneration;
        auto dialog = prompt(english ? L"Trust this project?" : L"信任此项目？", L"\uEA18",
                             english ? L"Trust and open" : L"信任并打开");
        styleDecision(dialog);
        auto inset = control<C::Border>(L"RailTop").Background();
        C::StackPanel body;
        body.Spacing(16);
        C::Grid folder;
        folder.Padding({14, 12, 14, 12});
        folder.ColumnSpacing(12);
        folder.CornerRadius({11, 11, 11, 11});
        folder.Background(inset);
        C::ColumnDefinition fit;
        fit.Width({1, X::GridUnitType::Auto});
        folder.ColumnDefinitions().Append(fit);
        folder.ColumnDefinitions().Append(C::ColumnDefinition());
        C::FontIcon icon;
        icon.Glyph(L"\uE8B7");
        icon.Foreground(tone(L"BlueBrush"));
        icon.FontSize(20);
        folder.Children().Append(icon);
        C::StackPanel details;
        details.Spacing(4);
        details.Children().Append(note(fs::path(path).filename().wstring(), 16));
        auto address = note(path, 13);
        address.Foreground(button(L"Open").Foreground());
        address.IsTextSelectionEnabled(true);
        X::Automation::AutomationProperties::SetAutomationId(address, L"TrustPath");
        details.Children().Append(address);
        C::Grid::SetColumn(details, 1);
        folder.Children().Append(details);
        body.Children().Append(folder);
        auto explanation = note(english
            ? L"Outman can run code in this project. When you send a task, the selected model provider receives the context needed to complete it."
            : L"信任后，Outman 可以运行此项目中的代码。发送任务时，所选模型服务商会收到完成任务所需的上下文。");
        explanation.LineHeight(23);
        body.Children().Append(explanation);
        dialog.Content(body);
        auto result = co_await dialog.ShowAsync();
        if (result == C::ContentDialogResult::Primary && ready && api == service && generation == connectionGeneration)
        {
            text(L"Status", english ? L"Opening project…" : L"正在打开项目…");
            auto q = queue;
            std::thread([this, api, q, path, generation] {
                init_apartment();
                JsonObject projectInfo{nullptr};
                wstring error;
                try
                {
                    JsonObject b;
                    version(b, 0);
                    field(b, L"root", path);
                    b.SetNamedValue(L"trusted", JsonValue::CreateBooleanValue(true));
                    projectInfo = api->call(L"projects", b).GetNamedObject(L"project");
                }
                catch (hresult_error const &e) { error = e.message(); }
                catch (...) { error = L"OPERATION_FAILED"; }
                q.TryEnqueue([this, api, generation, projectInfo, error] {
                    if (!ready || api != service || generation != connectionGeneration)
                        return;
                    if (!projectInfo)
                        return actionError(error);
                    rememberProject(projectInfo);
                    syncProjectPicker(true);
                    auto id = get(projectInfo, L"id");
                    if (id == activeProjectId())
                    {
                        project = projectInfo;
                        readBranches();
                    }
                    switchProject(id, true);
                });
            }).detach();
        }
    }
    catch (...) { actionError(L"OPERATION_FAILED"); }
    dialogOpen = false;
}
winrt::fire_and_forget showLocalPath(wstring path)
{
    if (dialogOpen)
        co_return;
    dialogOpen = true;
    try
    {
        auto dialog = prompt(english ? L"Local file" : L"本机文件", L"\uE8A5", L"");
        dialog.Content(preview(path));
        co_await dialog.ShowAsync();
    }
    catch (...)
    {
        diagnostic("Cannot show file path");
    }
    dialogOpen = false;
}
// Never infer consent for a different request after a refresh, timeout or reconnect.
wstring submittingApproval;
uint64_t connectionGeneration = 0;
JsonObject pendingApproval()
{
    if (selected && get(selected, L"status") == L"waiting_approval")
        for (auto value : selected.GetNamedArray(L"approvals"))
        {
            auto a = value.GetObject();
            if (!a.HasKey(L"decision"))
                return a;
        }
    return nullptr;
}
bool stillPending(JsonObject const &a)
{
    auto current = pendingApproval();
    if (!current || !ready || page != L"Workspace" || get(current, L"id") != get(a, L"id") ||
        get(current, L"native") != get(a, L"native") || get(current, L"runId") != get(a, L"runId") ||
        get(current, L"summary") != get(a, L"summary"))
        return false;
    auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::system_clock::now().time_since_epoch())
                   .count();
    return current.GetNamedNumber(L"expires", 0) > now;
}
void renderApproval()
{
    auto a = pendingApproval();
    show(L"Decision", !!a);
    if (!a)
        return;
    bool enabled = submittingApproval.empty() && stillPending(a);
    button(L"Allow").IsEnabled(enabled);
    button(L"Deny").IsEnabled(enabled);
    text(L"Summary", get(a, L"summary"));
    auto source = wstring(control<C::TextBlock>(L"CurrentAgent").Text());
    text(L"ApprovalSource", source + L"   ·   " + get(selected, L"branch"));
}
winrt::fire_and_forget confirmApproval(JsonObject a)
{
    if (dialogOpen || !a || !stillPending(a))
        co_return;
    dialogOpen = true;
    winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer timer{nullptr};
    try
    {
        const auto generation = connectionGeneration;
        auto id = sessionId();
        auto dialog = prompt(english ? L"Allow this action once?" : L"允许这次操作？", L"\uEA18",
                             english ? L"Allow once" : L"允许一次");
        C::StackPanel body;
        body.Spacing(12);
        body.Children().Append(note(get(selected, L"title"), 16));
        body.Children().Append(note(wstring(control<C::TextBlock>(L"ApprovalSource").Text()), 13, true));
        auto operationPreview = preview(get(a, L"summary"));
        operationPreview.BorderBrush(tone(L"WritingInk"));
        operationPreview.BorderThickness({3, 0, 0, 0});
        body.Children().Append(operationPreview);
        body.Children().Append(
            note(english ? L"Only this request will be allowed." : L"仅允许当前请求，后续操作仍需单独确认。",
                 13, true));
        auto remaining = note(L"", 15);
        remaining.Foreground(tone(L"BlueBrush"));
        C::Grid expiry;
        expiry.ColumnSpacing(8);
        C::ColumnDefinition clockColumn;
        clockColumn.Width({1, X::GridUnitType::Auto});
        expiry.ColumnDefinitions().Append(clockColumn);
        expiry.ColumnDefinitions().Append(C::ColumnDefinition());
        C::FontIcon clock;
        clock.Glyph(L"\uE823");
        clock.FontSize(16);
        clock.Foreground(remaining.Foreground());
        expiry.Children().Append(clock);
        C::Grid::SetColumn(remaining, 1);
        expiry.Children().Append(remaining);
        body.Children().Append(expiry);
        dialog.Content(body);
        auto update = [this, id, generation, a, remaining, dialog, clock] {
            bool valid = generation == connectionGeneration && id == sessionId() && stillPending(a);
            dialog.IsPrimaryButtonEnabled(valid);
            if (!valid)
            {
                remaining.Foreground(tone(L"FailColor"));
                clock.Foreground(remaining.Foreground());
                clock.Glyph(L"\uEA39");
                remaining.Text(english ? L"Request no longer valid. Review the task again."
                                       : L"请求已失效，请返回任务重新查看。");
                return;
            }
            auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::system_clock::now().time_since_epoch())
                           .count();
            auto seconds = std::max(0LL, ((long long)a.GetNamedNumber(L"expires") - now + 999) / 1000);
            auto time = std::to_wstring(seconds / 60) + (seconds % 60 < 10 ? L":0" : L":") +
                        std::to_wstring(seconds % 60);
            remaining.Foreground(tone(seconds <= 20 ? L"FailColor" : L"BlueBrush"));
            clock.Foreground(remaining.Foreground());
            remaining.Text((english ? L"Expires in  " : L"剩余时间  ") + time);
        };
        update();
        timer = queue.CreateTimer();
        timer.Interval(std::chrono::seconds(1));
        timer.Tick([update](auto &&, auto &&) { update(); });
        auto operation = dialog.ShowAsync();
        timer.Start();
        auto result = co_await operation;
        timer.Stop();
        if (result == C::ContentDialogResult::Primary)
        {
            if (generation == connectionGeneration && id == sessionId() && stillPending(a))
                action(L"Allow", get(a, L"id"));
            else if (ready)
                actionError(L"STALE_APPROVAL");
        }
    }
    catch (...)
    {
        if (timer)
            timer.Stop();
        diagnostic("Cannot confirm tool request");
        actionError(L"STALE_APPROVAL");
    }
    dialogOpen = false;
}
// Resolve the target again after opening a menu or dialog. Refreshes may replace the task.
winrt::fire_and_forget removePlan(int i)
{
    if (dialogOpen || i < 0 || i >= (int)plans.size())
        co_return;
    dialogOpen = true;
    try
    {
        auto dialog = prompt(english ? L"Remove draft?" : L"移除计划草稿？", L"\uE74D",
                             english ? L"Remove" : L"移除", true);
        C::StackPanel body;
        body.Spacing(14);
        body.Children().Append(preview(plans.at(i).title + L"   " + plans.at(i).time));
        body.Children().Append(
            note(english ? L"Removing this draft cannot be undone." : L"移除后无法恢复这份草稿。", 14, true));
        dialog.Content(body);
        if (co_await dialog.ShowAsync() == C::ContentDialogResult::Primary)
        {
            auto next = plans;
            next.erase(next.begin() + i);
            updateDrafts(std::move(next));
            drawPlans();
            button(plans.empty() ? L"EmptyPlan" : L"AddPlan").Focus(X::FocusState::Programmatic);
        }
    }
    catch (...)
    {
        diagnostic("Cannot show draft confirmation");
    }
    dialogOpen = false;
}
winrt::fire_and_forget removeChat(JsonObject task)
{
    if (!ready || dialogOpen || submittingMessage || get(task, L"mode") != L"chat" || busy(get(task, L"status")))
        co_return;
    dialogOpen = true;
    try
    {
        auto api = service;
        auto id = get(task, L"id");
        auto revision = task.GetNamedNumber(L"version");
        auto dialog = prompt(english ? L"Delete chat?" : L"删除对话？", L"\uE74D",
                             english ? L"Delete" : L"删除", true);
        C::StackPanel body;
        body.Spacing(14);
        body.Children().Append(preview(get(task, L"title")));
        body.Children().Append(note(english ? L"This will permanently delete the local messages and draft. Usage and costs will be kept."
                                            : L"本机的对话内容和草稿将被删除，无法恢复。用量和费用记录会保留。", 14, true));
        dialog.Content(body);
        if (co_await dialog.ShowAsync() == C::ContentDialogResult::Primary && ready && api == service)
        {
            auto q = queue;
            std::thread([this, api, q, id, revision] {
                init_apartment();
                wstring error;
                try
                {
                    JsonObject body;
                    version(body, revision);
                    body.SetNamedValue(L"confirmed", JsonValue::CreateBooleanValue(true));
                    if (get(api->call(L"tasks/" + id + L"/delete", body), L"deleted") != id)
                        error = L"OPERATION_FAILED";
                }
                catch (hresult_error const &e) { error = e.message(); }
                catch (...) { error = L"OPERATION_FAILED"; }
                q.TryEnqueue([this, api, id, error] {
                    if (api != service || !ready)
                        return;
                    if (error.empty())
                    {
                        if (sessionId() == id)
                        {
                            setSession(nullptr);
                            savePreferences();
                        }
                        if (threadId == id)
                        {
                            threadId.clear();
                            paintedThread.clear();
                            entries.clear();
                            stack(L"Turns").Children().Clear();
                        }
                        drafts.erase(id);
                        settingsByDraft.erase(id);
                        auto removed = [&](auto const &p) { return p.task == id; };
                        std::erase_if(previousPages, removed);
                        std::erase_if(nextPages, removed);
                        lastSnapshot = -1;
                    }
                    actionError(error);
                    refresh();
                });
            }).detach();
        }
    }
    catch (...) { actionError(L"OPERATION_FAILED"); }
    dialogOpen = false;
}
C::MenuFlyout taskMenu(JsonObject const &task)
{
    auto key = get(task, L"id");
    bool archived = task.GetNamedBoolean(L"archived");
    C::MenuFlyout menu;
    auto item = [&](wstring command, hstring label, hstring glyph, bool enabled = true) {
        C::MenuFlyoutItem entry;
        entry.Text(label);
        C::FontIcon icon;
        icon.Glyph(glyph);
        entry.Icon(icon);
        entry.IsEnabled(enabled);
        X::Automation::AutomationProperties::SetAutomationId(entry, L"TaskMenu" + command);
        if (command == L"Delete")
            entry.Foreground(tone(L"FailColor"));
        entry.Click([this, key, command, archived, task](auto &&, auto &&) {
            try
            {
                if (command == L"Delete")
                {
                    removeChat(task);
                    return;
                }
                if (sessionId() != key || page != L"Workspace")
                    openTask(key);
                if (!selected || sessionId() != key)
                    return;
                if (command == L"Rename")
                {
                    navigate(L"Options", true, L"Pref3");
                    auto input = control<C::TextBox>(L"TaskName");
                    input.Focus(X::FocusState::Keyboard);
                    input.SelectAll();
                }
                else if (command == L"Archive")
                {
                    if (!busy(get(selected, L"status")) && selected.GetNamedBoolean(L"archived") == archived)
                        action(command);
                }
                else
                    action(command);
            }
            catch (...)
            {
                text(L"Status", english ? L"Could not open task" : L"无法打开任务");
            }
        });
        menu.Items().Append(entry);
    };
    item(L"Rename", english ? L"Rename" : L"重命名", L"\uE8AC");
    item(L"ReviewLimit", english ? L"Task settings" : L"任务设置", L"\uE713");
    menu.Items().Append(C::MenuFlyoutSeparator());
    if (get(task, L"mode") != L"chat")
    {
        item(L"Checks", english ? L"Review checks" : L"检查记录", L"\uE9D5");
        item(L"Diff", english ? L"View changes" : L"查看变更", L"\uE8B7");
        menu.Items().Append(C::MenuFlyoutSeparator());
    }
    item(L"Archive",
         archived ? (english ? L"Restore task" : L"恢复任务") : (english ? L"Archive task" : L"归档任务"),
         archived ? L"\uE7A7" : L"\uE7B8", !busy(get(task, L"status")));
    if (get(task, L"mode") == L"chat")
        item(L"Delete", english ? L"Delete chat" : L"删除对话", L"\uE74D", !busy(get(task, L"status")));
    return menu;
}
