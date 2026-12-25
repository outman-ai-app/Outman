// Approval applies to one immutable ordered list, for this project and task only.
winrt::fire_and_forget confirmPreparation(bool start)
{
    if (!ready || dialogOpen || !project || demo || isChat() || historyOnly() ||
        (!start && (!selected || busy(get(selected, L"status")) || selected.GetNamedBoolean(L"archived"))))
        co_return;
    auto p = project, t = selected;
    auto steps = p.GetNamedArray(L"preparation", JsonArray());
    if (!steps.Size())
    {
        navigate(L"Options", true, L"Pref1");
        co_return;
    }
    auto api = service;
    auto pid = activeProjectId(), id = sessionId();
    auto message = goal().Text();
    if (!start && get(t, L"projectId") != pid)
        co_return;
    dialogOpen = true;
    try
    {
        auto dialog = prompt(
            english ? L"Prepare the worktree?" : L"准备工作目录？", L"\uE756",
            start ? (english ? L"Prepare and start" : L"准备并开始") : (english ? L"Run steps" : L"执行准备"), true);
        if (start)
            dialog.SecondaryButtonText(english ? L"Skip and start" : L"跳过并开始");
        C::StackPanel body;
        body.Spacing(10);
        body.Children().Append(
            note(start ? (english ? L"Runs in the new task folder. If a step fails, the Agent will not start."
                                  : L"将在新任务目录中依次执行。任一步骤失败，Agent 都不会启动。")
                       : (english ? L"Only run these steps. Earlier reviews become outdated. No Agent will start."
                                  : L"只执行准备命令，不启动 Agent。已有验收结果将标记为过期。"),
                 14));
        body.Children().Append(prose(get(p, L"root"), true));
        if (!start)
            body.Children().Append(prose(get(t, L"worktree"), true));
        JsonArray ids;
        int index = 0;
        for (auto item : steps)
        {
            auto spec = item.GetObject();
            ids.Append(spec.GetNamedValue(L"id"));
            auto line = prose(std::to_wstring(++index) + L".  " + commandSummary(spec), true);
            X::Automation::AutomationProperties::SetAutomationId(line, L"PreparationCommand" + std::to_wstring(index));
            body.Children().Append(line);
        }
        body.Children().Append(
            note(english ? L"Run trusted commands only. Scripts can modify other files and use the network."
                         : L"仅执行可信命令。脚本可以访问网络和任务目录以外的文件。",
                 13, true));
        C::ScrollViewer scroll;
        scroll.MaxHeight(std::clamp(root.ActualHeight() - 225., 130., 460.));
        scroll.Content(body);
        dialog.Content(scroll);
        auto result = co_await dialog.ShowAsync();
        dialogOpen = false;
        if (result == C::ContentDialogResult::None)
            co_return;
        if (!ready || api != service || !project || activeProjectId() != pid || page != L"Workspace" ||
            sessionId() != id || project.GetNamedNumber(L"version") != p.GetNamedNumber(L"version") ||
            (start && (selected || message != goal().Text())) ||
            (!start && (!selected || selected.GetNamedNumber(L"version") != t.GetNamedNumber(L"version"))))
        {
            actionError(L"STALE_VERSION");
            co_return;
        }
        JsonObject approval;
        if (result == C::ContentDialogResult::Primary)
        {
            approval.SetNamedValue(L"confirmed", JsonValue::CreateBooleanValue(true));
            approval.SetNamedValue(L"projectVersion", p.GetNamedValue(L"version"));
            approval.SetNamedValue(L"ids", ids);
        }
        else if (!start)
            co_return;
        action(start ? L"Start" : L"Prepare", L"", L"", JsonArray(), approval);
    }
    catch (...)
    {
        dialogOpen = false;
        actionError(L"OPERATION_FAILED");
    }
}

wstring preparationLabel(wstring const &s)
{
    if (s == L"running")
        return english ? L"Preparing" : L"准备中";
    if (s == L"passed")
        return english ? L"Completed" : L"已完成";
    if (s == L"pending")
        return english ? L"Pending" : L"等待执行";
    if (s == L"skipped")
        return english ? L"Skipped" : L"未执行";
    if (s == L"timeout")
        return english ? L"Timed out" : L"已超时";
    if (s == L"missing")
        return english ? L"Program unavailable" : L"程序不可用";
    if (s == L"cancelled" || s == L"interrupted")
        return label(s);
    if (s == L"failed")
        return english ? L"Failed" : L"执行失败";
    return treeWarning(s);
}
std::set<wstring> openPreparationLogs;
void appendPreparation(C::StackPanel const &parent, JsonObject const &task, JsonObject const &plan)
{
    C::StackPanel card;
    card.Spacing(8);
    card.Margin({0, 8, 0, 8});
    auto state = get(plan, L"status"), key = get(plan, L"id");
    auto summary =
        note((english ? L"Worktree preparation  ·  "s : L"工作目录准备  ·  "s) + preparationLabel(state), 14);
    X::Automation::AutomationProperties::SetAutomationId(summary, L"PreparationSummary");
    if (state != L"passed" && state != L"running")
        summary.Foreground(tone(L"FailColor"));
    card.Children().Append(summary);
    C::Expander exp;
    exp.HorizontalAlignment(X::HorizontalAlignment::Stretch);
    exp.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
    X::Automation::AutomationProperties::SetAutomationId(exp, L"PreparationLog");
    C::StackPanel details;
    details.Spacing(8);
    int index = 0;
    auto steps = plan.GetNamedArray(L"steps");
    auto header = (english ? L"Commands and output"s : L"命令与输出"s) + L"  ·  " + std::to_wstring(steps.Size());
    for (auto entry : steps)
    {
        auto step = entry.GetObject(), spec = step.GetNamedObject(L"spec");
        auto s = get(step, L"status");
        ++index;
        if (s == L"running")
            header = (english ? L"Step "s : L"正在执行  "s) + std::to_wstring(index) + L" / " +
                     std::to_wstring(steps.Size()) + L"  ·  " + get(spec, L"program");
        auto title = std::to_wstring(index) + L".  " + preparationLabel(s);
        if (step.HasKey(L"exitCode") && step.GetNamedValue(L"exitCode").ValueType() == JsonValueType::Number)
            title += L"  ·  exit " + std::to_wstring((int)step.GetNamedNumber(L"exitCode"));
        if (step.HasKey(L"durationMs"))
            title += L"  ·  " + std::to_wstring((int)step.GetNamedNumber(L"durationMs")) + L" ms";
        details.Children().Append(note(title, 13));
        details.Children().Append(prose(commandSummary(spec), true));
        auto output = get(step, L"output");
        if (!output.empty())
        {
            auto log = prose(output, true);
            X::Automation::AutomationProperties::SetAutomationId(log, L"PreparationOutput" + std::to_wstring(index));
            details.Children().Append(log);
        }
    }
    exp.Header(note(header, 13));
    exp.Content(details);
    exp.IsExpanded(openPreparationLogs.contains(key));
    exp.Expanding([this, key](auto &&, auto &&) { openPreparationLogs.insert(key); });
    exp.Collapsed([this, key](auto &&, auto &&) { openPreparationLogs.erase(key); });
    card.Children().Append(exp);
    if (!busy(get(task, L"status")) && !task.HasKey(L"cleanedAt") && !task.GetNamedBoolean(L"archived"))
    {
        auto again = mini(L"PrepareAgain", english ? L"Run preparation again" : L"重新准备");
        again.Click([this, id = get(task, L"id")](auto &&, auto &&) {
            if (sessionId() == id)
                confirmPreparation(false);
        });
        card.Children().Append(again);
    }
    parent.Children().Append(card);
}
