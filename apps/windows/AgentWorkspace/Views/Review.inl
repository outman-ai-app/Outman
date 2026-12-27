bool waivableFailure(JsonObject const &t)
{
    if (!t || get(t, L"status") != L"check_failed")
        return false;
    auto reports = t.GetNamedArray(L"reports");
    if (!reports.Size())
        return false;
    auto last = reports.GetAt(reports.Size() - 1).GetObject();
    return !last.GetNamedBoolean(L"stale") && !last.HasKey(L"review") && get(last, L"result") == L"failed";
}
wstring evidenceReason(wstring const &code)
{
    if (code == L"cancelled")
        return english ? L"Cancelled" : L"已取消";
    if (code == L"interrupted")
        return english ? L"Interrupted · result unknown" : L"服务中断，结果未知";
    if (code == L"budget")
        return english ? L"Budget reached" : L"达到预算上限";
    if (code == L"timeout")
        return english ? L"Time limit reached" : L"已超时";
    if (code == L"missing")
        return english ? L"Program unavailable" : L"程序不可用";
    if (code == L"read-only")
        return english ? L"Read-only mode" : L"只读模式";
    if (code == L"permission")
        return english ? L"Permission denied" : L"权限受限";
    if (code == L"unchanged")
        return english ? L"Same snapshot still fails" : L"快照未变化，检查仍失败";
    if (code == L"limit")
        return english ? L"Repair limit reached" : L"已达到返工上限";
    if (code == L"execution")
        return english ? L"Check could not finish" : L"检查无法完成";
    if (code == L"no-run")
        return english ? L"No Agent run" : L"尚未启动 Agent";
    if (code == L"stale")
        return english ? L"Result outdated" : L"结果已过期";
    return code;
}
wstring evidenceCode(JsonObject const &c)
{
    auto code = c.GetNamedValue(L"exitCode");
    auto status = get(c, L"status");
    if (status != L"passed" && status != L"failed")
        return evidenceReason(status);
    return code.ValueType() == JsonValueType::Number ? L"exit " + wstring(code.Stringify()) : status;
}
wstring evidenceSummary(JsonObject const &r)
{
    auto status = get(r, L"result");
    if (status == L"unconfigured")
        return english ? L"No automated checks configured" : L"未配置自动检查";
    if (status == L"skipped")
        return english ? L"Checks skipped · Read-only mode" : L"未执行自动检查 · 只读模式";
    if (status == L"cancelled")
        return english ? L"Checks cancelled" : L"检查已取消";
    if (status == L"interrupted")
        return english ? L"Checks interrupted" : L"检查已中断";
    if (status == L"passed")
        return english ? L"Automated checks passed" : L"自动检查通过";
    return english ? L"Automated checks failed" : L"自动检查未通过";
}
struct ReviewDecision
{
    bool accepted = false;
    wstring label, clock, reason;
    wstring summary() const
    {
        return clock.empty() ? label : label + L"  " + clock;
    }
};
ReviewDecision readDecision(JsonObject report)
{
    ReviewDecision decision;
    auto value = get(report, L"review");
    if (value.empty())
        return decision;
    decision.accepted = value.starts_with(L"accepted");
    decision.label = decision.accepted ? (english ? L"Accepted manually" : L"人工已通过")
                                       : (english ? L"Changes requested" : L"已退回修改");
    auto split = value.find(L" · ");
    if (split == wstring::npos)
        return decision;
    auto reason = value.find(L" · ", split + 3);
    decision.clock = localClock(value.substr(split + 3, reason - split - 3));
    if (reason != wstring::npos && value.substr(reason + 3) != L"用户手动确认当前快照")
        decision.reason = value.substr(reason + 3);
    if (decision.reason == L"未填写意见" || decision.reason == L"No notes added")
        decision.reason.clear();
    return decision;
}
// Keep the timeline at its reading position while inspecting a long request or note.
winrt::fire_and_forget showReviewText(hstring title, hstring value)
{
    if (dialogOpen)
        co_return;
    dialogOpen = true;
    try
    {
        auto dialog = prompt(title, L"\uE8A5", L"");
        auto body = prose(wstring(value));
        X::Automation::AutomationProperties::SetAutomationId(body, L"ReviewFullText");
        C::ScrollViewer scroll;
        scroll.MaxHeight(std::clamp(root.ActualHeight() - 225., 120., 480.));
        scroll.HorizontalScrollMode(C::ScrollMode::Disabled);
        scroll.HorizontalScrollBarVisibility(C::ScrollBarVisibility::Disabled);
        scroll.Padding({0, 0, 12, 0});
        scroll.Content(body);
        dialog.Content(scroll);
        co_await dialog.ShowAsync();
    }
    catch (...)
    {
        actionError(L"OPERATION_FAILED");
    }
    dialogOpen = false;
}
void limitReviewText(C::StackPanel parent, C::TextBlock body, wstring id, hstring title)
{
    body.MaxLines(2);
    body.TextTrimming(X::TextTrimming::CharacterEllipsis);
    auto more = mini(id, id.starts_with(L"ReviewRequest") ? (english ? L"View request" : L"查看完整需求")
                         : id.starts_with(L"ReviewDecision") || id.starts_with(L"RunDecision")
                             ? (english ? L"View feedback" : L"查看完整意见")
                             : (english ? L"View full text" : L"查看全文"));
    more.MinHeight(24);
    more.Padding({2, 1, 2, 1});
    more.Foreground(tone(L"BlueBrush"));
    more.Visibility(X::Visibility::Collapsed);
    more.Click([this, title, value = body.Text()](auto &&, auto &&) { showReviewText(title, value); });
    // Match the actual available width, text scale and font, including after a pane resize.
    body.IsTextTrimmedChanged([weak = make_weak(more)](C::TextBlock const &sender, auto &&) {
        if (auto b = weak.get())
            b.Visibility(sender.IsTextTrimmed() ? X::Visibility::Visible : X::Visibility::Collapsed);
    });
    parent.Children().Append(more);
}
void renderChecks(JsonObject t)
{
    auto stack = control<C::StackPanel>(L"Evidence");
    auto reports = t.GetNamedArray(L"reports");
    text(L"PaneTitle", english ? L"Review" : L"任务验收");
    text(L"PaneNote", reports.Size()
                          ? (english ? L"Select a request to revisit its reply." : L"点击需求标题，回看对应回复")
                          : (english                  ? L"No results yet"
                             : t.HasKey(L"cleanedAt") ? L"没有检查记录"
                                                      : L"等待检查结果"));
    auto signature = get(t, L"id") + std::to_wstring((int)t.GetNamedNumber(L"version")) + std::to_wstring(english) +
                     std::to_wstring((int)root.ActualTheme());
    if (signature == paintedChecks)
        return;
    paintedChecks = signature;
    failureLogs.clear();
    stack.Children().Clear();
    int reportNumber = 0;
    for (auto item : reports)
    {
        ++reportNumber;
        failureLogs.emplace_back(nullptr);
        auto number = std::to_wstring(reportNumber);
        auto r = item.GetObject();
        auto checks = r.GetNamedArray(L"checks");
        auto files = r.GetNamedArray(L"files");
        auto decision = readDecision(r);
        auto const &review = decision.label;
        bool stale = r.GetNamedBoolean(L"stale");
        bool passed = get(r, L"result") == L"passed";
        bool pending =
            !t.HasKey(L"cleanedAt") && get(t, L"status") == L"needs_review" && reportNumber == (int)reports.Size();
        bool accepted = decision.accepted;
        auto waiver = r.GetNamedObject(L"waiver", JsonObject());
        auto waivedCriteria = waiver.GetNamedArray(L"criteria", JsonArray());
        auto waivedChecks = waiver.GetNamedArray(L"checks", JsonArray());
        auto isWaived = [&](JsonObject const &spec) {
            for (auto id : waivedChecks)
                if (id.GetString() == get(spec, L"id"))
                    return true;
            return false;
        };
        auto status = english ? L"Not checked" : L"未检查";
        auto color = L"Status";
        auto glyph = L"\uE946";
        if (stale)
        {
            status = english ? L"Outdated" : L"结果已过期";
            color = L"WritingInk";
            glyph = L"\uE895";
        }
        else if (!review.empty())
        {
            status = review.c_str();
            color = r.HasKey(L"waiver") ? L"WritingInk" : accepted ? L"PassColor" : L"FailColor";
            glyph = accepted ? L"\uE930" : L"\uE7A7";
        }
        else if (pending)
        {
            status = english ? L"Awaiting review" : L"等待人工验收";
            color = L"BlueBrush";
            glyph = L"\uE823";
        }
        else if (get(r, L"result") == L"cancelled" || get(r, L"result") == L"interrupted")
        {
            status = get(r, L"result") == L"cancelled" ? (english ? L"Checks cancelled" : L"检查已取消")
                                                       : (english ? L"Checks interrupted" : L"检查已中断");
            color = L"WritingInk";
        }
        else if (checks.Size())
        {
            status = passed ? (english ? L"Checks passed" : L"检查通过") : (english ? L"Check failed" : L"检查未通过");
            color = passed ? L"PassColor" : L"FailColor";
            glyph = passed ? L"\uE930" : L"\uEA39";
        }

        C::Grid entry;
        entry.ColumnSpacing(10);
        C::ColumnDefinition rail;
        rail.Width({20, X::GridUnitType::Pixel});
        entry.ColumnDefinitions().Append(rail);
        entry.ColumnDefinitions().Append(C::ColumnDefinition());
        if (reportNumber < (int)reports.Size())
        {
            C::Border stem;
            stem.Width(1);
            stem.Margin({0, 26, 0, 4});
            stem.Background(control<C::Border>(L"RightPane").BorderBrush());
            entry.Children().Append(stem);
        }
        C::FontIcon marker;
        marker.Glyph(glyph);
        marker.FontSize(16);
        marker.Margin({0, 3, 0, 0});
        marker.VerticalAlignment(X::VerticalAlignment::Top);
        marker.Foreground(tone(color));
        entry.Children().Append(marker);
        C::StackPanel card;
        card.Spacing(6);
        card.Padding({0, 0, 0, 20});
        C::Grid::SetColumn(card, 1);
        entry.Children().Append(card);
        C::Grid row;
        row.ColumnSpacing(6);
        row.ColumnDefinitions().Append(C::ColumnDefinition());
        C::ColumnDefinition fit;
        fit.Width({1, X::GridUnitType::Auto});
        row.ColumnDefinitions().Append(fit);
        auto heading = note(status, 13);
        heading.FontWeight(control<C::TextBlock>(L"Title").FontWeight());
        heading.Foreground(tone(color));
        heading.LineHeight(21);
        row.Children().Append(heading);
        auto clock = note(L"#" + number + L"    " + localClock(get(r, L"at")), 12, true);
        clock.VerticalAlignment(X::VerticalAlignment::Center);
        C::Grid::SetColumn(clock, 1);
        row.Children().Append(clock);
        card.Children().Append(row);

        auto runId = get(r, L"runId");
        auto request = reviewGoal(t, r);
        auto caption = note(request, 15);
        caption.LineHeight(22);
        if (!runId.empty())
        {
            auto link = mini(L"ReviewTurn" + number, request);
            link.HorizontalAlignment(X::HorizontalAlignment::Stretch);
            link.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
            link.Padding({0, 2, 0, 2});
            link.MinHeight(24);
            C::Grid content;
            caption.Margin({0, 0, 20, 0});
            content.Children().Append(caption);
            C::FontIcon arrow;
            arrow.Glyph(L"\uE76C");
            arrow.FontSize(12);
            arrow.Foreground(tone(L"BlueBrush"));
            arrow.HorizontalAlignment(X::HorizontalAlignment::Right);
            arrow.Margin({0, 0, 3, 0});
            content.Children().Append(arrow);
            link.Content(content);
            link.Click([this, runId, id = get(t, L"id")](auto &&, auto &&) {
                if (id == sessionId())
                    jumpToTurn(runId);
            });
            card.Children().Append(link);
        }
        else
            card.Children().Append(caption);
        limitReviewText(card, caption, L"ReviewRequest" + number, english ? L"Request" : L"需求全文");

        int field = 0;
        auto line = [&](wstring value, bool code = false) {
            auto b = note(value, 13);
            b.TextWrapping(X::TextWrapping::Wrap);
            b.IsTextSelectionEnabled(true);
            b.LineHeight(20);
            b.Foreground(tone(L"Status"));
            if (code)
                b.FontFamily(control<C::TextBlock>(L"Details").FontFamily());
            card.Children().Append(b);
            limitReviewText(card, b, L"ReviewField" + number + L"_" + std::to_wstring(++field),
                            code ? (english ? L"Check details" : L"检查详情")
                                 : (english ? L"Review details" : L"验收详情"));
            return b;
        };
        if (stale)
            line(english ? L"Run checks again." : L"请重新运行检查");
        wstring summary;
        if (!files.Size())
            summary = english ? L"No file changes recorded" : L"未记录文件变更";
        if (!checks.Size() || !review.empty() || pending || stale)
        {
            if (!summary.empty())
                summary += L"   ·   ";
            summary += evidenceSummary(r);
        }
        if (!summary.empty())
            line(summary);
        if (r.HasKey(L"stopReason") && get(r, L"stopReason") != L"cancelled")
            line(evidenceReason(get(r, L"stopReason")));
        if (r.HasKey(L"repairStop"))
            line((english ? L"Automatic repair stopped · "s : L"自动返工已停止 · "s) +
                 evidenceReason(get(r, L"repairStop")));
        if (r.HasKey(L"waiver"))
            line((english ? L"Waiver · "s : L"人工豁免 · "s) + get(waiver, L"reason")).Foreground(tone(L"WritingInk"));
        if (!review.empty())
        {
            C::ToolTipService::SetToolTip(heading, box_value(hstring(decision.summary())));
            if (stale)
                line(decision.summary());
            if (!decision.reason.empty())
            {
                auto feedback = note(decision.reason, 13);
                feedback.IsTextSelectionEnabled(true);
                card.Children().Append(feedback);
                limitReviewText(card, feedback, L"ReviewDecision" + number, english ? L"Feedback" : L"验收意见");
            }
        }
        if (files.Size())
        {
            C::Expander list;
            list.HorizontalAlignment(X::HorizontalAlignment::Stretch);
            list.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
            list.Header(
                box_value(hstring(std::to_wstring(files.Size()) + (english ? L" files at review" : L" 个文件变更"))));
            wstring names;
            for (auto file : files)
                names += wstring(file.GetString()) + L"\n";
            list.Content(prose(names, true));
            card.Children().Append(list);
        }
        auto verified = r.GetNamedArray(L"confirmedCriteria", JsonArray());
        auto criteria = r.GetNamedArray(L"criteria", JsonArray());
        C::StackPanel conditions;
        conditions.Spacing(6);
        int index = 0;
        for (auto condition : criteria)
        {
            bool done = false;
            for (auto i : verified)
                if (i.GetNumber() == index)
                    done = true;
            bool waived = false;
            for (auto i : waivedCriteria)
                if (i.GetNumber() == index)
                    waived = true;
            ++index;
            auto label = note((waived  ? (english ? L"Waived (unverified) · "s : L"已豁免（未验证） · "s)
                               : !done ? (english ? L"Unverified · "s : L"未验证 · "s)
                               : stale ? (english ? L"Outdated · "s : L"已过期 · "s)
                                       : (english ? L"Verified · "s : L"已核验 · "s)) +
                                  wstring(condition.GetString()),
                              13);
            label.IsTextSelectionEnabled(true);
            conditions.Children().Append(label);
            limitReviewText(conditions, label, L"ReviewCriterion" + number + L"_" + std::to_wstring(index),
                            english ? L"Review criterion" : L"验收条件");
        }
        if (criteria.Size() > 2)
        {
            C::Expander group;
            group.HorizontalAlignment(X::HorizontalAlignment::Stretch);
            group.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
            group.Header(
                box_value(hstring((english ? L"Manual review  "s : L"人工核验  "s) + std::to_wstring(verified.Size()) +
                                  L" / " + std::to_wstring(criteria.Size()))));
            group.Content(conditions);
            card.Children().Append(group);
        }
        else if (criteria.Size())
            card.Children().Append(conditions);
        int checkNumber = 0;
        for (auto c : checks)
        {
            ++checkNumber;
            auto check = c.GetObject(), spec = check.GetNamedObject(L"spec");
            auto cmd = get(spec, L"program");
            for (auto arg : spec.GetNamedArray(L"args"))
                cmd += L" " + wstring(arg.GetString());
            bool ok = get(check, L"status") == L"passed";
            auto title = line(cmd, true);
            auto resultRow =
                line(evidenceCode(check) + L"    ·    " + std::to_wstring((int)check.GetNamedNumber(L"durationMs")) +
                         L" ms" + (isWaived(spec) ? (english ? L" · Waived" : L" · 人工豁免") : L""),
                     true);
            resultRow.Foreground(tone(ok ? L"PassColor" : L"FailColor"));
            auto result = get(check, L"output");
            auto pos = result.find(L"!==");
            if (pos != wstring::npos)
            {
                auto start = result.rfind(L'\n', pos);
                start = start == wstring::npos ? 0 : start + 1;
                line(result.substr(start, result.find(L'\n', pos) - start), true);
            }
            if (!result.empty())
            {
                C::Expander exp;
                exp.HorizontalAlignment(X::HorizontalAlignment::Stretch);
                exp.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
                X::Automation::AutomationProperties::SetAutomationId(exp, L"CheckLog" + std::to_wstring(reportNumber) +
                                                                              L"_" + std::to_wstring(checkNumber));
                if (!ok && !failureLogs.back())
                    failureLogs.back() = exp;
                exp.Header(box_value(hstring(english ? L"Check output" : L"查看日志")));
                C::TextBlock output;
                output.Text(result);
                output.TextWrapping(X::TextWrapping::Wrap);
                output.IsTextSelectionEnabled(true);
                output.FontFamily(title.FontFamily());
                output.FontSize(12);
                output.LineHeight(19);
                exp.Content(output);
                card.Children().Append(exp);
            }
        }
        for (auto item : r.GetNamedArray(L"omitted", JsonArray()))
        {
            auto missing = item.GetObject(), spec = missing.GetNamedObject(L"spec");
            auto why = get(missing, L"reason");
            line(commandSummary(spec), true);
            line((why == L"interrupted" ? L""s : (english ? L"Not run · "s : L"未执行 · "s)) + evidenceReason(why) +
                 (isWaived(spec) ? (english ? L" · Waived" : L" · 人工豁免") : L""))
                .Foreground(tone(L"WritingInk"));
        }
        stack.Children().Append(entry);
    }
}
