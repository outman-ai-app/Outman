// The service derives reasons and costs at the same cursor as the task list.
JsonObject mailbox{nullptr};
wstring inboxCategory = L"all";
winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer calendarTimer{nullptr};
wstring inboxLabel(wstring const &key)
{
    if (key == L"running")
        return english ? L"In progress" : L"进行中";
    if (key == L"review")
        return english ? L"Ready for review" : L"待验收";
    if (key == L"approval")
        return english ? L"Approvals" : L"待审批";
    if (key == L"checks")
        return english ? L"Checks" : L"需复查";
    if (key == L"budget")
        return english ? L"Budget" : L"预算提醒";
    if (key == L"interrupted")
        return english ? L"Stopped" : L"异常与中断";
    if (key == L"cost")
        return demo ? (english ? L"Today · Demo" : L"今日费用（模拟）") : (english ? L"Today · USD" : L"今日费用");
    return english ? L"Needs attention" : L"等我处理";
}
void connectInbox()
{
    for (auto key : {L"InboxAll", L"InboxRunning", L"InboxReview", L"InboxCost", L"InboxApproval", L"InboxChecks",
                     L"InboxBudget", L"InboxInterrupted"})
    {
        button(key).Click([this, key](auto &&, auto &&) {
            if (page != L"Overview" || filterMode != L"Inbox")
                return;
            if (wstring(key) == L"InboxCost")
            {
                period = L"Day";
                usageFilters.clear();
                navigate(L"Usage");
                return;
            }
            auto category = wstring(key).substr(5);
            category.front() = towlower(category.front());
            inboxCategory = inboxCategory == category ? L"all" : category;
            drawOverview();
        });
    }
    SYSTEMTIME now{};
    GetLocalTime(&now);
    calendarTimer = queue.CreateTimer();
    calendarTimer.Interval(std::chrono::minutes(1));
    calendarTimer.Tick([this, day = localDay(now)](auto &&, auto &&) mutable {
        SYSTEMTIME current{};
        GetLocalTime(&current);
        if (ready && day != localDay(current))
        {
            day = localDay(current);
            scheduleRefresh();
        }
    });
    calendarTimer.Start();
}
void inboxHeading(hstring id, wstring key, wstring value, wstring hint = L"")
{
    auto b = button(id);
    auto title = inboxLabel(key);
    C::StackPanel content;
    content.Spacing(4);
    content.Children().Append(note(title, 13, true));
    auto number = note(value, key == L"cost" ? 16 : 23);
    content.Children().Append(number);
    if (!hint.empty())
        content.Children().Append(note(hint, 12, true));
    b.Content(content);
    b.Padding({12, 8, 12, 8});
    X::Automation::AutomationProperties::SetName(b, title + L" " + value + L" " + hint);
    mark(id, inboxCategory == key);
    if (inboxCategory == key)
        number.Foreground(tone(L"BlueBrush"));
}
void inboxHeader()
{
    auto counts = mailbox.GetNamedObject(L"counts"), today = mailbox.GetNamedObject(L"today");
    inboxHeading(L"InboxAll", L"all", std::to_wstring(mailbox.GetNamedArray(L"cards").Size()));
    inboxHeading(L"InboxRunning", L"running", std::to_wstring((int)mailbox.GetNamedNumber(L"running")));
    inboxHeading(L"InboxReview", L"review", std::to_wstring((int)counts.GetNamedNumber(L"review")));
    int missing = (int)today.GetNamedNumber(L"missing");
    bool known = today.GetNamedValue(L"micros").ValueType() == JsonValueType::Number;
    auto amount = known     ? limits::usd((long long)today.GetNamedNumber(L"micros"))
                  : missing ? (english ? L"Unknown"s : L"金额未知"s)
                            : (english ? L"No usage"s : L"暂无用量"s);
    wstring hint;
    if (!demo && today.GetNamedBoolean(L"estimated"))
        hint = english ? L"Includes estimates" : L"含估算";
    if (missing)
        hint += (hint.empty() ? L""s : L" · "s) + std::to_wstring(missing) + (english ? L" unpriced" : L" 条未定价");
    inboxHeading(L"InboxCost", L"cost", amount, hint);
    for (auto id : {L"InboxApproval", L"InboxBudget", L"InboxChecks", L"InboxInterrupted"})
    {
        auto key = wstring(id).substr(5);
        key.front() = towlower(key.front());
        auto caption = inboxLabel(key) + L"  " + std::to_wstring((int)counts.GetNamedNumber(key));
        auto b = button(id);
        b.Content(box_value(hstring(caption)));
        b.Padding({5, 7, 5, 7});
        X::Automation::AutomationProperties::SetName(b, caption);
        mark(id, key == inboxCategory);
    }
}
void openInboxItem(wstring id, double version, wstring target, wstring approval)
{
    if (!ready || page != L"Overview" || filterMode != L"Inbox")
        return;
    for (auto item : tasks)
    {
        auto t = item.GetObject();
        if (get(t, L"id") != id)
            continue;
        if (t.GetNamedNumber(L"version") != version || t.GetNamedBoolean(L"archived") || t.HasKey(L"cleanedAt"))
            break;
        if (target == L"budget")
        {
            recordPage();
            setSession(t);
            navigate(L"Options", false, L"Pref3");
            return;
        }
        if (target == L"preparation" && t.HasKey(L"preparation"))
        {
            openPreparationLogs.insert(get(t.GetNamedObject(L"preparation"), L"id"));
            paintedThread.clear();
        }
        selectTask(t);
        if (target == L"approval")
        {
            auto a = pendingApproval(selected);
            if (!a || get(a, L"id") != approval || !stillPending(a))
            {
                actionError(L"STALE_APPROVAL");
                refresh();
                return;
            }
            button(L"Deny").Focus(X::FocusState::Programmatic);
        }
        else if (target == L"checks" || target == L"review" || target == L"repair")
        {
            action(L"Checks");
            auto cards = stack(L"Evidence").Children();
            if (cards.Size())
            {
                auto card = cards.GetAt(cards.Size() - 1).as<X::FrameworkElement>();
                if (!failureLogs.empty() && failureLogs.back())
                {
                    failureLogs.back().IsExpanded(true);
                    card = failureLogs.back();
                }
                auto view = control<C::ScrollViewer>(L"LogView");
                view.UpdateLayout();
                auto y = card.TransformToVisual(view).TransformPoint({0, 0}).Y;
                view.ChangeView(nullptr, std::clamp(view.VerticalOffset() + y - 8., 0., view.ScrollableHeight()),
                                nullptr, true);
            }
            if (target == L"repair")
                button(L"Repair").Focus(X::FocusState::Programmatic);
            if (target == L"review")
                button(L"Accept").Focus(X::FocusState::Programmatic);
        }
        else
        {
            followTail = true;
            scrollEnd();
        }
        return;
    }
    actionError(L"STALE_VERSION");
    refresh();
}
int drawInbox(C::StackPanel parent)
{
    if (!mailbox)
        return 0;
    inboxHeader();
    std::map<wstring, JsonObject> indexed;
    for (auto entry : tasks)
        indexed.emplace(get(entry.GetObject(), L"id"), entry.GetObject());
    int total = 0;
    if (inboxCategory == L"running")
    {
        for (auto entry : tasks)
        {
            auto t = entry.GetObject();
            if (taskLane(t) != 1)
                continue;
            auto id = get(t, L"id");
            parent.Children().Append(tile(L"OverviewTask" + std::to_wstring(total++), get(t, L"title"),
                                          projectName(get(t, L"projectId")) + L"   ·   " + taskLabel(t),
                                          [this, id] { openTask(id); }));
        }
        return total;
    }
    for (auto entry : mailbox.GetNamedArray(L"cards"))
    {
        auto card = entry.GetObject();
        auto id = get(card, L"id");
        if (!indexed.contains(id))
            continue;
        auto t = indexed.at(id);
        auto reasons = card.GetNamedArray(L"reasons");
        wstring primary = reasons.GetAt(0).GetString().c_str();
        bool match = inboxCategory == L"all";
        for (auto value : reasons)
            if (value.GetString() == inboxCategory)
                match = true;
        if (!match)
            continue;
        auto n = std::to_wstring(total++);
        auto target = inboxCategory == L"all" ? primary : inboxCategory;
        if (target == L"interrupted" && card.HasKey(L"preparation"))
            target = L"preparation";
        auto state = get(t, L"status");
        auto approval = card.HasKey(L"approval") ? card.GetNamedObject(L"approval") : nullptr;
        auto request = approval ? get(approval, L"id") : L""s;
        auto revision = card.GetNamedNumber(L"version");
        C::StackPanel row;
        row.Spacing(4);
        row.Padding({4, 6, 4, 9});
        row.BorderThickness({0, 0, 0, 1});
        row.BorderBrush(control<C::Border>(L"RightPane").BorderBrush());
        auto subtitle = projectName(get(t, L"projectId")) + L"   ·   " + get(t, L"agent") + L"   ·   " + taskLabel(t);
        auto b = tile(L"OverviewTask" + n, get(t, L"title"), subtitle,
                      [this, id, revision, target, request] { openInboxItem(id, revision, target, request); });
        b.ContextFlyout(taskMenu(t));
        b.BorderThickness({0, 0, 0, 0});
        b.Padding({12, 9, 12, 9});
        auto content = b.Content().as<C::StackPanel>();
        auto title = content.Children().GetAt(0).as<C::TextBlock>();
        title.MaxLines(2);
        title.TextTrimming(X::TextTrimming::CharacterEllipsis);
        auto describe = [&](wstring line, bool alert = false) {
            if (line.empty())
                return;
            auto text = note(line, 13, true);
            text.MaxLines(2);
            text.TextTrimming(X::TextTrimming::CharacterEllipsis);
            if (alert)
                text.Foreground(tone(L"FailColor"));
            content.Children().Append(text);
            subtitle += L"   " + line;
        };
        if (approval)
        {
            // The inbox summary is capped at 300 characters. Prefer the matching task payload.
            auto pending = pendingApproval(t);
            describe(approvalTitle(pending && get(pending, L"id") == request ? pending : approval));
        }
        if (card.HasKey(L"failure"))
        {
            auto failed = card.GetNamedObject(L"failure");
            auto command = get(failed, L"program");
            for (auto arg : failed.GetNamedArray(L"args"))
                command += L" " + wstring(arg.GetString());
            auto code = failed.GetNamedValue(L"exitCode");
            describe(command + L"   ·   " +
                         (code.ValueType() == JsonValueType::Number ? L"exit " + wstring(code.Stringify())
                                                                    : get(failed, L"status")),
                     true);
            describe(get(failed, L"excerpt"));
        }
        else if (state == L"check_failed")
        {
            auto feedback = get(card, L"feedback");
            describe(feedback.empty()
                         ? (english ? L"Report outdated. Run checks again."s : L"报告已过期，请重新检查。"s)
                         : (english ? L"Changes requested · "s : L"人工退回 · "s) + feedback,
                     true);
        }
        if (card.GetNamedBoolean(L"timeout"))
            describe(english ? L"Run time limit reached" : L"已达到单次运行时限", true);
        else if (card.HasKey(L"preparation"))
            describe((english ? L"Worktree preparation · "s : L"工作目录准备 · "s) +
                         preparationLabel(get(card, L"preparation")),
                     true);
        else if (state == L"failed" && !get(card, L"error").empty())
            describe(runIssue(get(card, L"error")), true);
        if (card.GetNamedBoolean(L"retryLimit"))
            describe(english ? L"Repair limit reached" : L"已达到返工上限", true);
        else if (card.GetNamedBoolean(L"autoLimit"))
            describe(english ? L"Automatic repair limit reached" : L"已达到自动返工上限");
        row.Children().Append(b);
        auto link = [&](wstring key, wstring caption, wstring where) {
            auto action = mini(key + n, caption);
            action.Foreground(tone(L"BlueBrush"));
            action.Click([this, id, revision, where, request](auto &&, auto &&) {
                openInboxItem(id, revision, where, request);
            });
            row.Children().Append(action);
        };
        auto budgets = card.GetNamedArray(L"budgets");
        bool blocked = false;
        for (auto v : budgets)
        {
            auto info = v.GetObject();
            auto scope = get(info, L"scope");
            bool limit = info.GetNamedNumber(L"pct") == 100;
            blocked |= limit;
            wstring label = scope == L"day"     ? (english ? L"Project/day" : L"项目日预算")
                            : scope == L"month" ? (english ? L"Account/month" : L"本机月预算")
                                                : (english ? L"Task budget" : L"任务预算");
            label += limit ? (english ? L" · Limit reached" : L" · 已达上限") : L" · 80%";
            label += L"   " + limits::usd((long long)info.GetNamedNumber(L"micros")) + L"  /  " +
                     limits::usd((long long)info.GetNamedNumber(L"cap"));
            link(L"InboxLimit" + scope, label + L"   ›", L"budget");
        }
        if (card.GetNamedBoolean(L"timeout"))
            link(L"InboxTime", english ? L"Edit time limit  ›" : L"调整时限  ›", L"budget");
        if (state == L"check_failed" && !card.GetNamedBoolean(L"retryLimit") && !blocked &&
            (card.HasKey(L"failure") || card.HasKey(L"feedback")))
            link(L"InboxRepair", english ? L"Review and repair with original Agent  ›" : L"查看并交给原 Agent 修复  ›",
                 L"repair");
        X::Automation::AutomationProperties::SetHelpText(b, subtitle);
        parent.Children().Append(row);
    }
    return total;
}
