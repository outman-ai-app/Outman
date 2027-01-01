// The active task owns one ordered, paged view of the durable event stream.
wstring threadId, paintedThread, paintedChecks;
// One optional failure log per report, in the same order as Evidence.
std::vector<C::Expander> failureLogs;
std::map<int64_t, JsonObject> entries;
int64_t beforeSeq = 0;
bool followTail = true, loadingHistory = false;
double lastFlowOffset = 0;
uint64_t historyRequest = 0;
int copyIndex = 0;
std::set<wstring> foldedBlocks, wrapOverrides;
std::set<wstring> openActivities;
std::map<wstring, C::StackPanel> turnAnchors;
wstring jumpRun;
int activityIndex = 0;
wstring blockPrefix;
int runBlock = 0;
// Keep a bounded recent set, including the pages needed to interpret each offset.
// The compact preview has a different layout, so its offsets are independent.
struct ParkedThread
{
    wstring id;
    std::map<int64_t, JsonObject> rows;
    std::set<wstring> folded, opened, wrapped;
    int64_t before = 0;
    double offset = 0;
    bool tail = true;
};
std::vector<ParkedThread> parked;
void forgetThread(wstring const &id)
{
    std::erase_if(parked, [&](auto const &p) { return p.id == id; });
}
wstring previewId;
std::map<wstring, double> previewOffsets;
bool restoreThread = false;
void drawPreview(JsonObject const &other)
{
    auto id = get(other, L"id");
    auto log = get(other, L"goal") + L"\n\n" + messages(other);
    auto flow = control<C::ScrollViewer>(L"OtherFlow");
    bool changed = previewId != id;
    if (!changed && control<C::TextBlock>(L"OtherLog").Text() == log)
        return;
    if (!previewId.empty() && flow.ViewportHeight() > 0)
        previewOffsets[previewId] = flow.ScrollableHeight() - flow.VerticalOffset() < 32
                                        ? -1. : flow.VerticalOffset();
    previewId = id;
    text(L"OtherLog", log);
    queue.TryEnqueue([this, id] {
        if (previewId != id || pinned != id || sessionId() == id) return;
        auto view = control<C::ScrollViewer>(L"OtherFlow");
        view.UpdateLayout();
        auto pos = previewOffsets.find(id);
        view.ChangeView(nullptr, pos == previewOffsets.end() || pos->second < 0
                                     ? view.ScrollableHeight() : pos->second, nullptr, true);
    });
}
void mergeThread(JsonObject data, bool prepend = false)
{
    auto id = get(data, L"taskId");
    if (id != threadId)
    {
        ParkedThread next;
        auto previous = std::find_if(parked.begin(), parked.end(), [&](auto const &p) { return p.id == id; });
        if (previous != parked.end())
        {
            next = std::move(*previous);
            parked.erase(previous);
        }
        entries.swap(next.rows);
        foldedBlocks.swap(next.folded);
        openActivities.swap(next.opened);
        wrapOverrides.swap(next.wrapped);
        std::swap(beforeSeq, next.before);
        std::swap(lastFlowOffset, next.offset);
        std::swap(followTail, next.tail);
        if (!threadId.empty())
        {
            next.id = threadId;
            parked.push_back(std::move(next));
            if (parked.size() > 3) parked.erase(parked.begin());
        }
        restoreThread = true;
        jumpRun.clear();
        threadId = id;
        ++historyRequest;
        loadingHistory = false;
        paintedThread.clear();
    }
    auto items = data.GetNamedArray(L"items");
    auto first = entries.empty() ? 0 : entries.begin()->first;
    if (!prepend && !entries.empty() && items.Size() &&
        items.GetAt(0).GetObject().GetNamedNumber(L"seq") > entries.rbegin()->first &&
        data.GetNamedValue(L"before").ValueType() == JsonValueType::Number)
    {
        entries.clear();
        lastFlowOffset = 0;
        restoreThread = true;
        paintedThread.clear();
        first = 0;
    }
    if (!first || prepend)
        beforeSeq = data.GetNamedValue(L"before").ValueType() == JsonValueType::Number
                        ? (int64_t)data.GetNamedNumber(L"before")
                        : 0;
    for (auto item : items)
    {
        auto e = item.GetObject();
        entries.try_emplace((int64_t)e.GetNamedNumber(L"seq"), e);
    }
}
void earlier()
{
    if (!ready || loadingHistory || !beforeSeq || sessionId() != threadId)
        return;
    auto key = threadId;
    auto cursor = beforeSeq;
    auto ticket = ++historyRequest;
    auto api = service;
    auto q = queue;
    loadingHistory = true;
    button(L"Earlier").IsEnabled(false);
    std::thread([=, this] {
        init_apartment();
        JsonObject result{nullptr};
        try
        {
            result = api->call(L"tasks/" + key + L"/conversation?before=" + std::to_wstring(cursor) + L"&pageSize=64");
        }
        catch (...)
        {
        }
        q.TryEnqueue([=, this] {
            if (threadId != key || api != service || ticket != historyRequest)
                return;
            loadingHistory = false;
            button(L"Earlier").IsEnabled(ready);
            if (!result)
            {
                jumpRun.clear();
                text(L"Status", english ? L"Could not load history" : L"读取历史失败，请重试");
                return;
            }
            if (sessionId() != key || cursor != beforeSeq || page != L"Workspace")
                return;
            auto flow = control<C::ScrollViewer>(L"Flow");
            std::set<wstring> pageRuns;
            bool overlapsVisibleRun = false;
            auto pageItems = result.GetNamedArray(L"items");
            for (auto value : pageItems)
            {
                auto run = get(value.GetObject(), L"runId");
                if (turnAnchors.contains(run)) overlapsVisibleRun = true;
                pageRuns.insert(run);
            }
            // Prefer a visible turn header. If reading inside a long turn, anchor
            // to its end so a prepended page doesn't move the visible text.
            auto body = stack(L"ThreadBody");
            double offset = flow.VerticalOffset(), distance = flow.ScrollableHeight() - offset;
            double nearest = flow.ActualHeight() + 1;
            wstring anchor;
            for (auto const &[run, panel] : turnAnchors)
            {
                auto y = panel.TransformToVisual(body).TransformPoint({0, 0}).Y - offset;
                if (y >= 0 && y < nearest)
                {
                    nearest = y;
                    anchor = run;
                }
            }
            restoreThread = true;
            mergeThread(result, true);
            if (overlapsVisibleRun || pageRuns.empty())
            {
                paintedThread.clear();
                render();
            }
            else
                drawThread(selected, &pageRuns, true);
            flow.UpdateLayout();
            restoreThread = false;
            if (!jumpRun.empty()) return jumpToTurn(jumpRun);
            double target = flow.ScrollableHeight() - distance;
            if (turnAnchors.contains(anchor))
                target = turnAnchors.at(anchor).TransformToVisual(body).TransformPoint({0, 0}).Y - nearest;
            lastFlowOffset = std::clamp(target, 0., flow.ScrollableHeight());
            followTail = flow.ScrollableHeight() - lastFlowOffset < 32;
            flow.ChangeView(nullptr, lastFlowOffset, nullptr, true);
            show(L"Latest", !followTail);
        });
    }).detach();
}
void scrollEnd()
{
    auto flow = control<C::ScrollViewer>(L"Flow");
    if (loadingHistory)
    {
        ++historyRequest;
        loadingHistory = false;
        button(L"Earlier").IsEnabled(ready);
    }
    jumpRun.clear();
    followTail = true;
    lastFlowOffset = flow.ScrollableHeight();
    flow.ChangeView(nullptr, flow.ScrollableHeight(), nullptr, true);
    show(L"Latest", false);
}
// Keep the clock and animation outside Turns so streamed text never restarts them.
winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer waitClock{nullptr};
X::Media::Animation::Storyboard waitWave{nullptr};
winrt::clock::time_point waitStart{};
wstring waitRun;
bool waveActive = false;
void tickWait()
{
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(winrt::clock::now() - waitStart).count();
    text(L"WaitElapsed", std::to_wstring(std::max(0LL, elapsed)) + (english ? L" s" : L" 秒"));
}
void updateWait()
{
    auto state = selected ? get(selected, L"status") : L""s;
    bool waiting = ready && page == L"Workspace" && busy(state) && state != L"waiting_approval";
    show(L"RunWait", waiting);
    if (!waiting)
    {
        if (waitClock && waitClock.IsRunning())
            waitClock.Stop();
        if (waveActive)
            waitWave.Stop();
        waveActive = false;
        waitRun.clear();
        return;
    }
    auto runs = selected.GetNamedArray(L"runs");
    auto run = runs.Size() ? runs.GetAt(runs.Size() - 1).GetObject() : nullptr;
    // A manual recheck can run days after the last model turn.
    bool preparing = selected.HasKey(L"preparation") && get(selected.GetNamedObject(L"preparation"), L"status") == L"running";
    auto checking = state == L"verifying" || preparing;
    auto id = checking ? sessionId() + L"/check" : run ? get(run, L"id") : sessionId();
    if (id != waitRun)
    {
        waitRun = id;
        waitStart = winrt::clock::now();
        SYSTEMTIME utc{};
        FILETIME file{};
        if (!checking && run && swscanf_s(get(run, L"at").c_str(), L"%hu-%hu-%huT%hu:%hu:%hu.%hu", &utc.wYear,
                &utc.wMonth, &utc.wDay, &utc.wHour, &utc.wMinute, &utc.wSecond, &utc.wMilliseconds) == 7 &&
            SystemTimeToFileTime(&utc, &file))
            waitStart = winrt::clock::from_file_time(file);
    }
    auto phase = state == L"running" ? (english ? L"Thinking"s : L"正在思考"s) : label(state);
    if (preparing && state != L"stopping") phase = label(L"preparing");
    if (control<C::TextBlock>(L"WaitPhase").Text() != phase)
        text(L"WaitPhase", phase);
    tickWait();
    if (!waitClock.IsRunning())
        waitClock.Start();
    BOOL enabled = FALSE;
    bool motion = pageMotion && SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) && enabled;
    if (motion != waveActive)
    {
        if (motion)
            waitWave.Begin();
        else
            waitWave.Stop();
        waveActive = motion;
    }
}
void connectWait()
{
    namespace A = X::Media::Animation;
    waitClock = queue.CreateTimer();
    waitClock.Interval(std::chrono::seconds(1));
    waitClock.Tick([this](auto &&, auto &&) { tickWait(); });
    waitWave = A::Storyboard();
    auto matrix = control<C::Canvas>(L"WaitMatrix");
    for (auto dot : matrix.Children())
    {
        auto diagonal = (C::Canvas::GetLeft(dot) + C::Canvas::GetTop(dot)) / 6.;
        dot.Opacity(0.35 + 0.15 * diagonal);
        A::DoubleAnimation pulse;
        pulse.From(0.22);
        pulse.To(1.0);
        pulse.Duration(X::DurationHelper::FromTimeSpan(std::chrono::milliseconds(540)));
        pulse.BeginTime(winrt::Windows::Foundation::TimeSpan(std::chrono::milliseconds(int(120 * diagonal))));
        pulse.AutoReverse(true);
        pulse.RepeatBehavior(A::RepeatBehaviorHelper::Forever());
        A::Storyboard::SetTarget(pulse, dot);
        A::Storyboard::SetTargetProperty(pulse, L"Opacity");
        waitWave.Children().Append(pulse);
    }
}
void connectFlow()
{
    connectWait();
    control<C::ScrollViewer>(L"Flow").ViewChanged([this](auto const &s, auto const &) {
        auto flow = s.template as<C::ScrollViewer>();
        if (page != L"Workspace" || !selected || flow.ViewportHeight() <= 0 ||
            restoreThread || sessionId() != threadId)
            return;
        auto offset = flow.VerticalOffset();
        if (!jumpRun.empty())
            followTail = false;
        else if (flow.ScrollableHeight() - offset < 32)
            followTail = true;
        else if (offset + 1 < lastFlowOffset)
            followTail = false;
        lastFlowOffset = offset;
        show(L"Latest", !followTail);
    });
    // A shorter window or a growing composer changes the viewport even when the text is unchanged.
    auto reposition = [this](auto &&, auto &&) {
        if (!followTail || restoreThread || loadingHistory || !jumpRun.empty()) return;
        queue.TryEnqueue([this, id = threadId] {
            if (page != L"Workspace" || !selected || restoreThread || loadingHistory || sessionId() != id || id != threadId || !jumpRun.empty())
                return;
            if (followTail)
                scrollEnd();
        });
    };
    stack(L"ThreadBody").SizeChanged(reposition);
    control<C::ScrollViewer>(L"Flow").SizeChanged(reposition);
}
auto tone(hstring id)
{
    return control<C::TextBlock>(id).Foreground();
}
C::TextBlock prose(wstring const &s, bool code = false)
{
    auto t = note(s, 14);
    t.FontSize(code ? 13 : 15);
    t.LineHeight(code ? 20 : 24);
    t.IsTextSelectionEnabled(true);
    if (code)
        t.FontFamily(control<C::TextBlock>(L"Details").FontFamily());
    return t;
}
C::Button mini(wstring id, wstring title)
{
    C::Button b;
    b.Style(button(L"Rows").Style());
    b.Content(box_value(hstring(title)));
    b.FontSize(12);
    b.Padding({10, 3, 10, 3});
    X::Automation::AutomationProperties::SetAutomationId(b, id);
    X::Automation::AutomationProperties::SetName(b, title);
    return b;
}
C::Button copyTextAction(wstring id, wstring title, wstring value)
{
    auto copy = mini(id, title);
    copy.Click([this, value = std::move(value)](auto const &sender, auto &&) {
        try
        {
            namespace DT = winrt::Windows::ApplicationModel::DataTransfer;
            DT::DataPackage package;
            package.SetText(value);
            DT::Clipboard::SetContent(package);
            sender.template as<C::Button>().Content(box_value(hstring(english ? L"Copied" : L"已复制")));
        }
        catch (...)
        {
            text(L"Status", english ? L"Clipboard unavailable" : L"剪贴板不可用");
        }
    });
    return copy;
}
C::RichTextBlock formattedReply(wstring const &body)
{
    C::RichTextBlock text;
    text.IsTextSelectionEnabled(true);
    text.FontSize(15);
    text.LineHeight(24);
    text.Foreground(tone(L"Title"));
    for (auto const &row : transcript::paragraphs(body))
    {
        X::Documents::Paragraph paragraph;
        if (row.heading)
        {
            paragraph.FontSize(row.heading == 1 ? 21 : row.heading == 2 ? 18 : 16);
            paragraph.FontWeight(control<C::TextBlock>(L"Title").FontWeight());
            paragraph.Margin({0, text.Blocks().Size() ? 10. : 0., 0, 5});
            paragraph.LineHeight(30);
        }
        if (row.quote)
        {
            paragraph.Margin({14, 3, 0, 3});
            paragraph.Foreground(tone(L"History"));
        }
        for (auto const &piece : row.spans)
        {
            X::Documents::Run run;
            run.Text(piece.text);
            if (piece.style == transcript::Style::Strong)
                run.FontWeight(control<C::TextBlock>(L"Title").FontWeight());
            if (piece.style == transcript::Style::Code)
            {
                run.FontFamily(control<C::TextBlock>(L"Details").FontFamily());
                run.FontSize(14);
                run.Foreground(tone(L"BlueBrush"));
            }
            paragraph.Inlines().Append(run);
        }
        text.Blocks().Append(paragraph);
    }
    return text;
}
void codePanel(C::StackPanel parent, wstring lang, wstring value, wstring key = {})
{
    C::StackPanel panel;
    panel.CornerRadius({11, 11, 11, 11});
    panel.Background(control<C::Grid>(L"NoticePanel").Background());
    panel.BorderBrush(control<C::Border>(L"RightPane").BorderBrush());
    panel.BorderThickness({1, 1, 1, 1});
    C::Grid header;
    header.Padding({5, 3, 5, 3});
    C::ColumnDefinition caption, tools;
    tools.Width({1, X::GridUnitType::Auto});
    header.ColumnDefinitions().Append(caption);
    header.ColumnDefinitions().Append(tools);
    if (key.empty()) key = blockPrefix + std::to_wstring(runBlock++);
    auto suffix = std::to_wstring(copyIndex++);
    if (lang == L"js")
        lang = L"JavaScript";
    else if (lang == L"ts")
        lang = L"TypeScript";
    else if (lang == L"py")
        lang = L"Python";
    auto kind = note(lang.empty() ? (english ? L"Code" : L"代码") : lang, 12, true);
    kind.VerticalAlignment(X::VerticalAlignment::Center);
    kind.Foreground(tone(L"BlueBrush"));
    kind.FontWeight(control<C::TextBlock>(L"Title").FontWeight());
    kind.MaxLines(1);
    kind.TextTrimming(X::TextTrimming::CharacterEllipsis);
    auto fold = mini(L"FoldCode" + suffix, L"");
    C::Grid heading;
    heading.ColumnSpacing(8);
    C::ColumnDefinition iconColumn;
    iconColumn.Width({1, X::GridUnitType::Auto});
    heading.ColumnDefinitions().Append(iconColumn);
    heading.ColumnDefinitions().Append(C::ColumnDefinition());
    C::FontIcon arrow;
    arrow.FontSize(11);
    arrow.Foreground(tone(L"BlueBrush"));
    heading.Children().Append(arrow);
    C::Grid::SetColumn(kind, 1);
    heading.Children().Append(kind);
    fold.Content(heading);
    fold.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
    fold.HorizontalAlignment(X::HorizontalAlignment::Stretch);
    header.Children().Append(fold);
    auto copy = copyTextAction(L"CopyCode" + suffix, english ? L"Copy" : L"复制代码", value);
    copy.HorizontalAlignment(X::HorizontalAlignment::Right);
    C::StackPanel actions;
    actions.HorizontalAlignment(X::HorizontalAlignment::Right);
    actions.Orientation(C::Orientation::Horizontal);
    auto wrap = mini(L"WrapCode" + suffix, english ? L"Unwrap" : L"取消换行");
    actions.Children().Append(wrap);
    actions.Children().Append(copy);
    C::Grid::SetColumn(actions, 1);
    header.Children().Append(actions);
    panel.Children().Append(header);
    // Flow owns vertical scrolling. Wrapped output needs no nested scroll viewer.
    C::Border viewport;
    viewport.Padding({14, 10, 14, 12});
    viewport.Background(control<C::Border>(L"Composer").Background());
    viewport.BorderBrush(panel.BorderBrush());
    viewport.BorderThickness({0, 1, 0, 0});
    if (value.ends_with(L"\n"))
        value.pop_back();
    auto source = prose(value, true);
    source.LineHeight(22);
    auto lines = value.empty() ? 0 : 1 + std::count(value.begin(), value.end(), L'\n');
    auto lineLabel = std::to_wstring(lines) + (english ? (lines == 1 ? L" line" : L" lines") : L" 行");
    auto captionText = wstring(kind.Text());
    kind.Text(captionText + L"   ·   " + lineLabel);
    auto applyWrap = [this, viewport, source, key](C::Button const &b) {
        bool wrapped = wrapCode != wrapOverrides.contains(key);
        if (auto old = viewport.Child().try_as<C::ScrollView>())
            old.Content(nullptr);
        viewport.Child(nullptr);
        source.TextWrapping(wrapped ? X::TextWrapping::Wrap : X::TextWrapping::NoWrap);
        if (wrapped)
            viewport.Child(source);
        else
        {
            // A horizontal-only ScrollViewer remaps vertical wheel input to X.
            // Leave wheel input to Flow even when the line overflows horizontally.
            C::ScrollView horizontal;
            horizontal.ContentOrientation(C::ScrollingContentOrientation::Horizontal);
            horizontal.IgnoredInputKinds(C::ScrollingInputKinds::MouseWheel);
            horizontal.VerticalScrollMode(C::ScrollingScrollMode::Disabled);
            horizontal.VerticalScrollBarVisibility(C::ScrollingScrollBarVisibility::Hidden);
            horizontal.HorizontalScrollMode(C::ScrollingScrollMode::Enabled);
            horizontal.HorizontalScrollBarVisibility(C::ScrollingScrollBarVisibility::Auto);
            horizontal.Content(source);
            viewport.Child(horizontal);
        }
        auto label = hstring(wrapped ? (english ? L"Unwrap" : L"取消换行") : (english ? L"Wrap" : L"自动换行"));
        b.Content(box_value(label));
        X::Automation::AutomationProperties::SetName(b, label);
    };
    applyWrap(wrap);
    wrap.Click([this, key, applyWrap](auto const &sender, auto &&) {
        if (!wrapOverrides.erase(key))
            wrapOverrides.insert(key);
        applyWrap(sender.template as<C::Button>());
    });
    auto applyFold = [this, key, viewport, arrow, wrap, kind](C::Button const &b) {
        bool closed = foldedBlocks.contains(key);
        arrow.Glyph(closed ? L"\uE76C" : L"\uE70D");
        viewport.Visibility(closed ? X::Visibility::Collapsed : X::Visibility::Visible);
        wrap.Visibility(closed ? X::Visibility::Collapsed : X::Visibility::Visible);
        auto label = hstring(closed ? (english ? L"Expand " : L"展开 ") : (english ? L"Collapse " : L"折叠 ")) +
                     kind.Text();
        X::Automation::AutomationProperties::SetName(b, label);
        C::ToolTipService::SetToolTip(b, box_value(label));
    };
    applyFold(fold);
    fold.Click([this, key, applyFold](auto const &sender, auto &&) {
        followTail = false;
        if (!foldedBlocks.erase(key))
            foldedBlocks.insert(key);
        applyFold(sender.template as<C::Button>());
    });
    panel.Children().Append(viewport);
    parent.Children().Append(panel);
}
void appendBlock(C::StackPanel const &parent, transcript::Block const &block)
{
    if (block.code)
        codePanel(parent, block.language, block.body);
    else
        parent.Children().Append(formattedReply(block.body));
}
void appendText(C::StackPanel parent, wstring raw)
{
    if (demo)
        raw = demoMessage(raw);
    for (auto const &block : transcript::split(raw))
        appendBlock(parent, block);
}
wstring localClock(wstring at)
{
    SYSTEMTIME utc{}, t{};
    if (swscanf_s(at.c_str(), L"%hu-%hu-%huT%hu:%hu:%hu", &utc.wYear, &utc.wMonth, &utc.wDay, &utc.wHour,
                  &utc.wMinute, &utc.wSecond) != 6 ||
        !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &t))
        return {};
    wchar_t s[32]{};
    swprintf_s(s, L"%02d/%02d  %02d:%02d", t.wMonth, t.wDay, t.wHour, t.wMinute);
    return s;
}
void appendActivity(C::StackPanel parent, JsonObject e, JsonObject task)
{
    auto kind = get(e, L"type");
    wstring detail;
    approval::Explanation info;
    if (kind == L"approval.created")
    {
        for (auto item : task.GetNamedArray(L"approvals", JsonArray()))
        {
            auto a = item.GetObject();
            if (get(a, L"id") != get(e, L"approvalId"))
                continue;
            auto result = get(a, L"decision");
            if (result.empty())
                return;
            info = approval::explain(get(a, L"summary"), english);
            detail = (result == L"allow"  ? (english ? L"Allowed once" : L"已允许一次")
                      : result == L"deny" ? (english ? L"Denied" : L"已拒绝")
                                          : (english ? L"Expired" : L"已过期")) +
                     L"   ·   "s + info.purpose;
        }
    }
    else if (kind.starts_with(L"run."))
        detail = label(kind.substr(4));
    if (detail.empty())
        return;
    auto line = note(detail, 13, true);
    line.Padding({12, 4, 0, 4});
    line.IsTextSelectionEnabled(true);
    C::Border activity;
    activity.BorderThickness({2, 0, 0, 0});
    activity.BorderBrush(tone(kind == L"approval.created" ? L"BlueBrush" : L"History"));
    activity.Child(line);
    parent.Children().Append(activity);
    if (!info.details.empty())
    {
        info.impact.clear();
        approvalDetails(parent, info, hstring(L"ApprovalHistory_" + get(e, L"approvalId")));
    }
}

#include "Activity.inl"
void appendReport(C::StackPanel parent, JsonObject report, bool latest, int i)
{
    auto checks = report.GetNamedArray(L"checks"), files = report.GetNamedArray(L"files");
    bool pass = get(report, L"result") == L"passed", stale = report.GetNamedBoolean(L"stale");
    wstring title = stale            ? (english ? L"Outdated" : L"结果已过期")
                    : !checks.Size() || get(report,L"result")==L"interrupted" || get(report,L"result")==L"cancelled" ? evidenceSummary(report)
                    : pass           ? (english ? L"Checks passed" : L"检查通过")
                                     : (english ? L"Check failed" : L"检查未通过");
    C::StackPanel card;
    auto decisionInfo = readDecision(report);
    bool manual = !stale && !checks.Size() && !decisionInfo.label.empty();
    bool accepted = decisionInfo.accepted;
    auto ink = tone(manual ? (accepted ? L"PassColor" : L"FailColor")
                           : stale || !checks.Size() ? L"Status" : pass ? L"PassColor" : L"FailColor");
    auto review = decisionInfo.summary();
    if (manual)
    {
        review = decisionInfo.clock.empty() ? title : decisionInfo.clock + L"   ·   " + title;
        title = decisionInfo.label;
    }
    if (report.HasKey(L"waiver"))
        review += (english? L"\nWaiver · "s:L"\n人工豁免 · "s) + get(report.GetNamedObject(L"waiver"),L"reason");
    if (!decisionInfo.reason.empty()) review += L"\n" + decisionInfo.reason;
    card.Style(root.Resources().Lookup(box_value(L"ReviewSummary")).as<X::Style>());
    C::Grid header;
    C::FontIcon statusIcon;
    statusIcon.Glyph(manual ? (accepted ? L"\uE930" : L"\uE7A7")
                            : stale || !checks.Size() ? L"\uE946" : pass ? L"\uE930" : L"\uEA39");
    statusIcon.FontSize(17);
    statusIcon.Foreground(ink);
    statusIcon.HorizontalAlignment(X::HorizontalAlignment::Left);
    header.Children().Append(statusIcon);
    auto heading = note(title, 15);
    heading.VerticalAlignment(X::VerticalAlignment::Center);
    heading.Margin({25, 0, 90, 0});
    heading.Foreground(ink);
    header.Children().Append(heading);
    {
        auto open = mini(L"RunChecks" + std::to_wstring(i), english ? L"Details  ›" : L"检查详情  ›");
        open.HorizontalAlignment(X::HorizontalAlignment::Right);
        open.Click([this, i, task = sessionId()](auto &&, auto &&) {
            if (!ready || task != sessionId())
                return;
            action(L"Checks");
            auto cards = stack(L"Evidence").Children();
            if (i >= (int)cards.Size())
                return;
            auto card = cards.GetAt(i).as<X::FrameworkElement>();
            if (i < (int)failureLogs.size() && failureLogs[i])
                failureLogs[i].IsExpanded(true);
            // Anchor the report header, even when the expanded output exceeds a page.
            auto log = control<C::ScrollViewer>(L"LogView");
            log.UpdateLayout();
            auto top = card.TransformToVisual(log).TransformPoint({0, 0}).Y;
            log.ChangeView(nullptr, std::clamp(log.VerticalOffset() + top - 8., 0., log.ScrollableHeight()),
                           nullptr, true);
        });
        header.Children().Append(open);
    }
    card.Children().Append(header);
    if (report.HasKey(L"review"))
    {
        C::StackPanel body;
        body.Margin({25, 0, 0, 2});
        auto decision = note(review, 13);
        decision.Foreground(tone(L"Status"));
        decision.IsTextSelectionEnabled(true);
        body.Children().Append(decision);
        card.Children().Append(body);
        limitReviewText(body, decision, L"RunDecision" + std::to_wstring(i), english ? L"Decision" : L"验收意见");
    }
    int commandIndex = 0;
    for (auto c : checks)
    {
        auto check = c.GetObject(), spec = check.GetNamedObject(L"spec");
        auto name = get(spec, L"program");
        for (auto arg : spec.GetNamedArray(L"args"))
            name += L" " + wstring(arg.GetString());
        auto code = evidenceCode(check);
        C::Grid result;
        result.ColumnSpacing(10);
        result.ColumnDefinitions().Append(C::ColumnDefinition());
        C::ColumnDefinition compact;
        compact.Width({1, X::GridUnitType::Auto});
        result.ColumnDefinitions().Append(compact);
        result.ColumnDefinitions().Append(C::ColumnDefinition());
        result.ColumnDefinitions().GetAt(2).Width({1, X::GridUnitType::Auto});
        auto cmd = prose(name, true);
        auto exit = prose(code, true);
        exit.Foreground(tone(get(check, L"status") == L"passed" ? L"PassColor" : L"FailColor"));
        auto duration = note(std::to_wstring((int)check.GetNamedNumber(L"durationMs")) + L" ms", 12, true);
        C::Grid::SetColumn(exit, 1);
        C::Grid::SetColumn(duration, 2);
        for (auto item : {cmd, exit, duration})
        {
            item.VerticalAlignment(X::VerticalAlignment::Center);
            result.Children().Append(item);
        }
        card.Children().Append(result);
        limitReviewText(card, cmd, L"RunCommand" + std::to_wstring(i) + L"_" + std::to_wstring(++commandIndex),
                        english ? L"Command" : L"检查命令");
    }
    if (files.Size())
    {
        C::Expander more;
        more.HorizontalAlignment(X::HorizontalAlignment::Stretch);
        more.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
        more.Header(box_value(
            hstring(std::to_wstring(files.Size()) + (english ? L" files at this check" : L" 个文件变更"))));
        attachReportFiles(more, report, L"RunFile" + std::to_wstring(i));
        X::Automation::AutomationProperties::SetAutomationId(more, L"RunFiles" + std::to_wstring(i));
        C::Grid links;
        links.ColumnSpacing(8);
        links.ColumnDefinitions().Append(C::ColumnDefinition());
        C::ColumnDefinition fit;
        fit.Width({1, X::GridUnitType::Auto});
        links.ColumnDefinitions().Append(fit);
        links.Children().Append(more);
        if (latest && !stale)
        {
            auto diff = mini(L"RunDiff", english ? L"Current changes  ›" : L"当前变更  ›");
            diff.Foreground(tone(L"BlueBrush"));
            diff.VerticalAlignment(X::VerticalAlignment::Top);
            diff.Margin({0, 8, 0, 0});
            diff.Click([this, id = sessionId(), snapshot = get(report, L"snapshotId")](auto &&, auto &&) {
                openDiffFile(id, L"", snapshot);
            });
            C::Grid::SetColumn(diff, 1);
            links.Children().Append(diff);
        }
        card.Children().Append(links);
    }
    parent.Children().Append(card);
}
wstring runIssue(wstring const &code)
{
    static const std::map<wstring, std::pair<wstring, wstring>> errors{
        {L"PREPARATION_FAILED", {L"工作目录准备未完成，Agent 未启动。请查看准备日志。", L"Preparation failed before the Agent started. See the preparation log."}},
        {L"FAST_MODE_UNAVAILABLE", {L"当前模型未启用快速模式。请关闭快速模式后重试，或选择其他模型。", L"Fast mode is unavailable for this model. Turn it off or choose another model."}},
        {L"CHAT_TOOL_BLOCKED", {L"普通对话已拦截工具请求。需要处理文件时，请选择 Git 项目。", L"Tool request blocked in chat. Select a Git project to work with files."}},
        {L"CHAT_PROTOCOL", {L"渠道未返回可读取的流式消息，请检查协议和模型。", L"Check that the provider and model support streaming."}},
        {L"PERMISSION_UNAVAILABLE", {L"当前 Codex 未启用所选权限，已停止发送。请检查版本或切换权限。", L"Codex could not apply the selected permissions. Check its version or choose another mode."}},
        {L"INVALID_KEY", {L"认证失败（401）。请检查渠道密钥和认证方式。", L"Authentication failed (401). Check the key and authentication method."}},
        {L"FORBIDDEN", {L"服务商拒绝了对话请求（403）。请确认该密钥有权使用所选模型。", L"Chat request denied (403). Check model access for this key."}},
        {L"INSUFFICIENT_FUNDS", {L"余额或配额不足，请查看服务商用量。", L"Check your provider balance and quota."}},
        {L"RATE_LIMIT", {L"已触发限流，请稍后再试并检查配额。", L"Rate limit reached. Check your quota or retry later."}},
        {L"NETWORK", {L"连接中断，请检查网络、代理和渠道地址。", L"Connection lost. Check your network, proxy and provider URL."}},
        {L"UNSUPPORTED", {L"找不到接口或模型，请检查渠道地址和模型 ID。", L"Check the provider URL and model ID."}},
        {L"REQUEST_REJECTED", {L"服务商无法处理请求，请核对模型 ID 和接口协议。", L"Request rejected. Check the model ID and protocol."}},
        {L"MODEL_UNAVAILABLE", {L"模型不可用，请新建会话并选择其他模型。", L"Model unavailable. Choose another model in a new chat."}},
        {L"CONTEXT_LIMIT", {L"已超出上下文长度，请缩短消息或新建会话。", L"Context limit reached. Shorten the message or start a new chat."}},
        {L"PROVIDER_ERROR", {L"服务商返回异常，请检查服务状态后重试。", L"Check the provider status before retrying."}},
        {L"CREDENTIAL_DENIED", {L"无法使用已保存的密钥，请在设置 → 模型服务商中检查渠道和密钥。", L"Saved key unavailable. Check the channel and key in Settings → Providers."}},
        {L"CLI_MISSING", {L"找不到 Agent，请在设置中检查安装位置。", L"Check the agent installation in Settings."}},
        {L"HANDSHAKE_FAILED", {L"Agent 启动失败，请检查安装和版本。", L"Agent startup failed. Check the installation and version."}},
        {L"SESSION_CHANGED", {L"未能恢复原会话，请新建会话。", L"Could not resume this session. Start a new chat."}},
        {L"TIMEOUT", {L"运行已超时，请检查任务时限和用量。", L"Run timed out. Check the task time limit and usage."}},
        {L"INCOMPLETE", {L"回复不完整，请先核对用量，再决定是否继续。", L"Incomplete response. Check usage before continuing."}}};
    auto it = errors.find(code);
    if (it != errors.end())
        return english ? it->second.second : it->second.first;
    return (english ? L"Run failed. Check agent status and usage before retrying. "s
                    : L"运行失败，请先检查 Agent 状态和用量再重试。"s) + L" (" + code + L")";
}
void reopenFailedWithModel(JsonObject task, JsonObject failedRun)
{
    auto message = get(failedRun, L"message");
    auto projectId = get(task, L"projectId");
    if (!ready || sessionId() != get(task, L"id") || activeProjectId() != projectId ||
        get(selected, L"status") != L"failed" || message.empty() ||
        selected.GetNamedNumber(L"version") != task.GetNamedNumber(L"version"))
        return;
    int index = 0;
    for (uint32_t i = 0; i < channels.Size(); ++i)
        if (get(channels.GetAt(i).GetObject(), L"id") == get(task, L"provider"))
            index = int(i + 1);
    if (!index)
        return actionError(L"CHANNEL_UNAVAILABLE");
    auto profile = channels.GetAt(index - 1).GetObject();
    if (profile.GetNamedNumber(L"version") != task.GetNamedNumber(L"providerVersion") &&
        MessageBoxW(hwnd, ((english ? L"Channel changed. Use its current address for the new draft?\n"s
                                      : L"原渠道配置已修改，是否使用以下最新地址新建草稿？\n"s) +
                           get(profile, L"base")).c_str(), L"Outman", MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return;
    auto &draft = drafts[L"new/" + projectId];
    if (!draft.empty() && draft != message &&
        MessageBoxW(hwnd, english ? L"Replace the current new-chat draft with the failed message?"
                                  : L"已有未发送的新会话草稿，是否用失败消息替换它？",
                    L"Outman", MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return;
    draft = message;
    settingsByDraft[L"new/" + projectId] = safeSettings(failedRun);
    pinned.clear();
    selectTask(nullptr);
    control<C::ComboBox>(L"ComposerChannel").SelectedIndex(index);
    loadModels(index);
    restoreModel(L"");
    retryDraft = draftKey();
    control<C::ComboBox>(L"ComposerModel").Focus(X::FocusState::Keyboard);
    updateDraft();
}
winrt::fire_and_forget editMessage(C::Button source, wstring id, wstring message)
{
    auto api = service;
    auto current = [&] {
        return page == L"Workspace" && selected && sessionId() == id && api == service &&
               !historyOnly() && !selected.GetNamedBoolean(L"archived") && !submittingDraft() && !composing;
    };
    if (inputBusy() || !current() || message.empty())
        co_return;
    auto original = goal().Text();
    if (!original.empty() && wstring(original) != message)
    {
        source.IsEnabled(false);
        dialogOpen = true;
        try
        {
            auto dialog = prompt(english ? L"Replace your draft?" : L"替换当前草稿？", L"\uE70F",
                                 english ? L"Replace" : L"替换草稿");
            dialog.Content(box_value(hstring(english ? L"This message will replace your unsent text. Nothing will be sent."
                                                     : L"这条消息将替换输入框里未发送的内容。替换后可继续编辑，不会自动发送。")));
            auto result = co_await dialog.ShowAsync();
            dialogOpen = false;
            source.IsEnabled(true);
            if (result != C::ContentDialogResult::Primary || !current() || goal().Text() != original)
                co_return;
        }
        catch (...)
        {
            dialogOpen = false;
            source.IsEnabled(true);
            co_return;
        }
    }
    goal().Text(message);
    focusEditor();
    goal().Select(static_cast<int>(goal().Text().size()), 0);
}
// Only the last uninterrupted group can grow. Everything before it stays attached,
// including text selections, expanded approvals and horizontal code viewports.
struct StreamTail
{
    wstring layout, run, kind, raw;
    int64_t seq = 0;
    size_t count = 0;
    uint32_t start = 0;
    int code = 0, activity = 0;
    std::vector<transcript::Block> blocks;
    std::vector<JsonObject> tools;
} streamTail;
void extendTail(C::StackPanel const &turn, wstring const &kind, int64_t first, int64_t last)
{
    auto &tail = streamTail;
    auto children = turn.Children();
    if (tail.kind != kind)
    {
        tail.kind = kind;
        tail.start = children.Size();
        tail.code = runBlock;
        tail.activity = activityIndex;
        tail.raw.clear();
        tail.blocks.clear();
        tail.tools.clear();
    }
    for (auto it = entries.find(first); it != entries.end() && it->first <= last; ++it)
    {
        if (kind == L"run.output") tail.raw += get(it->second, L"text");
        else tail.tools.push_back(it->second);
    }
    if (kind == L"run.activity")
    {
        while (children.Size() > tail.start) children.RemoveAtEnd();
        activityIndex = tail.activity;
        appendTools(turn, tail.tools, true);
        return;
    }
    auto blocks = transcript::split(tail.raw);
    uint32_t keep = 0;
    // copyIndex stays monotonic: expanding an earlier tool can create copy buttons at any time.
    runBlock = tail.code;
    while (keep < blocks.size() && keep < tail.blocks.size() && blocks[keep] == tail.blocks[keep])
    {
        if (blocks[keep].code) ++runBlock;
        ++keep;
    }
    while (children.Size() > tail.start + keep) children.RemoveAtEnd();
    for (size_t i = keep; i < blocks.size(); ++i) appendBlock(turn, blocks[i]);
    tail.blocks = std::move(blocks);
}
bool updateStream(wstring const &layout)
{
    auto &tail = streamTail;
    if (paintedThread.empty() || tail.layout != layout || !turnAnchors.contains(tail.run) ||
        entries.size() <= tail.count || (tail.seq && !entries.contains(tail.seq)))
        return false;
    auto first = entries.upper_bound(tail.seq);
    size_t count = tail.count;
    for (auto it = first; it != entries.end(); ++it)
    {
        auto kind = get(it->second, L"type");
        if (get(it->second, L"runId") != tail.run || (kind != L"run.output" && kind != L"run.activity"))
            return false;
        ++count;
    }
    if (count != entries.size()) return false;
    while (first != entries.end())
    {
        auto start = first->first;
        auto kind = get(first->second, L"type");
        do { tail.seq = first++->first; }
        while (first != entries.end() && get(first->second, L"type") == kind);
        extendTail(turnAnchors.at(tail.run), kind, start, tail.seq);
    }
    tail.count = count;
    return true;
}
void drawThread(JsonObject task, std::set<wstring> const *onlyRuns = nullptr, bool prepend = false)
{
    if (page != L"Workspace")
        return;
    auto id = get(task, L"id");
    auto turnRows = stack(L"Turns").Children();
    C::StackPanel prefix;
    bool incrementalPrepend = prepend && onlyRuns && id == threadId;
    auto rows = incrementalPrepend ? prefix.Children() : turnRows;
    bool loaded = id == threadId;
    auto layoutKey = id + L"/" + std::to_wstring((int64_t)task.GetNamedNumber(L"version")) + L"/" +
                     std::to_wstring(english) + L"/" + std::to_wstring((int)root.ActualTheme()) +
                     L"/" + std::to_wstring(loaded) + L"/" + std::to_wstring(beforeSeq);
    auto plan = task.HasKey(L"preparation") ? task.GetNamedObject(L"preparation") : nullptr;
    if (plan) layoutKey += L"/plan/" + std::to_wstring((int)plan.GetNamedNumber(L"revision"));
    auto signature = layoutKey + L"/" + std::to_wstring(loaded ? entries.size() : 0) + L"/" +
                     std::to_wstring(loaded && !entries.empty() ? entries.rbegin()->first : 0);
    if (signature == paintedThread)
        return;
    if (!incrementalPrepend && loaded && updateStream(layoutKey))
    {
        paintedThread = signature;
        return;
    }
    streamTail = {};
    paintedThread = signature;
    if (!incrementalPrepend)
    {
        copyIndex = 0;
        activityIndex = 0;
        turnAnchors.clear();
        rows.Clear();
    }
    show(L"Earlier", loaded && beforeSeq > 0);
    button(L"Earlier").IsEnabled(ready && !loadingHistory);
    show(L"Latest", !followTail);
    auto runs = task.GetNamedArray(L"runs"), reports = task.GetNamedArray(L"reports");
    auto user = [&](wstring msg, uint32_t number) {
        C::Border bubble;
        bubble.Background(control<C::Border>(L"ActiveBrush").Background());
        bubble.CornerRadius({16, 16, 5, 16});
        bubble.Padding({16, 10, 16, 10});
        bubble.HorizontalAlignment(X::HorizontalAlignment::Right);
        bubble.Margin({36, 0, 0, 0});
        bubble.MaxWidth(620);
        bubble.Child(prose(msg));
        C::StackPanel group, actions;
        group.Children().Append(bubble);
        actions.Orientation(C::Orientation::Horizontal);
        actions.HorizontalAlignment(X::HorizontalAlignment::Right);
        auto suffix = std::to_wstring(number);
        actions.Children().Append(copyTextAction(L"CopyMessage" + suffix, english ? L"Copy" : L"复制", msg));
        if (!task.GetNamedBoolean(L"archived") && !task.HasKey(L"cleanedAt") && !msg.empty())
        {
            auto edit = mini(L"EditMessage" + suffix, english ? L"Edit" : L"重新编辑");
            C::ToolTipService::SetToolTip(edit, box_value(hstring(english ? L"Edit as a new message" : L"放回输入框，作为新消息编辑")));
            edit.Click([this, id, msg](auto const &sender, auto &&) {
                editMessage(sender.template as<C::Button>(), id, msg);
            });
            actions.Children().Append(edit);
        }
        group.Children().Append(actions);
        rows.Append(group);
    };
    if (!runs.Size())
        user(get(task, L"goal"), 1);
    std::map<wstring, std::vector<JsonObject>> byRun;
    if (loaded)
        for (auto &[seq, e] : entries)
            byRun[get(e, L"runId")].push_back(e);
    bool pendingOlder = loaded && beforeSeq > 0;
    for (uint32_t i = 0; i < runs.Size(); i++)
    {
        auto run = runs.GetAt(i).GetObject();
        auto runId = get(run, L"id");
        if (onlyRuns && !onlyRuns->contains(runId))
            continue;
        // The task snapshot contains every run, while the event stream is paged.
        // Do not build XAML for turns whose events are still behind the history cursor.
        if (loaded && beforeSeq > 0 && !byRun.contains(runId))
            continue;
        blockPrefix = runId + L"/";
        runBlock = 0;
        bool latest = i + 1 == runs.Size(), repair = run.GetNamedBoolean(L"repair");
        if (!repair)
            user(get(run, L"message"), i + 1);
        if (plan && get(plan,L"runId") == runId) appendPreparation(stack(L"Turns"),task,plan);
        C::StackPanel turn;
        turnAnchors.emplace(runId, turn);
        X::Automation::AutomationProperties::SetAutomationId(turn, L"Turn" + std::to_wstring(i + 1));
        turn.Spacing(12);
        C::Grid head;
        head.ColumnSpacing(10);
        for (int c = 0; c < 3; c++)
        {
            C::ColumnDefinition col;
            col.Width({1, c == 1 ? X::GridUnitType::Star : X::GridUnitType::Auto});
            head.ColumnDefinitions().Append(col);
        }
        C::FontIcon icon;
        icon.Glyph(repair ? L"\uE90F" : L"\uE945");
        icon.FontSize(16);
        icon.Foreground(tone(L"BlueBrush"));
        C::Border avatar;
        if (repair)
            icon.Foreground(tone(L"WritingInk"));
        avatar.Background(repair ? control<C::Grid>(L"NoticePanel").Background()
                                 : control<C::Border>(L"ActiveBrush").Background());
        avatar.CornerRadius({10, 10, 10, 10});
        avatar.Width(30);
        avatar.Height(30);
        avatar.Child(icon);
        head.Children().Append(avatar);
        auto title = demo ? (english ? L"Demo agent"s : L"演示 Agent"s) : get(task, L"agent");
        auto route = run.GetNamedObject(L"route", task);
        if (!get(route, L"model").empty())
            title += L"  ·  " + get(route, L"model");
        if (repair)
            title += english ? L"  ·  Repair" : L"  ·  修复";
        if (latest && !task.HasKey(L"cleanedAt") && get(task, L"status") == L"needs_review")
            title += english ? L"  ·  Ready for review" : L"  ·  待验收";
        auto name = note(title, 15);
        name.VerticalAlignment(X::VerticalAlignment::Center);
        C::Grid::SetColumn(name, 1);
        head.Children().Append(name);
        auto when = note(localClock(get(run, L"at")), 12, true);
        when.VerticalAlignment(X::VerticalAlignment::Center);
        C::Grid::SetColumn(when, 2);
        head.Children().Append(when);
        turn.Children().Append(head);
        auto &events = byRun[runId];
        bool partial = pendingOlder;
        if (pendingOlder)
        {
            turn.Children().Append(
                note(english ? L"Earlier messages available above" : L"可在顶部加载更早的消息", 12, true));
            if (!events.empty())
                pendingOlder = false;
        }
        wstring body, reply;
        std::vector<JsonObject> activities;
        bool live = latest && busy(get(task, L"status")) && get(run,L"end").empty();
        bool incremental = live && loaded && !demo;
        auto flush = [&] {
            if (!body.empty())
            {
                if (!live) reply += body;
                appendText(turn, body);
            }
            if (!activities.empty())
                appendTools(turn, activities, live);
            body.clear();
            activities.clear();
        };
        size_t stable = events.size();
        if (incremental)
        {
            streamTail.layout = layoutKey;
            streamTail.run = runId;
            streamTail.count = entries.size();
            streamTail.seq = entries.empty() ? 0 : entries.rbegin()->first;
            if (!events.empty())
            {
                auto kind = get(events.back(), L"type");
                if (kind == L"run.output" || kind == L"run.activity")
                    while (stable && get(events[stable - 1], L"type") == kind) --stable;
            }
        }
        for (size_t j = 0; j < stable; ++j)
        {
            auto &e = events[j];
            auto type = get(e, L"type");
            if (type == L"run.output")
            {
                if (!activities.empty())
                    flush();
                body += get(e, L"text");
            }
            else if (type == L"run.activity")
            {
                if (!body.empty())
                    flush();
                activities.push_back(e);
            }
            else
            {
                flush();
                if (type != L"run.failed" || get(run, L"error").empty())
                    appendActivity(turn, e, task);
            }
        }
        flush();
        if (stable < events.size())
            extendTail(turn, get(events.back(), L"type"), (int64_t)events[stable].GetNamedNumber(L"seq"), streamTail.seq);
        if (!reply.empty() && !get(run, L"end").empty())
        {
            auto suffix = std::to_wstring(i + 1);
            auto action = partial
                ? mini(L"LoadReply" + suffix, english ? L"Load earlier text to copy" : L"加载更早内容后复制")
                : copyTextAction(L"CopyReply" + suffix, english ? L"Copy reply" : L"复制回复", std::move(reply));
            if (partial)
                action.Click([this, id](auto &&, auto &&) { if (sessionId() == id) earlier(); });
            action.HorizontalAlignment(X::HorizontalAlignment::Left);
            turn.Children().Append(action);
        }
        if (!loaded && latest && runs.Size() == 1)
            appendText(turn, messages(task));
        if (!get(run, L"error").empty())
        {
            auto issue = note(runIssue(get(run, L"error")), 14);
            issue.TextWrapping(X::TextWrapping::Wrap);
            issue.Foreground(tone(L"FailColor"));
            issue.IsTextSelectionEnabled(true);
            turn.Children().Append(issue);
            auto failedMessage = get(run, L"message");
            // Only retry a message written by the user, never an automatic repair.
            if (latest && get(run,L"error") != L"PREPARATION_FAILED" && !failedMessage.empty() && !get(task, L"provider").empty() &&
                get(task, L"status") == L"failed" &&
                !run.GetNamedBoolean(L"repair"))
            {
                C::Button reopen;
                reopen.Style(button(L"NewChannel").Style());
                reopen.HorizontalAlignment(X::HorizontalAlignment::Left);
                reopen.Content(box_value(hstring(english ? L"Choose another model and retry" :
                                                              L"换模型并保留输入")));
                X::Automation::AutomationProperties::SetName(
                    reopen, english ? L"Retry with another model in a new task" :
                                      L"换模型并在新任务重试");
                X::Automation::AutomationProperties::SetAutomationId(reopen, L"RetryWithModel");
                C::ToolTipService::SetToolTip(
                    reopen, box_value(hstring(english
                        ? L"Preserves the failed message. The original task and worktree stay unchanged."
                        : L"保留失败消息。原任务及其工作目录保持不变。")));
                reopen.Click([this, task, run](auto &&, auto &&) { reopenFailedWithModel(task, run); });
                turn.Children().Append(reopen);
            }
        }
        for (uint32_t reportIndex = 0; reportIndex < reports.Size(); ++reportIndex)
        {
            auto r = reports.GetAt(reportIndex).GetObject();
            if (get(r, L"runId") == runId)
                appendReport(turn, r,
                             latest && !task.HasKey(L"cleanedAt") &&
                                 get(r, L"id") == get(reports.GetAt(reports.Size() - 1).GetObject(), L"id"),
                             (int)reportIndex);
        }
        if (latest && !busy(get(task, L"status")) && get(task, L"status") != L"check_failed" &&
            get(task, L"status") != L"needs_review" &&
            !(get(task, L"status") == L"failed" && !get(run, L"error").empty()))
        {
            auto state = get(task, L"status");
            auto result = note(label(state), 13, true);
            result.Foreground(tone(state == L"accepted"                             ? L"PassColor"
                                   : state == L"check_failed" || state == L"failed" ? L"FailColor"
                                                                                    : L"BlueBrush"));
            turn.Children().Append(result);
        }
        rows.Append(turn);
    }
    if (incrementalPrepend)
        for (uint32_t i = prefix.Children().Size(); i > 0; --i)
        {
            auto turn = prefix.Children().GetAt(i - 1);
            prefix.Children().RemoveAt(i - 1);
            turnRows.InsertAt(0, turn);
        }
    if (!incrementalPrepend && plan && get(plan,L"runId").empty()) appendPreparation(stack(L"Turns"),task,plan);
    if (loaded && restoreThread)
        queue.TryEnqueue([this, id] {
            if (!restoreThread || sessionId() != id || threadId != id || page != L"Workspace") return;
            auto flow = control<C::ScrollViewer>(L"Flow");
            flow.UpdateLayout();
            restoreThread = false;
            if (!jumpRun.empty()) return;
            if (followTail) scrollEnd();
            else flow.ChangeView(nullptr, lastFlowOffset, nullptr, true);
        });
}
