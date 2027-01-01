// Only the active task owns a parsed diff. Preserve reading state when revisiting
// its checks or terminal, never carry file names or offsets into another task.
wstring requestedFile, diffTask, diffText, diffPaint, diffSummary, diffSnapshot, reportSnapshot;
bool diffReady = false, diffTruncated = false, rawDiff = false, diffUnavailable = false;
bool diffFetching = false, diffChanged = false, diffTooLarge = false, locateDiff = false;
int diffLimit = 128000;
static constexpr int maxDiffLimit = 2048000;
size_t diffFileCount = 40;
std::vector<changes::File> diffFiles;
std::set<wstring> expandedDiff;
std::map<wstring, size_t> shownLines;
double fileOffset = 0, rawOffset = 0;
uint64_t diffGeneration = 0;
bool diffOpen = false, diffPositioning = false;

void openDiffFile(wstring const &id, wstring const &path, wstring const &snapshot)
{
    if (!ready || !selected || sessionId() != id || historyOnly() || isChat()) return;
    action(L"Diff");
    if (tab != L"Diff" || sessionId() != id) return;
    requestedFile = path;
    reportSnapshot = snapshot;
    locateDiff = !path.empty();
    rawDiff = false;
    diffPaint.clear();
    // Wait for the fresh snapshot requested by action(), including when the
    // pane was already open on a different file.
    diffReady = false;
    updateDiff();
}
void attachReportFiles(C::Expander const &exp, JsonObject const &report, wstring prefix)
{
    auto files = report.GetNamedArray(L"files");
    exp.Expanding([this, files, prefix, id = sessionId(), snapshot = get(report, L"snapshotId")](auto const &sender, auto &&) {
        auto owner = sender.template as<C::Expander>();
        if (owner.Content()) return;
        C::StackPanel list;
        list.Spacing(3);
        int i = 0;
        for (auto f : files)
        {
            wstring entry(f.GetString());
            auto path = changes::reportPath(entry);
            auto label = entry.starts_with(L"? ") ? L"+  " + path : entry;
            if (historyOnly())
            {
                list.Children().Append(prose(label, true));
                continue;
            }
            auto hint = (english ? L"View current changes for "s : L"查看当前变更 · "s) + path;
            auto file = mini(prefix + L"_" + std::to_wstring(i++), hint);
            auto title = note(label, 13);
            title.Foreground(tone(L"BlueBrush"));
            file.Content(title);
            file.HorizontalAlignment(X::HorizontalAlignment::Stretch);
            file.HorizontalContentAlignment(X::HorizontalAlignment::Left);
            file.Padding({4, 5, 4, 5});
            C::ToolTipService::SetToolTip(file, box_value(hstring(hint)));
            file.Click([this, id, snapshot, path](auto &&, auto &&) { openDiffFile(id, path, snapshot); });
            list.Children().Append(file);
        }
        owner.Content(list);
    });
}
wstring diffKind(changes::File const &file)
{
    using K = changes::Kind;
    switch (file.kind)
    {
        case K::Added: return english ? L"Added" : L"新增";
        case K::Deleted: return english ? L"Deleted" : L"删除";
        case K::Renamed: return english ? L"Renamed" : L"重命名";
        case K::Untracked: return english ? L"New · Untracked" : L"新增 · 未跟踪";
        default: return english ? L"Modified" : L"修改";
    }
}
void appendDiffLines(C::StackPanel const &panel, size_t index, size_t from, size_t count)
{
    auto const &file = diffFiles[index];
    auto children = panel.Children();
    if (from && children.Size() && children.GetAt(children.Size()-1).try_as<C::Button>())
        children.RemoveAtEnd();
    if (file.binary || file.lines.empty())
    {
        children.Append(note(file.binary ? (english ? L"Binary file" : L"二进制文件")
            : (english ? L"Metadata only" : L"仅文件信息发生变化"), 13, true));
        return;
    }
    auto end = std::min(file.lines.size(), from + count);
    C::RichTextBlock body;
    body.IsTextSelectionEnabled(true);
    body.FontFamily(control<C::TextBlock>(L"Details").FontFamily());
    body.FontSize(12);
    body.LineHeight(21);
    auto suffix = std::to_wstring(index);
    X::Automation::AutomationProperties::SetAutomationId(body, L"DiffLines" + suffix + L"_" + std::to_wstring(from));
    size_t digits = 2;
    for (auto const &line : file.lines)
    {
        auto n = std::max(line.number, line.oldNumber);
        if (n) digits = std::max(digits, std::to_wstring(n).size());
    }
    auto number = [digits](uint64_t n) {
        auto s = n ? std::to_wstring(n) : L""s;
        return wstring(digits - s.size(), L' ') + s;
    };
    for (auto j = from; j < end; ++j)
    {
        auto const &line = file.lines[j];
        X::Documents::Paragraph p;
        auto write = [&](wstring const &value, hstring color) {
            X::Documents::Run run;
            run.Text(value);
            run.Foreground(tone(color));
            p.Inlines().Append(run);
        };
        if (line.sign == L'@')
        {
            p.Margin({0, 5, 0, 4});
            write(line.text, L"BlueBrush");
        }
        else
        {
            auto prefix = number(line.oldNumber) + L" " + number(line.sign == L'-' ? 0 : line.number) + L" ";
            auto indent = (prefix.size() + 2) * 7.2;
            p.Margin({indent, 0, 0, 0});
            p.TextIndent(-indent);
            write(prefix, L"History");
            auto value = line.text;
            if (value.size() > 1600)
            {
                size_t cut = 1600;
                if (value[cut-1] >= 0xd800 && value[cut-1] <= 0xdbff) --cut;
                value.resize(cut);
                value += english ? L"… [Long line · see Raw]" : L"… [长行已折叠，原文可查看]";
            }
            write(wstring(1, line.sign) + L" " + value, line.sign == L'+' ? L"PassColor"
                : line.sign == L'-' ? L"FailColor" : L"Title");
        }
        body.Blocks().Append(p);
    }
    children.Append(body);
    shownLines[file.name] = end;
    if (end < file.lines.size())
    {
        auto next = std::min<size_t>(80, file.lines.size() - end);
        auto label = (english ? L"Show "s : L"再显示 "s) + std::to_wstring(next) +
                     (english ? L" more lines" : L" 行") + L"  ·  " + std::to_wstring(end) + L"/" + std::to_wstring(file.lines.size());
        auto more = mini(L"DiffMore" + suffix, label);
        more.Click([this, index, end, next, generation = diffGeneration](auto const &sender, auto &&) {
            if (generation != diffGeneration || tab != L"Diff" || index >= diffFiles.size()) return;
            auto parent = sender.template as<C::Button>().Parent().template try_as<C::StackPanel>();
            if (parent && shownLines[diffFiles[index].name] == end)
                appendDiffLines(parent, index, end, next);
        });
        children.Append(more);
    }
}
void populateDiff(C::Expander const &exp, size_t index)
{
    if (exp.Content()) return;
    C::StackPanel panel;
    panel.Spacing(5);
    auto const &file = diffFiles[index];
    if (!file.previousName.empty())
        panel.Children().Append(note((english ? L"From "s : L"原路径 · "s) + file.previousName, 12, true));
    appendDiffLines(panel, index, 0, std::max<size_t>(80, shownLines[file.name]));
    exp.Content(panel);
}
void addDiffFiles()
{
    auto list = stack(L"DiffFiles").Children();
    while (list.Size() < std::min(diffFileCount, diffFiles.size()))
    {
        auto index = list.Size();
        auto const &file = diffFiles[index];
        C::Expander exp;
        exp.HorizontalAlignment(X::HorizontalAlignment::Stretch);
        exp.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
        X::Automation::AutomationProperties::SetAutomationId(exp, L"DiffFile" + std::to_wstring(index));
        X::Automation::AutomationProperties::SetName(exp, file.name);
        C::StackPanel head;
        head.Spacing(4);
        head.MaxWidth(210);
        auto title = note(file.name, 14);
        title.FontWeight(control<C::TextBlock>(L"Title").FontWeight());
        C::ToolTipService::SetToolTip(title, box_value(hstring(file.name)));
        head.Children().Append(title);
        C::StackPanel counts;
        counts.Orientation(C::Orientation::Horizontal);
        counts.Spacing(8);
        counts.Children().Append(note(diffKind(file), 12, true));
        if (file.binary)
            counts.Children().Append(note(english ? L"Binary" : L"二进制", 12, true));
        else
        {
            auto plus = note(L"+" + std::to_wstring(file.added), 12);
            auto minus = note(L"−" + std::to_wstring(file.removed), 12);
            plus.Foreground(tone(L"PassColor"));
            minus.Foreground(tone(L"FailColor"));
            counts.Children().Append(plus);
            counts.Children().Append(minus);
        }
        head.Children().Append(counts);
        exp.Header(head);
        exp.Expanding([this, index, generation = diffGeneration](auto const &sender, auto &&) {
            if (generation != diffGeneration || index >= diffFiles.size()) return;
            expandedDiff.insert(diffFiles[index].name);
            populateDiff(sender.template as<C::Expander>(), index);
        });
        exp.Collapsed([this, index, generation = diffGeneration](auto &&, auto &&) {
            if (generation == diffGeneration && index < diffFiles.size()) expandedDiff.erase(diffFiles[index].name);
        });
        list.Append(exp);
        if (expandedDiff.contains(file.name))
        {
            populateDiff(exp, index);
            exp.IsExpanded(true);
        }
    }
    show(L"DiffNextFiles", !rawDiff && list.Size() < diffFiles.size());
    button(L"DiffNextFiles").Content(box_value(hstring(english ? L"Show more files" : L"显示更多文件")));
}
void positionDiff(int target = -1)
{
    diffPositioning = true;
    queue.TryEnqueue([this, generation = diffGeneration, target] {
        if (generation != diffGeneration) return;
        diffPositioning = false;
        if (!diffOpen || tab != L"Diff" || sessionId() != diffTask) return;
        auto view = control<C::ScrollViewer>(L"LogView");
        view.UpdateLayout();
        auto list = stack(L"DiffFiles").Children();
        auto y = rawDiff ? rawOffset : fileOffset;
        if (!rawDiff && target >= 0 && (uint32_t)target < list.Size())
        {
            auto panel = list.GetAt(target).as<C::Expander>();
            y = view.VerticalOffset() + panel.TransformToVisual(view).TransformPoint({0, 0}).Y - 8.;
        }
        view.ChangeView(nullptr, std::clamp(y, 0., view.ScrollableHeight()), nullptr, true);
    });
}
void toggleDiffMode()
{
    if (!diffOpen || !diffReady) return;
    (rawDiff ? rawOffset : fileOffset) = control<C::ScrollViewer>(L"LogView").VerticalOffset();
    rawDiff = !rawDiff;
    updateDiff();
    positionDiff();
}
void moreDiff(bool fetch)
{
    if (!diffOpen || !diffReady || !ready || sessionId() != diffTask) return;
    if (!fetch)
    {
        diffFileCount += 40;
        addDiffFiles();
        return;
    }
    if (diffFetching || !diffTruncated || diffLimit >= maxDiffLimit) return;
    diffLimit = std::min(maxDiffLimit, diffLimit * 2);
    diffFetching = true;
    updateDiff();
    refresh();
}
void updateDiff()
{
    const bool active = selected && tab == L"Diff" && !historyOnly() && !isChat();
    auto list = stack(L"DiffFiles").Children();
    bool same = diffTask == sessionId();
    if (!same || (!active && diffOpen))
    {
        ++diffGeneration;
        diffPositioning = false;
        diffTask = selected ? sessionId() : L"";
        diffOpen = diffReady = diffTruncated = diffUnavailable = diffChanged = diffFetching = diffTooLarge = false;
        requestedFile.clear();
        reportSnapshot.clear();
        diffSnapshot.clear();
        diffLimit = 128000;
        diffText.clear();
        diffPaint.clear();
        diffFiles.clear();
        locateDiff = false;
        list.Clear();
        if (!same)
        {
            expandedDiff.clear();
            shownLines.clear();
            diffFileCount = 40;
            fileOffset = rawOffset = 0;
            rawDiff = false;
        }
    }
    diffOpen = active;
    bool content = active && diffReady && !diffText.empty();
    show(L"DiffFetch", content && diffTruncated && diffLimit < maxDiffLimit);
    show(L"DiffNextFiles", false);
    show(L"DiffFiles", content && !rawDiff);
    show(L"DiffMode", content);
    if (!active) return;
    if (!content)
    {
        text(L"Details", L"");
        text(L"PaneNote", diffTooLarge ? (english ? L"Changes exceed the Git preview limit." : L"变更过大，超过 Git 预览限制。")
            : diffUnavailable ? (english ? L"Could not read changes. Select Changes to retry." : L"读取变更失败，点击上方“变更”重试。")
            : !diffReady ? (english ? L"Reading changes…" : L"正在读取变更…")
            : !requestedFile.empty() ? (english ? L"No current changes for this file." : L"该文件当前没有可显示的变更。")
            : (english ? L"No changes" : L"工作目录没有变更"));
        return;
    }
    auto paintKey = std::to_wstring(english) + std::to_wstring((int)root.ActualTheme());
    if (diffPaint != paintKey)
    {
        ++diffGeneration;
        list.Clear();
        diffFiles = changes::parse(diffText);
        int target = -1, added = 0, removed = 0;
        for (size_t i = 0; i < diffFiles.size(); ++i)
        {
            auto const &file = diffFiles[i];
            if (file.name == requestedFile) target = (int)i;
            added += file.added;
            removed += file.removed;
        }
        if (diffFiles.empty()) rawDiff = true;
        if (target < 0 && !requestedFile.empty()) locateDiff = true;
        if (target >= 0 && locateDiff)
        {
            diffFileCount = std::max(diffFileCount, (size_t)target + 1);
            expandedDiff.insert(requestedFile);
            locateDiff = false;
        }
        else if (locateDiff)
        {
            fileOffset = 0;
            expandedDiff.clear();
        }
        else
        {
            target = -1;
            if (requestedFile.empty() && !diffFiles.empty() && shownLines.empty() && expandedDiff.empty())
                expandedDiff.insert(diffFiles.front().name);
        }
        addDiffFiles();
        diffSummary = std::to_wstring(diffFiles.size()) + (english ? L" files" : L" 个文件") +
                      L"    +" + std::to_wstring(added) + L"   −" + std::to_wstring(removed);
        if (diffChanged || (!reportSnapshot.empty() && reportSnapshot != diffSnapshot))
            diffSummary += english ? L"\nWorkspace changed. Showing current changes." : L"\n工作目录已变化，以下为当前变更。";
        if (locateDiff)
            diffSummary += (english ? L"\nFile not in this preview: "s : L"\n本次预览中未找到文件 · "s) + requestedFile;
        else if (!requestedFile.empty())
            diffSummary += (english ? L"\nLocated · "s : L"\n已定位 · "s) + requestedFile;
        if (diffTruncated)
            diffSummary += diffLimit >= maxDiffLimit
                ? (english ? L"\nPreview limit reached. Counts are partial." : L"\n已达预览上限，统计仅包含已加载的内容。")
                : (english ? L"\nPartial preview. Counts cover loaded lines only." : L"\n仅统计已加载的内容，可继续读取。");
        diffPaint = paintKey;
        positionDiff(target);
    }
    show(L"DiffMode", !diffFiles.empty());
    show(L"DiffFiles", !rawDiff);
    show(L"DiffNextFiles", !rawDiff && list.Size() < diffFiles.size());
    auto fetch = button(L"DiffFetch");
    fetch.IsEnabled(ready && !diffFetching);
    fetch.Content(box_value(hstring(diffFetching ? (english ? L"Loading…" : L"正在加载…")
                                                : (english ? L"Load more changes" : L"加载更多变更"))));
    text(L"PaneNote", diffSummary);
    auto toggle = button(L"DiffMode");
    auto title = hstring(rawDiff ? (english ? L"Files" : L"按文件") : (english ? L"Raw" : L"原文"));
    toggle.Content(box_value(title));
    X::Automation::AutomationProperties::SetName(toggle, title);
    auto details = control<C::TextBlock>(L"Details");
    if (rawDiff && details.Text() != diffText) details.Text(diffText);
    if (!rawDiff && !details.Text().empty()) details.Text(L"");
}
