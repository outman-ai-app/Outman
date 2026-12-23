// Keep expansion, selection and scroll position across unchanged snapshots.
wstring requestedFile, diffTask, diffText, diffPaint, diffSummary;
bool diffReady = false, diffTruncated = false, rawDiff = false, diffUnavailable = false;
void updateDiff()
{
    const bool active = selected && tab == L"Diff";
    auto list = stack(L"DiffFiles").Children();
    if (!active || diffTask != sessionId())
    {
        requestedFile.clear();
        diffTask = active ? sessionId() : L"";
        diffReady = rawDiff = diffTruncated = diffUnavailable = false;
        diffText.clear();
        diffPaint.clear();
        list.Clear();
        if (active)
        {
            text(L"Details", L"");
            control<C::ScrollViewer>(L"LogView").ChangeView(nullptr, 0., nullptr, true);
        }
    }
    show(L"DiffFiles", active && diffReady && !rawDiff && !diffText.empty());
    show(L"DiffMode", active && diffReady && !diffText.empty() && (diffPaint.empty() || list.Size()));
    if (!active)
        return;
    if (diffUnavailable)
    {
        text(L"Details", L"");
        text(L"PaneNote", english ? L"Could not read changes. Select Changes to retry."
                                  : L"读取变更失败，点击上方“变更”重试。");
        return;
    }
    if (!diffReady || diffText.empty())
    {
        text(L"Details", L"");
        text(L"PaneNote", !diffReady ? (english ? L"Reading changes…" : L"正在读取变更…")
                                     : (english ? L"No changes" : L"工作目录没有变更"));
        return;
    }
    auto key = std::to_wstring(english) + std::to_wstring((int)root.ActualTheme());
    if (diffPaint != key)
    {
        list.Clear();
        auto files = changes::parse(diffText);
        // A report may refer to an earlier snapshot. Fall back to the first preview if absent.
        size_t expanded = 0;
        if (!requestedFile.empty())
        {
            for (size_t i = 0; i < files.size() && i < 40; ++i)
                if (files[i].name == requestedFile)
                {
                    expanded = i;
                    break;
                }
            requestedFile.clear();
        }
        if (files.empty())
            rawDiff = true;
        show(L"DiffMode", !files.empty());
        int added = 0, removed = 0;
        size_t budget = 320, index = 0;
        for (auto const &file : files)
        {
            added += file.added;
            removed += file.removed;
            if (index >= 40)
                continue;
            C::Expander exp;
            exp.HorizontalAlignment(X::HorizontalAlignment::Stretch);
            exp.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
            X::Automation::AutomationProperties::SetAutomationId(exp, L"DiffFile" + std::to_wstring(index));
            C::StackPanel head;
            head.Spacing(4);
            auto title = note(file.name, 14);
            title.FontWeight(control<C::TextBlock>(L"Title").FontWeight());
            title.MaxWidth(210);
            title.HorizontalAlignment(X::HorizontalAlignment::Left);
            title.TextWrapping(X::TextWrapping::Wrap);
            C::ToolTipService::SetToolTip(title, box_value(hstring(file.name)));
            X::Automation::AutomationProperties::SetName(exp, file.name);
            head.Children().Append(title);
            C::StackPanel counts;
            counts.Orientation(C::Orientation::Horizontal);
            counts.Spacing(8);
            counts.VerticalAlignment(X::VerticalAlignment::Center);
            auto plus = note(L"+" + std::to_wstring(file.added), 12);
            auto minus = note(L"−" + std::to_wstring(file.removed), 12);
            plus.Foreground(tone(L"PassColor"));
            minus.Foreground(tone(L"FailColor"));
            counts.Children().Append(plus);
            counts.Children().Append(minus);
            head.Children().Append(counts);
            exp.Header(head);
            C::RichTextBlock body;
            body.IsTextSelectionEnabled(true);
            body.FontFamily(control<C::TextBlock>(L"Details").FontFamily());
            body.FontSize(12);
            body.LineHeight(21);
            auto append = [&](wstring value, hstring color) {
                X::Documents::Paragraph p;
                if (color != L"History" && !value.empty())
                {
                    p.Margin({34, 0, 0, 0});
                    p.TextIndent(-34);
                }
                X::Documents::Run run;
                run.Text(value);
                run.Foreground(tone(color));
                p.Inlines().Append(run);
                body.Blocks().Append(p);
            };
            size_t n = 0;
            for (auto const &line : file.lines)
            {
                if (!budget || n >= 80 || line.text.size() > 1600)
                    break;
                auto prefix =
                    line.sign == L'@' ? L""s : (line.number < 10 ? L" "s : L""s) + std::to_wstring(line.number) + L" " + line.sign + L" ";
                append(prefix + line.text, line.sign == L'+'   ? L"PassColor"
                                           : line.sign == L'-' ? L"FailColor"
                                           : line.sign == L'@' ? L"History"
                                                               : L"Title");
                --budget;
                ++n;
            }
            if (file.lines.empty())
                append(english ? L"Metadata only" : L"仅文件信息发生变化", L"History");
            if (n < file.lines.size())
                append(english ? L"See raw view for more." : L"切换到原文查看更多。", L"History");
            exp.Content(body);
            exp.IsExpanded(index == expanded);
            list.Append(exp);
            ++index;
        }
        diffSummary = files.empty()
                          ? L""
                          : std::to_wstring(files.size()) + (english ? L" files" : L" 个文件") + L"    +" +
                                std::to_wstring(added) + L"   −" + std::to_wstring(removed);
        if (files.size() > index)
            diffSummary += english ? L"\nFirst 40 files shown. Open raw view for more."
                                   : L"\n仅预览前 40 个文件，可切换到原文。";
        if (diffTruncated)
            diffSummary += english ? L"\nTruncated at source. Counts cover the visible portion."
                                   : L"\n服务端已截断，统计仅包含已返回的内容。";
        diffPaint = key;
        if (expanded)
            list.GetAt((uint32_t)expanded).as<C::Expander>().StartBringIntoView();
    }
    text(L"PaneNote", diffSummary);
    auto toggle = button(L"DiffMode");
    auto title = hstring(rawDiff ? (english ? L"Files" : L"按文件") : (english ? L"Raw" : L"原文"));
    toggle.Content(box_value(title));
    X::Automation::AutomationProperties::SetName(toggle, title);
    text(L"Details", rawDiff ? diffText : L"");
}
