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
JsonObject scheduler;
bool savingLimit = false;
void drawRunLimits()
{
    auto set = [this](hstring id, wstring title, bool allow) {
        auto b = button(id);
        b.Content(box_value(hstring(title)));
        X::Automation::AutomationProperties::SetName(b, title);
        b.IsEnabled(ready && !savingLimit && allow);
    };
    set(L"Concurrency",
        (english ? L"Concurrent tasks · "s : L"并发任务数 · "s) +
            std::to_wstring((int)scheduler.GetNamedNumber(L"concurrency", 2)),
        scheduler.HasKey(L"version"));
    show(L"RepairLimit", selected && !isChat() && !historyOnly());
    if (selected && !isChat())
    {
        auto n = (int)selected.GetNamedNumber(L"autoRepair", 0);
        set(L"RepairLimit",
            (english ? L"Automatic repairs · "s : L"自动返工 · "s) +
                (n ? std::to_wstring(n) + (english ? L" max" : L" 次上限") : (english ? L"Off"s : L"已关闭"s)),
            !busy(get(selected, L"status")));
    }
}
winrt::fire_and_forget editRunLimit(bool repair)
{
    if (dialogOpen || !ready || savingLimit || (repair && (!selected || isChat())))
        co_return;
    dialogOpen = true;
    try
    {
        auto api = service;
        auto target = repair ? selected : scheduler;
        auto id = sessionId();
        auto title = repair ? (english ? L"Automatic repair limit" : L"自动返工上限")
                            : (english ? L"Concurrent tasks" : L"并发任务数");
        auto dialog = prompt(title, L"\uE713", english ? L"Save" : L"保存");
        C::StackPanel body;
        body.Spacing(12);
        body.Children().Append(note(repair ? (english ? L"0 turns off automatic repairs. Repairs can incur "
                                                        L"model charges and count toward the task budget."
                                                      : L"填 0 "
                                                        L"关闭自动返工。返工可能产生模型费用，计入本任务预算和"
                                                        L"累计返工次数。")
                                           : (english ? L"Applies across projects. Increasing the limit may start "
                                                        L"queued tasks. Reducing it leaves running tasks alone."
                                                      : L"所有项目共用。提高上限可能立即启动排队任务，降低上限不会"
                                                        L"中止运行中的任务。"),
                                    14));
        C::TextBox box;
        box.Header(box_value(hstring(repair ? L"0 – 10" : L"1 – 8")));
        X::Automation::AutomationProperties::SetAutomationId(box, L"RunLimit");
        box.Text(std::to_wstring(
            (int)(repair ? target.GetNamedNumber(L"autoRepair", 0) : target.GetNamedNumber(L"concurrency"))));
        auto validate = [repair, weak = make_weak(dialog)](C::TextBox const &input, auto &&) {
            auto d = weak.get();
            if (!d)
                return;
            wstring s(input.Text());
            d.IsPrimaryButtonEnabled(!s.empty() && s.size() <= 2 &&
                                     s.find_first_not_of(L"0123456789") == wstring::npos &&
                                     (repair ? std::stoi(s) <= 10 : (std::stoi(s) >= 1 && std::stoi(s) <= 8)));
        };
        box.TextChanging(validate);
        body.Children().Append(box);
        dialog.Content(body);
        auto result = co_await dialog.ShowAsync();
        if (result == C::ContentDialogResult::Primary && api == service && ready && (!repair || id == sessionId()))
        {
            JsonObject b;
            version(b, target.GetNamedNumber(L"version"));
            b.SetNamedValue(repair ? L"autoRepair" : L"concurrency",
                            JsonValue::CreateNumberValue(std::stoi(wstring(box.Text()))));
            auto path = repair ? L"tasks/" + id + L"/settings" : L"scheduler"s;
            auto q = queue;
            savingLimit = true;
            drawRunLimits();
            std::thread([=, this] {
                init_apartment();
                JsonObject result{nullptr};
                wstring error;
                try
                {
                    result = api->call(path, b);
                }
                catch (hresult_error const &e)
                {
                    error = e.message();
                }
                catch (...)
                {
                    error = L"OPERATION_FAILED";
                }
                q.TryEnqueue([=, this] {
                    savingLimit = false;
                    if (api != service || !ready)
                        return;
                    if (!result)
                        actionError(error);
                    else if (!repair)
                        scheduler = result.GetNamedObject(L"scheduler");
                    drawRunLimits();
                    refresh();
                });
            }).detach();
        }
    }
    catch (...)
    {
        savingLimit = false;
        actionError(L"OPERATION_FAILED");
    }
    dialogOpen = false;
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
    if (dialogOpen || !ready || !selected || historyOnly() ||
        (get(selected, L"status") != L"needs_review" && !waivableFailure(selected)))
        co_return;
    auto reports = selected.GetNamedArray(L"reports");
    if (!reports.Size())
        co_return;
    auto report = reports.GetAt(reports.Size() - 1).GetObject();
    auto taskId = sessionId();
    auto taskVersion = selected.GetNamedNumber(L"version");
    auto generation = connectionGeneration;
    dialogOpen = true;
    try
    {
        auto dialog =
            prompt(english ? L"Review latest result" : L"验收最新结果", L"\uE9D5", english ? L"Accept" : L"确认通过");
        styleDecision(dialog);
        bool failed = waivableFailure(selected);
        if (!failed)
            dialog.SecondaryButtonText(english ? L"Return" : L"退回修改");
        C::StackPanel body;
        body.Spacing(8);
        body.Children().Append(note(english ? L"Request for this turn" : L"本轮要求", 13, true));
        auto request = preview(reviewGoal(selected, report));
        request.MaxHeight(90);
        body.Children().Append(request);
        auto files = report.GetNamedArray(L"files");
        wstring evidence = std::to_wstring(files.Size()) + (english ? L" changed files" : L" 个文件变更");
        evidence += L" · ";
        if (get(report, L"result") == L"unconfigured")
            evidence += english ? L"No automated checks ran (none configured)" : L"未执行自动检查（未配置）";
        else
            evidence += evidenceSummary(report);
        auto summary = note(evidence, 14);
        if (failed)
            summary.Foreground(tone(L"FailColor"));
        body.Children().Append(summary);
        struct Option
        {
            C::CheckBox verified{nullptr}, waive;
            wstring check;
            int criterion;
        };
        auto options = std::make_shared<std::vector<Option>>();
        C::StackPanel manual;
        manual.Spacing(4);
        C::TextBox explanation;
        explanation.MaxLength(500);
        explanation.PlaceholderText(english ? L"Required · Why are these exceptions acceptable?"
                                            : L"必填 · 为什么可以豁免所选项目？");
        explanation.Visibility(X::Visibility::Collapsed);
        X::Automation::AutomationProperties::SetName(explanation, english ? L"Waiver reason" : L"豁免理由");
        X::Automation::AutomationProperties::SetAutomationId(explanation, L"WaiverReason");
        auto update = [weak = std::weak_ptr(options), view = make_weak(dialog), input = make_weak(explanation),
                       en = english]() {
            auto list = weak.lock();
            auto d = view.get();
            auto reason = input.get();
            if (!list || !d || !reason)
                return;
            bool complete = true, exception = false;
            for (auto const &item : *list)
            {
                bool checked = item.verified && item.verified.IsChecked().Value();
                bool waived = item.waive.IsChecked().Value();
                if (item.verified)
                    item.verified.IsEnabled(!waived);
                item.waive.IsEnabled(!checked);
                if (checked == waived)
                    complete = false;
                exception |= waived;
            }
            reason.Visibility(exception ? X::Visibility::Visible : X::Visibility::Collapsed);
            d.PrimaryButtonText(exception ? (en ? L"Accept with waivers" : L"豁免并通过")
                                          : (en ? L"Accept" : L"确认通过"));
            d.IsPrimaryButtonEnabled(
                complete && (!exception || wstring(reason.Text()).find_first_not_of(L" \t\r\n") != wstring::npos));
        };
        auto changed = [update](auto &&, auto &&) { update(); };
        explanation.TextChanged(changed);
        auto add = [&](wstring title, wstring id, int index) {
            Option item;
            item.criterion = index;
            item.check = id;
            auto n = std::to_wstring(index);
            C::Grid row;
            row.ColumnSpacing(10);
            row.ColumnDefinitions().Append(C::ColumnDefinition());
            C::ColumnDefinition fit;
            fit.Width({1, X::GridUnitType::Auto});
            row.ColumnDefinitions().Append(fit);
            if (id.empty())
            {
                item.verified = C::CheckBox();
                item.verified.Content(note(title, 14));
                X::Automation::AutomationProperties::SetName(item.verified, title);
                X::Automation::AutomationProperties::SetAutomationId(item.verified, L"Criterion" + n);
                item.verified.Checked(changed);
                item.verified.Unchecked(changed);
                row.Children().Append(item.verified);
            }
            else
                row.Children().Append(note(title, 13));
            item.waive.Content(box_value(hstring(english ? L"Waive" : L"豁免")));
            X::Automation::AutomationProperties::SetName(item.waive, (english ? L"Waive "s : L"豁免 "s) + title);
            X::Automation::AutomationProperties::SetAutomationId(
                item.waive, (id.empty() ? L"WaiveCriterion"s : L"WaiveCheck"s) + n);
            item.waive.Checked(changed);
            item.waive.Unchecked(changed);
            C::Grid::SetColumn(item.waive, 1);
            row.Children().Append(item.waive);
            options->push_back(item);
            manual.Children().Append(row);
        };
        int index = 0;
        for (auto item : report.GetNamedArray(L"criteria", JsonArray()))
            add(wstring(item.GetString()), L"", index++);
        index = 0;
        for (auto key : {L"checks", L"omitted"})
        {
            for (auto item : report.GetNamedArray(key, JsonArray()))
            {
                auto c = item.GetObject();
                if (get(c, L"status") == L"passed")
                    continue;
                auto spec = c.GetNamedObject(L"spec");
                auto result = c.HasKey(L"reason") ? evidenceReason(get(c, L"reason")) : evidenceCode(c);
                add(result + L" · " + commandSummary(spec), get(spec, L"id"), index++);
            }
        }
        if (!options->empty())
        {
            body.Children().Append(note(english
                                            ? L"Verify each item or waive it with a reason. Original results are kept."
                                            : L"请逐条核验。豁免需填写理由，原始结果会保留。",
                                        13, true));
            C::ScrollViewer scroll;
            scroll.MaxHeight(155);
            scroll.Content(manual);
            body.Children().Append(scroll);
            body.Children().Append(explanation);
            update();
        }
        C::TextBox reason;
        reason.MaxLength(500);
        reason.Header(box_value(hstring(english ? L"Review notes (optional)" : L"验收意见（选填）")));
        reason.PlaceholderText(english ? L"What did you verify or what needs work?" : L"写下核对结果或需要修改的地方");
        reason.TextWrapping(X::TextWrapping::Wrap);
        X::Automation::AutomationProperties::SetAutomationId(reason, L"ReviewNotes");
        body.Children().Append(reason);
        if (!failed)
            body.Children().Append(note(english ? L"Returning a review sends notes only when you request a repair."
                                                : L"退回后，手动发起修复时才会将意见交给模型。",
                                        13, true));
        dialog.Content(body);
        auto result = co_await dialog.ShowAsync();
        if (result != C::ContentDialogResult::None)
        {
            if (!ready || generation != connectionGeneration || taskId != sessionId() || !selected ||
                taskVersion != selected.GetNamedNumber(L"version"))
                actionError(L"STALE_VERSION");
            else
            {
                bool accept = result == C::ContentDialogResult::Primary;
                wstring notes(reason.Text());
                if (notes.find_first_not_of(L" \t\r\n") == wstring::npos)
                    notes.clear();
                JsonArray verified, criteria, checks;
                for (auto const &item : *options)
                {
                    if (item.verified && item.verified.IsChecked().Value())
                        verified.Append(JsonValue::CreateNumberValue(item.criterion));
                    if (!accept || !item.waive.IsChecked().Value())
                        continue;
                    if (item.check.empty())
                        criteria.Append(JsonValue::CreateNumberValue(item.criterion));
                    else
                        checks.Append(JsonValue::CreateStringValue(item.check));
                }
                JsonObject waiver{nullptr};
                if(criteria.Size()||checks.Size()){
                    waiver=JsonObject();
                    waiver.SetNamedValue(L"criteria",criteria);
                    waiver.SetNamedValue(L"checks",checks);
                    waiver.SetNamedValue(L"reason",JsonValue::CreateStringValue(explanation.Text()));
                }
                action(accept ? L"ApproveReview" : L"RejectReview", L"", notes, verified,nullptr,waiver);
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
std::set<wstring> pendingActions;
uint64_t connectionGeneration = 0;
JsonObject pendingApproval(JsonObject const &task)
{
    if (task && get(task, L"status") == L"waiting_approval")
        for (auto value : task.GetNamedArray(L"approvals"))
        {
            auto a = value.GetObject();
            if (!a.HasKey(L"decision"))
                return a;
        }
    return nullptr;
}
bool stillPending(JsonObject const &a, bool side = false)
{
    auto current = pendingApproval(side ? pinnedTask() : selected);
    if (!current || !ready || page != L"Workspace" || get(current, L"id") != get(a, L"id") ||
        get(current, L"native") != get(a, L"native") || get(current, L"runId") != get(a, L"runId") ||
        get(current, L"summary") != get(a, L"summary"))
        return false;
    auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::system_clock::now().time_since_epoch())
                   .count();
    return current.GetNamedNumber(L"expires", 0) > now;
}
wstring approvalTitle(JsonObject const &request)
{
    return approval::explain(get(request, L"summary"), english).purpose;
}
void approvalDetails(C::StackPanel panel, approval::Explanation const &info, hstring id)
{
    if (!info.impact.empty())
        panel.Children().Append(note(info.impact, 13, true));
    if (info.details.empty())
        return;
    C::Expander more;
    more.HorizontalAlignment(X::HorizontalAlignment::Stretch);
    more.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
    more.Header(box_value(hstring(english ? L"Command and details" : L"查看命令与详情")));
    more.Content(preview(info.details));
    X::Automation::AutomationProperties::SetAutomationId(more, id);
    panel.Children().Append(more);
}
wstring approvalKey[2];
void drawApprovalInfo(JsonObject const &request, bool side)
{
    auto &previous = approvalKey[side];
    auto key = request ? get(request, L"id") + (english ? L"en" : L"zh") + get(request, L"summary") : L""s;
    if (previous == key)
        return;
    auto panel = stack(side ? L"OtherApprovalInfo" : L"ApprovalInfo");
    panel.Children().Clear();
    auto info = request ? approval::explain(get(request, L"summary"), english) : approval::Explanation{};
    text(side ? L"OtherApprovalLabel" : L"Summary", info.purpose);
    approvalDetails(panel, info, side ? L"OtherApprovalCommand" : L"ApprovalCommand");
    previous = key;
}
void renderApproval()
{
    auto a = pendingApproval(selected);
    show(L"Decision", !!a);
    drawApprovalInfo(a, false);
    if (!a)
        return;
    bool enabled = !pendingActions.contains(sessionId()) && stillPending(a);
    button(L"Allow").IsEnabled(enabled);
    button(L"Deny").IsEnabled(enabled);
    auto source = wstring(control<C::TextBlock>(L"CurrentAgent").Text());
    text(L"ApprovalSource", source + L"   ·   " + get(selected, L"branch"));
}
winrt::fire_and_forget confirmApproval(JsonObject a, bool side, bool deny)
{
    auto task = side ? pinnedTask() : selected;
    if (dialogOpen || !task || !a || !stillPending(a, side))
        co_return;
    dialogOpen = true;
    winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer timer{nullptr};
    try
    {
        const auto generation = connectionGeneration;
        auto id = get(task, L"id");
        auto dialog = deny ? prompt(english ? L"Deny this request?" : L"拒绝这项请求？", L"\uE711",
                                    english ? L"Confirm denial" : L"确认拒绝", true)
                           : prompt(english ? L"Allow this action once?" : L"允许这次操作？", L"\uEA18",
                                    english ? L"Allow once" : L"允许一次");
        C::StackPanel body;
        body.Spacing(12);
        body.Children().Append(note(get(task, L"title"), 16));
        auto source = side ? (english ? L"Side task · "s : L"副栏任务 · "s) + get(task, L"agent") + L" · " + get(task, L"branch")
                           : wstring(control<C::TextBlock>(L"ApprovalSource").Text());
        body.Children().Append(note(source, 13, true));
        auto info = approval::explain(get(a, L"summary"), english);
        body.Children().Append(prose(info.purpose));
        approvalDetails(body, info, L"ConfirmApprovalCommand");
        body.Children().Append(
            note(deny ? (english ? L"Only this request will be denied." : L"仅拒绝此任务的当前请求。")
                      : (english ? L"Only this request will be allowed." : L"仅允许当前请求，后续操作仍需单独确认。"),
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
        auto validTarget = [this, id, generation, a, side] {
            return generation == connectionGeneration && id == (side ? pinned : sessionId()) &&
                   stillPending(a, side);
        };
        auto update = [this, validTarget, a, remaining, dialog, clock] {
            bool valid = validTarget();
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
            if (validTarget())
                action(side ? (deny ? L"OtherDeny" : L"OtherAllow") : L"Allow", get(a, L"id"));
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
    if (!ready || dialogOpen || pendingSends.contains(get(task, L"id")) || get(task, L"mode") != L"chat" || busy(get(task, L"status")))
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
                            turnAnchors.clear();
                            streamTail = {};
                            foldedBlocks.clear();
                            openActivities.clear();
                            wrapOverrides.clear();
                            ++historyRequest;
                            loadingHistory = false;
                            entries.clear();
                            stack(L"Turns").Children().Clear();
                        }
                        drafts.erase(id);
                        forgetThread(id);
                        previewOffsets.erase(id);
                        if (previewId == id)
                        {
                            previewId.clear();
                            text(L"OtherLog", L"");
                        }
                        settingsByDraft.erase(id);
                        draftRoutes.erase(id);
                        if (routeOwner == id)
                            routeOwner.clear();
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
#include "Worktree.inl"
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
        if (command == L"Delete" || command == L"Cleanup")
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
                if (command == L"Folder" || command == L"Cleanup")
                    worktreeAction(selected,command==L"Cleanup");
                else if (command == L"Prepare")
                    confirmPreparation(false);
                else if (command == L"Rename")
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
        if(!task.HasKey(L"cleanedAt"))
        {
            item(L"Diff", english ? L"View changes" : L"查看变更", L"\uE8B7");
            if (!demo && !archived)
                item(L"Prepare", english ? L"Prepare worktree…" : L"准备工作目录…", L"\uE756",
                     ready && !busy(get(task,L"status")));
            item(L"Folder", english ? L"Open worktree" : L"打开工作目录", L"\uE838", ready);
        }
        menu.Items().Append(C::MenuFlyoutSeparator());
    }
    item(L"Archive",
         archived ? (task.HasKey(L"cleanedAt") ? (english ? L"Restore history" : L"恢复历史记录")
                                              : (english ? L"Restore task" : L"恢复任务"))
                  : (english ? L"Archive task" : L"归档任务"),
         archived ? L"\uE7A7" : L"\uE7B8", !busy(get(task, L"status")));
    if (archived && get(task,L"mode")!=L"chat" && !task.HasKey(L"cleanedAt"))
        item(L"Cleanup",english ? L"Remove worktree…" : L"清理工作目录…",L"\uE74D", ready && !busy(get(task,L"status")) && treeOperation.empty());
    if (get(task, L"mode") == L"chat")
        item(L"Delete", english ? L"Delete chat" : L"删除对话", L"\uE74D", !busy(get(task, L"status")));
    return menu;
}
