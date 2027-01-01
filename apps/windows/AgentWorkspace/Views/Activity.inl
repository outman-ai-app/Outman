// Keep one expandable row per uninterrupted sequence of tool activity.
void appendTools(C::StackPanel parent, std::vector<JsonObject> const &events, bool live)
{
    struct Tool
    {
        wstring name, output, stateKey;
        bool ended{}, failed{}, declined{};
        std::set<int> files;
    };
    std::vector<Tool> tools;
    std::map<wstring, size_t> byId;
    for (auto const &event : events)
    {
        auto id = get(event, L"itemId"), phase = get(event, L"phase"), name = get(event, L"name");
        if (id.empty())
            id = L"anonymous/" + name;
        if (!byId.contains(id) || (phase == L"start" && tools[byId.at(id)].ended && !event.HasKey(L"itemId")))
        {
            byId[id] = tools.size();
            auto identity = event.HasKey(L"itemId") ? L"id/" + id
                : L"seq/" + std::to_wstring((int64_t)event.GetNamedNumber(L"seq"));
            tools.push_back({name, {}, blockPrefix + L"tool/" + identity});
        }
        auto &tool = tools[byId.at(id)];
        if (phase == L"output")
            tool.output += get(event, L"text");
        if (phase == L"end")
        {
            tool.ended = true;
            tool.failed = event.GetNamedBoolean(L"failed", false);
            tool.declined = event.GetNamedBoolean(L"declined", false);
            for (auto f : event.GetNamedArray(L"files", JsonArray()))
                tool.files.insert((int)f.GetNumber());
        }
    }
    std::set<int> files;
    int commands = 0, edits = 0, other = 0, running = 0, failed = 0, declined = 0, incomplete = 0;
    wstring active;
    for (auto &tool : tools)
    {
        auto &name = tool.name;
        bool command = name == L"commandExecution" || name == L"Bash" || name == L"PowerShell";
        bool edit = name == L"fileChange" || name == L"Edit" || name == L"Write" || name == L"MultiEdit";
        if (command) name = english ? L"Command" : L"命令";
        else if (edit) name = english ? L"File change" : L"文件变更";
        else if (name == L"Read") name = english ? L"Read file" : L"读取文件";
        else if (name == L"webSearch") name = english ? L"Web search" : L"搜索网页";
        if (!tool.ended)
        {
            if (!live) ++incomplete;
            else if (command) ++running;
            else active = edit ? (english ? L"Editing files" : L"正在编辑文件")
                               : (english ? L"Using "s : L"正在使用 "s) + name;
        }
        else if (tool.failed) ++failed;
        else if (tool.declined) ++declined;
        else if (command) ++commands;
        else if (!edit) ++other;
        else if (tool.files.empty()) ++edits;
        else files.insert(tool.files.begin(), tool.files.end());
        name += tool.failed ? (english ? L" · Failed" : L" · 失败")
              : tool.declined ? (english ? L" · Declined" : L" · 已拒绝")
              : tool.ended ? (english ? L" · Finished" : L" · 已结束")
              : live ? (english ? L" · Running" : L" · 进行中")
                     : (english ? L" · No result" : L" · 无结束记录");
    }
    wstring title;
    auto add = [&](wstring part) {
        if (!part.empty()) title += (title.empty() ? L""s : L"  ·  "s) + part;
    };
    auto count = [&](size_t n, wstring zh, wstring unit, wstring en, wstring noun) {
        if (!n) return;
        auto number = std::to_wstring(n);
        add(english ? en + number + L" " + noun + (n == 1 ? L"" : L"s") : zh + number + unit);
    };
    count(files.size(), L"已编辑 ", L" 个文件", L"Edited ", L"file");
    count(edits, L"已完成 ", L" 次文件变更", L"Completed ", L"edit");
    count(commands, L"已运行 ", L" 条命令", L"Ran ", L"command");
    count(other, L"已完成 ", L" 次工具调用", L"Completed ", L"tool call");
    count(failed, L"", L" 项失败", L"Failed: ", L"action");
    count(declined, L"已拒绝 ", L" 项", L"Declined: ", L"action");
    count(incomplete, L"", L" 项无结束记录", L"No result for ", L"action");
    count(running, L"正在执行 ", L" 条命令", L"Running ", L"command");
    add(active);

    auto key = blockPrefix + L"tools/" + std::to_wstring((int64_t)events.front().GetNamedNumber(L"seq"));
    // The first event of a previously visible group can move into its interior
    // when an older page completes the group. Transfer its expansion state.
    if (!openActivities.empty() && !openActivities.contains(key))
        for (auto const &event : events)
            if (openActivities.erase(blockPrefix + L"tools/" + std::to_wstring((int64_t)event.GetNamedNumber(L"seq"))))
            {
                openActivities.insert(key);
                break;
            }
    auto toggle = mini(L"Activity" + std::to_wstring(activityIndex++), title);
    toggle.HorizontalAlignment(X::HorizontalAlignment::Left);
    toggle.Padding({4, 3, 6, 3});
    C::Grid row;
    row.ColumnSpacing(8);
    for (int i = 0; i < 3; ++i)
    {
        C::ColumnDefinition column;
        column.Width({1, i == 1 ? X::GridUnitType::Star : X::GridUnitType::Auto});
        row.ColumnDefinitions().Append(column);
    }
    C::FontIcon icon, arrow;
    icon.Glyph(edits || files.size() ? L"\uE70F" : L"\uE756");
    icon.FontSize(15);
    arrow.FontSize(10);
    auto caption = note(title, 14, true);
    caption.VerticalAlignment(X::VerticalAlignment::Center);
    auto ink = tone(failed ? L"FailColor" : (running || !active.empty()) ? L"BlueBrush" : L"History");
    caption.Foreground(ink);
    icon.Foreground(ink);
    arrow.Foreground(ink);
    C::Grid::SetColumn(caption, 1);
    C::Grid::SetColumn(arrow, 2);
    row.Children().Append(icon);
    row.Children().Append(caption);
    row.Children().Append(arrow);
    toggle.Content(row);
    C::StackPanel details;
    details.Spacing(8);
    details.Margin({22, 0, 0, 4});
    auto apply = [this, key, title, arrow, details, tools = std::move(tools)](C::Button const &b) {
        bool open = openActivities.contains(key);
        arrow.Glyph(open ? L"\uE70D" : L"\uE76C");
        X::Automation::AutomationProperties::SetName(b, title + (open ? (english ? L", collapse" : L"，收起详情")
                                                                         : (english ? L", expand" : L"，展开详情")));
        details.Visibility(open ? X::Visibility::Visible : X::Visibility::Collapsed);
        if (!open || details.Children().Size()) return;
        int i = 0;
        for (auto const &tool : tools)
        {
            auto label = std::to_wstring(++i) + L".  " + tool.name;
            if (tool.output.empty())
                details.Children().Append(note(label, 13, true));
            else
                codePanel(details, label, tool.output, tool.stateKey);
        }
    };
    apply(toggle);
    toggle.Click([this, key, apply](auto const &sender, auto &&) {
        followTail = false;
        if (!openActivities.erase(key)) openActivities.insert(key);
        apply(sender.template as<C::Button>());
    });
    parent.Children().Append(toggle);
    parent.Children().Append(details);
}

void jumpToTurn(wstring target)
{
    if (!turnAnchors.contains(target) || !selected || sessionId() != threadId) return;
    if (singleColumn() && pane) action(L"HidePane");
    followTail = false;
    // Load through the start of the target turn, even if it spans multiple pages.
    if (beforeSeq && !entries.empty())
    {
        auto first = get(entries.begin()->second, L"runId");
        for (auto v : selected.GetNamedArray(L"runs"))
        {
            auto id = get(v.GetObject(), L"id");
            if (id == target)
            {
                jumpRun = target;
                earlier();
                return;
            }
            if (id == first) break;
        }
    }
    jumpRun = target;
    auto flow = control<C::ScrollViewer>(L"Flow");
    flow.UpdateLayout();
    queue.TryEnqueue([this, target, id = threadId] {
        if (id != sessionId() || jumpRun != target || !turnAnchors.contains(target)) return;
        auto view = control<C::ScrollViewer>(L"Flow");
        view.UpdateLayout();
        auto top = turnAnchors.at(target).TransformToVisual(stack(L"ThreadBody")).TransformPoint({0, 0}).Y;
        followTail = false;
        jumpRun.clear();
        view.ChangeView(nullptr, std::clamp(top - 10., 0., view.ScrollableHeight()), nullptr, true);
        show(L"Latest", view.ScrollableHeight() - top > 32);
    });
}
