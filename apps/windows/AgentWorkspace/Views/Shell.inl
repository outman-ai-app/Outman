// Generation IDs keep queued output from a retired process out of its replacement.
uint64_t nextShell = 0;
std::map<wstring, uint64_t> shellIds;
std::map<wstring, bool> shellChoice;
void startShell(wstring const &key, wstring const &cwd, bool powershell)
{
    auto shell = std::make_unique<Terminal>();
    auto id = ++nextShell;
    shell->start(
        cwd,
        [this, key, id, q = queue](terminalText::Log chunk) {
            q.TryEnqueue([this, key, id, chunk = std::move(chunk)] {
                if (!shellIds.contains(key) || shellIds.at(key) != id)
                    return;
                output[key].append(chunk);
                if (tab == L"Console" && sessionId() == key && !logUpdates.IsRunning())
                    logUpdates.Start();
            });
        },
        powershell);
    terminals[key] = std::move(shell);
    shellIds[key] = id;
    shellChoice[key] = powershell;
    output.erase(key);
    output[key].screenRows = 25;
    shellOffsets.erase(key);
    logTask.clear();
    followLog = true;
}
wstring paintedShellKey;
size_t paintedShellStyleHash{};
bool paintedShellDark{}, paintedShellHighContrast{}, paintedShellValid{};
void paintShell(wstring const &key)
{
    bool ps = shellChoice[key];
    auto label =
        ps ? (english ? L"Switch to cmd" : L"切换到 cmd") : (english ? L"Switch to PowerShell" : L"切换到 PowerShell");
    auto swap = button(L"SwitchShell");
    swap.Content(box_value(hstring(label)));
    X::Automation::AutomationProperties::SetName(swap, label);
    auto box = control<C::TextBox>(L"Line");
    auto hint = (ps ? L"PowerShell · "s : L"cmd · "s) + (english ? L"Enter command" : L"输入命令");
    box.PlaceholderText(hint);
    X::Automation::AutomationProperties::SetName(box, hint);
    auto const &log = output[key];
    auto shellState = terminals.find(key);
    if (shellState != terminals.end())
    {
        auto size = shellState->second->size;
        X::Automation::AutomationProperties::SetItemStatus(
            control<C::ScrollViewer>(L"LogView"), to_hstring(size.X) + L"x" + to_hstring(size.Y) +
                (log.alternateScreen ? L" · screen" : L" · log"));
    }
    if (log.clipped)
        text(L"PaneNote", english ? L"Showing the latest 64,000 characters." : L"仅保留最近的 64,000 个字符。");
    auto details = control<C::TextBlock>(L"Details");
    bool textChanged = std::wstring_view(details.Text()) != log.text;
    if (textChanged)
        details.Text(log.text);
    HIGHCONTRASTW contrast{sizeof(HIGHCONTRASTW)};
    bool highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                        (contrast.dwFlags & HCF_HIGHCONTRASTON);
    bool dark = root.ActualTheme() == X::ElementTheme::Dark;
    size_t styleHash = 1469598103934665603ull;
    auto mix = [&](size_t value) { styleHash = (styleHash ^ value) * 1099511628211ull; };
    for (auto const &range : log.ranges)
    {
        mix(range.start);
        mix(range.end);
        mix((size_t)range.style.foreground + 1);
        mix((size_t)range.style.background + 1);
        mix(range.style.bold);
        mix(range.style.inverse);
    }
    bool repaint = !paintedShellValid || textChanged || paintedShellKey != key || paintedShellStyleHash != styleHash ||
                   paintedShellDark != dark || paintedShellHighContrast != highContrast;
    if (!repaint)
        return;
    auto colors = details.TextHighlighters();
    colors.Clear();
    paintedShellKey = key;
    paintedShellStyleHash = styleHash;
    paintedShellDark = dark;
    paintedShellHighContrast = highContrast;
    paintedShellValid = true;
    if (highContrast)
        return;
    auto brush = [](int rgb) {
        return X::Media::SolidColorBrush(Windows::UI::Color{255, (BYTE)(rgb >> 16), (BYTE)(rgb >> 8), (BYTE)rgb});
    };
    std::map<std::pair<int, int>, X::Documents::TextHighlighter> styles;
    for (auto const &r : log.ranges)
    {
        auto fg = r.style.foreground, bg = r.style.background;
        if (r.style.inverse)
        {
            if (fg < 0) fg = dark ? 7 : 0;
            if (bg < 0) bg = dark ? 0 : 7;
            std::swap(fg, bg);
        }
        if (r.style.bold && fg >= 0 && fg < 8) fg += 8;
        auto pair = std::make_pair(fg, bg);
        if (!styles.contains(pair))
        {
            X::Documents::TextHighlighter highlighter;
            if (bg >= 0)
            {
                int rgb = terminalText::rgb(bg, dark);
                highlighter.Background(brush(rgb));
                if (fg < 0)
                    highlighter.Foreground(
                        brush((rgb >> 16) * 299 + ((rgb >> 8) & 255) * 587 + (rgb & 255) * 114 > 145000 ? 0x101010
                                                                                                        : 0xffffff));
            }
            else
                highlighter.Background(X::Media::SolidColorBrush(Windows::UI::Color{}));
            if (fg >= 0)
                highlighter.Foreground(brush(terminalText::rgb(fg, dark)));
            styles.emplace(pair, highlighter);
        }
        styles.at(pair).Ranges().Append({(int)r.start, (int)(r.end - r.start)});
    }
    for (auto const &[pair, highlight] : styles)
        colors.Append(highlight);
}
winrt::fire_and_forget switchShell()
{
    auto key = sessionId();
    if (dialogOpen || !ready || !shellIds.contains(key))
        co_return;
    auto id = shellIds.at(key);
    dialogOpen = true;
    try
    {
        auto dialog = prompt(shellChoice[key] ? (english ? L"Switch to cmd?" : L"切换到 cmd？")
                                              : (english ? L"Switch to PowerShell?" : L"切换到 PowerShell？"),
                             L"\uE756", english ? L"Switch" : L"切换", true);
        dialog.Content(note(english ? L"This ends the current terminal and its child processes. The log will be "
                                      L"cleared. Unsent input is kept."
                                    : L"将结束当前任务的终端及其子进程，清空终端输出。未发送的输入会保留。",
                            14));
        auto result = co_await dialog.ShowAsync();
        if (result == C::ContentDialogResult::Primary && ready && sessionId() == key && tab == L"Console" &&
            shellIds.contains(key) && shellIds.at(key) == id)
            action(L"SwitchShell");
    }
    catch (...)
    {
        text(L"Status", english ? L"Could not switch terminal" : L"无法切换终端");
    }
    dialogOpen = false;
}
bool safeShellInput(std::wstring_view value)
{
    if (terminalText::validInput(value))
        return true;
    text(L"Status",
         english ? L"Control characters are not allowed in terminal input." : L"终端输入含控制字符，请移除后重试。");
    return false;
}
winrt::fire_and_forget pasteShell()
{
    auto key = sessionId();
    if (dialogOpen || !shellIds.contains(key))
        co_return;
    auto id = shellIds.at(key);
    auto box = control<C::TextBox>(L"Line");
    auto original = box.Text();
    auto start = box.SelectionStart(), length = box.SelectionLength();
    bool showingPreview = false;
    auto valid = [&] {
        return page == L"Workspace" && pane && tab == L"Console" && sessionId() == key && shellIds.contains(key) &&
               shellIds.at(key) == id && box.Text() == original;
    };
    try
    {
        auto data = Windows::ApplicationModel::DataTransfer::Clipboard::GetContent();
        auto value = co_await data.GetTextAsync();
        if (!valid() || dialogOpen || value.empty() || box.FocusState() == X::FocusState::Unfocused ||
            box.SelectionStart() != start || box.SelectionLength() != length || !safeShellInput(value))
            co_return;
        auto input = terminalText::lines(value);
        if (input.find(L'\r') != wstring::npos)
        {
            auto dialog = prompt(english ? L"Paste multiple lines?" : L"粘贴多行命令？", L"\uE77F",
                                 english ? L"Paste" : L"仅粘贴", true);
            C::ScrollViewer preview;
            preview.MaxHeight(240);
            preview.Content(note(input, 14));
            dialog.Content(preview);
            showingPreview = dialogOpen = true;
            auto result = co_await dialog.ShowAsync();
            showingPreview = dialogOpen = false;
            if (result != C::ContentDialogResult::Primary || !valid())
                co_return;
        }
        if (output[key].alternateScreen && output[key].bracketedPaste)
        {
            terminals.at(key)->send("\x1b[200~" + to_string(hstring(input)) + "\x1b[201~");
            box.Text(L"");
            co_return;
        }
        box.Focus(X::FocusState::Programmatic);
        box.Select(start, length);
        box.SelectedText(input);
        box.Select(start + (int)input.size(), 0);
    }
    catch (...)
    {
        if (showingPreview)
            dialogOpen = false;
        text(L"Status", english ? L"Could not paste text" : L"无法粘贴文本");
    }
}
