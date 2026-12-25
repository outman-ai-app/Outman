// Projects supply defaults. A task receives a copy only after confirmation.
bool savingChecks = false;
bool checkFlag(wstring const &id)
{
    auto flag = control<C::CheckBox>(hstring(id)).IsChecked();
    return flag && flag.Value();
}
void loadCheckDefaults()
{
    bool node = false, status = false;
    for (auto v : project.GetNamedArray(L"defaults", JsonArray()))
    {
        if (v.GetString() == L"node-test")
            node = true;
        if (v.GetString() == L"git-status")
            status = true;
    }
    control<C::CheckBox>(L"TestNode").IsChecked(node);
    control<C::CheckBox>(L"GitStatus").IsChecked(status);
}
void describeChecks()
{
    auto count = project.GetNamedArray(L"checks", JsonArray()).Size();
    auto manual = project.GetNamedArray(L"criteria", JsonArray()).Size();
    text(L"ProfileSummary", std::to_wstring(count) + (english ? L" custom checks · " : L" 条自定义检查 · ") +
                                std::to_wstring(manual) + (english ? L" manual criteria" : L" 条人工验收条件"));
    show(L"ApplyChecks", !!selected && !isChat() && !historyOnly());
    auto prepCount = project.GetNamedArray(L"preparation", JsonArray()).Size();
    auto prepTitle = (english ? L"Preparation commands"s : L"项目准备命令"s) +
                     (prepCount ? L"  ·  " + std::to_wstring(prepCount) : L"");
    button(L"EditPreparation").Content(box_value(hstring(prepTitle)));
    X::Automation::AutomationProperties::SetName(button(L"EditPreparation"), prepTitle);
    button(L"EditPreparation").IsEnabled(!savingChecks && ready);
    button(L"EditChecks").IsEnabled(!savingChecks && ready);
    button(L"ApplyChecks").IsEnabled(!savingChecks && ready && selected && !busy(get(selected, L"status")));
}
wstring commandSummary(JsonObject const &spec)
{
    return get(spec, L"program") + L"  " + wstring(spec.GetNamedArray(L"args").Stringify()) + L"  ·  " +
           std::to_wstring((int)spec.GetNamedNumber(L"timeout") / 1000) + L" s";
}
bool confirmTaskChecks(JsonObject const &p, bool node, bool status)
{
    wstring commands;
    if (node)
        commands += L"node --test  ·  60 s\n";
    if (status)
        commands += L"git status --short  ·  60 s\n";
    for (auto item : p.GetNamedArray(L"checks", JsonArray()))
        commands += commandSummary(item.GetObject()) + L"\n";
    if (commands.empty())
        return true;
    return MessageBoxW(hwnd,
                       ((english ? L"Allow these checks in the task worktree? Project scripts can execute code.\n"s
                                 : L"允许在任务目录执行以下检查？项目脚本可能执行任意代码。\n"s) +
                        get(p, L"root") + L"\n\n" + commands)
                           .c_str(),
                       L"Outman", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}
JsonArray checkLines(hstring const &value, bool trim)
{
    JsonArray lines;
    std::wistringstream input{wstring(value)};
    wstring line;
    while (std::getline(input, line, L'\r'))
    {
        std::wistringstream parts(line);
        wstring part;
        while (std::getline(parts, part))
        {
            if (trim && part.find_first_not_of(L" \t") == wstring::npos)
                continue;
            if (!part.empty())
                lines.Append(JsonValue::CreateStringValue(part));
        }
    }
    return lines;
}
void addProjectCheck(C::StackPanel const &list, JsonObject spec = nullptr, bool prep = false)
{
    if (list.Children().Size() >= 8)
        return;
    C::StackPanel row;
    row.Spacing(6);
    row.Background(control<C::Grid>(L"NoticePanel").Background());
    row.Padding({12, 10, 12, 10});
    row.CornerRadius({10, 10, 10, 10});
    auto fieldBox = [&](hstring id, hstring label, wstring const &value) {
        C::TextBox box;
        box.Header(box_value(label));
        X::Automation::AutomationProperties::SetAutomationId(box, id);
        box.AcceptsReturn(id == L"CheckArguments");
        box.TextWrapping(X::TextWrapping::Wrap);
        box.MaxHeight(120);
        box.Text(value);
        row.Children().Append(box);
        return box;
    };
    wstring args;
    if (spec)
        for (auto arg : spec.GetNamedArray(L"args"))
            args += (args.empty() ? L""s : L"\r"s) + wstring(arg.GetString());
    auto program = fieldBox(L"CheckProgram", english ? L"Program" : L"程序", spec ? get(spec, L"program") : L"node"s);
    program.PlaceholderText(english ? L"node, git or full .exe path" : L"node、git 或 .exe 完整路径");
    auto arguments = fieldBox(L"CheckArguments", english ? L"Arguments, one per line" : L"参数，每行一个", args);
    arguments.PlaceholderText(prep ? L"scripts/setup.mjs" : L"scripts/test.mjs");
    fieldBox(L"CheckTimeout", english ? L"Timeout in seconds (1–3600)" : L"超时秒数（1–3600）",
             std::to_wstring(spec ? (int)spec.GetNamedNumber(L"timeout") / 1000 : 60));
    C::Button remove;
    remove.Content(box_value(
        hstring(prep ? (english ? L"Remove step" : L"移除步骤") : (english ? L"Remove check" : L"移除检查"))));
    remove.Style(button(L"Auto").Style());
    remove.Click([parent = make_weak(list), child = make_weak(row)](auto &&, auto &&) {
        auto p = parent.get(), c = child.get();
        uint32_t i;
        if (p && c && p.Children().IndexOf(c, i))
            p.Children().RemoveAt(i);
    });
    row.Children().Append(remove);
    list.Children().Append(row);
    if (!spec)
        arguments.Focus(X::FocusState::Keyboard);
}
winrt::fire_and_forget editProjectChecks(bool apply, bool prep = false)
{
    if (demo || !project || !ready || dialogOpen || savingChecks || (apply && (!selected || isChat())))
        co_return;
    dialogOpen = true;
    try
    {
        auto api = service;
        auto p = project, t = selected;
        auto pid = activeProjectId(), tid = sessionId();
        auto dialog = prompt(prep    ? (english ? L"Preparation commands" : L"项目准备命令")
                             : apply ? (english ? L"Task checks" : L"当前任务检查")
                                     : (english ? L"Project checks" : L"项目检查"),
                             L"\uE73E",
                             prep    ? (english ? L"Save" : L"保存")
                             : apply ? (english ? L"Apply to task" : L"应用到任务")
                                     : (english ? L"Save defaults" : L"保存默认值"));
        C::StackPanel body, rows;
        body.Spacing(10);
        rows.Spacing(8);
        body.Children().Append(note(get(p, L"root"), 13, true));
        if (apply)
            body.Children().Append(note(get(t, L"title"), 15));
        body.Children().Append(
            note(prep    ? (english ? L"One step per program. Use node, git or a full .exe path. Saving does not run "
                                      L"commands. Confirm before running in a task folder. Never enter credentials."
                                    : L"按顺序添加步骤。程序可填 node、git 或 .exe "
                                      L"完整路径。保存后不会执行，运行前会单独确认。请勿填写凭据。")
                 : apply ? (english ? L"Replace the task's checks. Changes invalidate "
                                      L"earlier results. Only select trusted commands."
                                    : L"将替换当前任务的检查，变更会使已有报告过期。请只勾"
                                      L"选可信命令。")
                         : (english ? L"Defaults for new tasks. Use node, git or a full "
                                      L".exe path. Scripts can execute code. Do not enter "
                                      L"credentials."
                                    : L"用于新任务。程序可填 node、git 或 .exe "
                                      L"完整路径。脚本可能执行任意代码，请勿填写凭据。"),
                 13, true));
        std::vector<std::pair<wstring, C::CheckBox>> choices;
        auto option = [&](wstring id, wstring title, bool enabled) {
            C::CheckBox box;
            box.Content(note(title, 13));
            box.IsChecked(enabled);
            X::Automation::AutomationProperties::SetName(box, title);
            choices.emplace_back(id, box);
            body.Children().Append(box);
        };
        if (!prep)
        {
            option(L"node-test", L"node --test  ·  60 s", checkFlag(L"TestNode"));
            option(L"git-status", L"git status --short  ·  60 s", checkFlag(L"GitStatus"));
        }
        for (auto v : p.GetNamedArray(prep ? L"preparation" : L"checks", JsonArray()))
        {
            auto spec = v.GetObject();
            if (apply)
                option(get(spec, L"id"), commandSummary(spec), true);
            else
                addProjectCheck(rows, spec, prep);
        }
        if (!apply)
        {
            body.Children().Append(rows);
            C::Button add;
            add.Content(box_value(hstring(prep      ? (english ? L"+ Add step (up to 8)" : L"＋ 添加步骤（最多 8 条）")
                                          : english ? L"+ Add a check (up to 8)"
                                                    : L"＋ 添加检查（最多 8 条）")));
            X::Automation::AutomationProperties::SetAutomationId(add, L"AddCheck");
            add.Click([this, rows, prep](auto &&, auto &&) { addProjectCheck(rows, nullptr, prep); });
            body.Children().Append(add);
        }
        C::TextBox manual;
        manual.AcceptsReturn(true);
        manual.TextWrapping(X::TextWrapping::Wrap);
        manual.MinHeight(88);
        manual.MaxHeight(160);
        manual.Header(box_value(hstring(english ? L"Manual criteria, one per line" : L"人工验收条件，每行一条")));
        manual.PlaceholderText(english ? L"Example: Verify keyboard navigation" : L"例如，确认键盘导航顺序正确");
        X::Automation::AutomationProperties::SetAutomationId(manual, L"ManualCriteria");
        wstring lines;
        for (auto item : p.GetNamedArray(L"criteria", JsonArray()))
            lines += (lines.empty() ? L""s : L"\r"s) + wstring(item.GetString());
        manual.Text(lines);
        if (!prep)
            body.Children().Append(manual);
        C::ScrollViewer scroll;
        scroll.MaxHeight(std::clamp(root.ActualHeight() - 240., 140., 450.));
        scroll.Content(body);
        dialog.Content(scroll);
        auto result = co_await dialog.ShowAsync();
        if (result == C::ContentDialogResult::Primary)
        {
            if (!ready || api != service || pid != activeProjectId() || (apply && tid != sessionId()))
                throw hresult_error(E_FAIL, L"STALE_VERSION");
            JsonObject b;
            version(b, (apply ? t : p).GetNamedNumber(L"version"));
            b.SetNamedValue(L"confirmed", JsonValue::CreateBooleanValue(true));
            if (!prep)
                b.SetNamedValue(L"criteria", checkLines(manual.Text(), true));
            JsonArray ids, checks;
            for (auto const &[id, box] : choices)
                if (box.IsChecked().Value())
                    ids.Append(JsonValue::CreateStringValue(id));
            if (!prep)
                b.SetNamedValue(apply ? L"checkIds" : L"defaults", ids);
            if (apply)
                b.SetNamedValue(L"projectVersion", p.GetNamedValue(L"version"));
            else
            {
                for (auto row : rows.Children())
                {
                    auto fields = row.as<C::StackPanel>().Children();
                    auto seconds = wstring(fields.GetAt(2).as<C::TextBox>().Text());
                    if (seconds.empty() || seconds.size() > 4 ||
                        seconds.find_first_not_of(L"0123456789") != wstring::npos)
                        throw hresult_error(E_INVALIDARG, L"INVALID_CHECK");
                    JsonObject spec;
                    spec.SetNamedValue(L"program",
                                       JsonValue::CreateStringValue(fields.GetAt(0).as<C::TextBox>().Text()));
                    spec.SetNamedValue(L"args", checkLines(fields.GetAt(1).as<C::TextBox>().Text(), false));
                    spec.SetNamedValue(L"timeout", JsonValue::CreateNumberValue(std::stoi(seconds) * 1000));
                    checks.Append(spec);
                }
                b.SetNamedValue(prep ? L"steps" : L"checks", checks);
            }
            auto route =
                apply ? L"tasks/" + tid + L"/settings" : L"projects/" + pid + (prep ? L"/preparation" : L"/checks");
            savingChecks = true;
            describeChecks();
            text(L"ProfileResult", english ? L"Saving…" : L"正在保存…");
            auto q = queue;
            std::thread([=, this] {
                init_apartment();
                JsonObject updated{nullptr};
                wstring error;
                try
                {
                    updated = api->call(route, b).GetNamedObject(apply ? L"task" : L"project");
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
                    savingChecks = false;
                    if (api != service || !ready)
                        return;
                    if (updated && !apply)
                    {
                        rememberProject(updated);
                        if (!prep)
                            projectForms.erase(pid);
                        if (activeProjectId() == pid)
                        {
                            ++refRequest;
                            project = updated;
                            if (!prep)
                                loadCheckDefaults();
                            readBranches();
                        }
                    }
                    if (project)
                        describeChecks();
                    if (updated && apply)
                        refresh();
                    if (activeProjectId() != pid)
                        return;
                    if (!updated)
                    {
                        text(L"ProfileResult", L"");
                        actionError(error);
                        return;
                    }
                    text(L"ProfileResult",
                         prep    ? (english ? L"Preparation saved. No commands ran." : L"已保存准备命令，尚未执行。")
                         : apply ? (english ? L"Task updated. Rerun checks." : L"已更新任务，请重新检查。")
                                 : (english ? L"Project defaults saved." : L"已保存项目默认值。"));
                });
            }).detach();
        }
    }
    catch (hresult_error const &e)
    {
        savingChecks = false;
        actionError(wstring(e.message()));
    }
    catch (...)
    {
        savingChecks = false;
        actionError(L"OPERATION_FAILED");
    }
    dialogOpen = false;
}
