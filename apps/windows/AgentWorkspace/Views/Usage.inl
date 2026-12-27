// Local, opt-in log coverage. No provider query is issued from this view.
bool includeUsageLogs = false, forceUsageScan = false;
int usageLayout = -1, customFirst = 0, customLast = 0;
bool usageExpanded = false, usageLoading = false, usageMore = false, usageExporting = false, usageEnglish = false;
int usageCount = 0;
uint64_t usageRequest = 0;
wstring usageQuery;
std::map<wstring, wstring> logProjects;
JsonObject logInfo;
wstring quotaSnapshot, quotaChecked;
winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer usagePoll{nullptr}, usageTimer{nullptr};
wstring usageUpdated;
bool usageBusy = false;
void usageSyncStatus()
{
    auto b = button(L"RefreshUsage");
    b.IsEnabled(ready && !usageBusy);
    auto hint = english ? L"Refresh usage · Automatically refreshes every minute" : L"刷新用量 · 每分钟自动刷新";
    X::Automation::AutomationProperties::SetName(b, english ? L"Refresh usage" : L"刷新用量");
    C::ToolTipService::SetToolTip(b, box_value(hstring(hint)));
    text(L"UsageUpdated", usageBusy              ? (english ? L"Updating…"s : L"刷新中…"s)
                          : usageUpdated.empty() ? L""s
                                                 : (english ? L"Updated "s : L"更新于 "s) + usageUpdated);
}
void refreshUsage()
{
    if (!ready || page != L"Usage" || usageBusy)
        return;
    forceUsageScan = includeUsageLogs;
    refresh();
}
void acceptUsageSummary(JsonObject const &data)
{
    logInfo = data.GetNamedObject(L"logs", JsonObject());
    usageBusy = logInfo.GetNamedBoolean(L"scanning", false);
    if (usageBusy)
    {
        usagePoll.Start();
        return;
    }
    usageBuckets = data.GetNamedArray(L"buckets");
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t when[16]{};
    swprintf_s(when, L"%02u:%02u:%02u", now.wHour, now.wMinute, now.wSecond);
    usageUpdated = when;
}
void connectUsage()
{
    auto sync = button(L"RefreshUsage");
    X::Automation::AutomationProperties::SetAutomationId(sync, L"RefreshUsage");
    X::Automation::AutomationProperties::SetAutomationId(control<C::TextBlock>(L"UsageUpdated"), L"UsageUpdated");
    sync.Click([this](auto &&, auto &&) { refreshUsage(); });
    usageTimer = queue.CreateTimer();
    usageTimer.Interval(std::chrono::minutes(1));
    usageTimer.Tick([this](auto &&, auto &&) { refreshUsage(); });
    auto details = button(L"UsageDetails");
    X::Automation::AutomationProperties::SetAutomationId(details, L"UsageDetails");
    details.Click([this](auto &&, auto &&) {
        if (usageExpanded)
            closeUsageDetails();
        else
            usageExpanded = true;
        drawUsage();
    });
    usagePoll = queue.CreateTimer();
    usagePoll.Interval(std::chrono::seconds(1));
    usagePoll.IsRepeating(false);
    usagePoll.Tick([this](auto &&, auto &&) {
        if (page == L"Usage" && includeUsageLogs)
            scheduleRefresh();
    });
    button(L"UsageSource").Click([this](auto &&, auto &&) {
        C::Flyout menu;
        C::StackPanel items;
        menu.FlyoutPresenterStyle(root.Resources().Lookup(box_value(L"UsageSourcePresenter")).as<X::Style>());
        menu.Placement(C::Primitives::FlyoutPlacementMode::Bottom);
        items.Width(270);
        items.Spacing(4);
        for (bool logs : {true, false})
        {
            auto title =
                logs ? (english ? L"Logs + Outman"s : L"日志 + Outman"s) : (english ? L"Outman only"s : L"仅 Outman"s);
            auto option =
                tile(logs ? L"IncludeLogs" : L"OutmanOnly", title,
                     logs ? (english ? L"Include Codex and Claude Code logs" : L"合并本机 Codex 和 Claude Code 日志")
                          : (english ? L"Only activity recorded by Outman" : L"只统计 Outman 本机记录"),
                     [this, logs, weak = make_weak(menu)] {
                         if (auto f = weak.get())
                             f.Hide();
                         if (!ready || page != L"Usage" || demo)
                             return;
                         includeUsageLogs = logs;
                         forceUsageScan = logs;
                         closeUsageDetails();
                         usageFilters.clear();
                         usageUpdated.clear();
                         logInfo = JsonObject();
                         usageBuckets = JsonArray();
                         savePreferences();
                         drawUsage();
                         refresh();
                     });
            option.Padding({12, 9, 12, 9});
            option.BorderThickness({0, 0, 0, 0});
            option.Background(button(L"UsageSource").Background());
            if (includeUsageLogs == logs)
            {
                C::Grid row;
                auto content = option.Content().as<C::StackPanel>();
                option.Content(nullptr);
                row.Children().Append(content);
                C::FontIcon check;
                check.Glyph(L"\uE73E");
                check.FontSize(14);
                check.HorizontalAlignment(X::HorizontalAlignment::Right);
                check.VerticalAlignment(X::VerticalAlignment::Top);
                check.Margin({0, 4, 0, 0});
                row.Children().Append(check);
                option.Content(row);
                X::Automation::AutomationProperties::SetName(option, title + (english ? L" · Selected" : L" · 已选择"));
            }
            items.Children().Append(option);
        }
        menu.Content(items);
        menu.ShowAt(button(L"UsageSource"));
    });
}
winrt::fire_and_forget selectUsageDates()
{
    if (dialogOpen)
        co_return;
    dialogOpen = true;
    try
    {
        auto dialog = prompt(english ? L"Date range" : L"选择日期范围", L"\uE787", english ? L"Apply" : L"应用");
        C::StackPanel body;
        body.Spacing(8);
        C::CalendarDatePicker first, last;
        auto now = winrt::clock::now();
        auto readDay = [](auto value) {
            FILETIME ft = winrt::clock::to_file_time(value);
            SYSTEMTIME utc{}, local{};
            FileTimeToSystemTime(&ft, &utc);
            SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local);
            return (int)localDay(local);
        };
        first.Header(box_value(hstring(english ? L"From" : L"开始日期")));
        last.Header(box_value(hstring(english ? L"Through" : L"结束日期")));
        for (auto picker : {first, last})
        {
            picker.HorizontalAlignment(X::HorizontalAlignment::Stretch);
            picker.MaxDate(now);
            picker.Date(now);
            body.Children().Append(picker);
        }
        X::Automation::AutomationProperties::SetAutomationId(first, L"UsageFrom");
        X::Automation::AutomationProperties::SetAutomationId(last, L"UsageTo");
        auto update = [view = make_weak(dialog), a = make_weak(first), b = make_weak(last), readDay](auto &&, auto &&) {
            auto d = view.get();
            auto f = a.get(), l = b.get();
            if (d && f && l)
                d.IsPrimaryButtonEnabled(f.Date() && l.Date() &&
                                         readDay(f.Date().Value()) <= readDay(l.Date().Value()));
        };
        first.DateChanged(update);
        last.DateChanged(update);
        dialog.Content(body);
        if (co_await dialog.ShowAsync() == C::ContentDialogResult::Primary && first.Date() && last.Date())
        {
            customFirst = readDay(first.Date().Value());
            customLast = readDay(last.Date().Value());
            if (customFirst <= customLast)
            {
                period = L"Custom";
                drawUsage();
            }
        }
    }
    catch (...)
    {
        actionError(L"OPERATION_FAILED");
    }
    dialogOpen = false;
}
using Meter = usageView::Dashboard;
wstring compactUsage(long long n)
{
    return usageView::compact(n, english);
}
wstring percent(long long part, long long total)
{
    if (!total)
        return L"—";
    auto rounded = std::llround(100. * part / total);
    return part && !rounded ? L"<1%" : std::to_wstring(rounded) + L"%";
}
X::Media::Brush chartInk(int i)
{
    static constexpr unsigned colors[] = {0x3079d8, 0x8662cf, 0x18a77b, 0xef6b30, 0xc58b18, 0x37a1ba, 0xcb5e8a};
    if (i < 0)
        return tone(L"History");
    HIGHCONTRASTW hc{sizeof(hc)};
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON))
        return tone(L"Title");
    auto rgb = colors[i % 7];
    return X::Media::SolidColorBrush(Windows::UI::Color{255, (BYTE)(rgb >> 16), (BYTE)(rgb >> 8), (BYTE)rgb});
}
C::Grid plot(hstring id, int n)
{
    auto grid = control<C::Grid>(id);
    grid.Children().Clear();
    grid.ColumnDefinitions().Clear();
    for (int i = 0; i < n; i++)
        grid.ColumnDefinitions().Append(C::ColumnDefinition());
    return grid;
}
void chartHint(X::FrameworkElement const &item, wstring value)
{
    X::Automation::AutomationProperties::SetName(item, value);
    C::ToolTipService::SetToolTip(item, box_value(hstring(value)));
}
void smallBars(hstring id, std::vector<long long> const &numbers, int current, int color, double height)
{
    auto grid = plot(id, (int)numbers.size());
    auto peak = *std::max_element(numbers.begin(), numbers.end());
    for (int i = 0; i < (int)numbers.size(); i++)
    {
        C::Border bar;
        bar.Height(peak && numbers[i] ? std::max(3., height * numbers[i] / peak) : 2.);
        bar.VerticalAlignment(X::VerticalAlignment::Bottom);
        bar.CornerRadius({2, 2, 1, 1});
        bar.Background(chartInk(i == current ? color : color == 3 ? 3 : -1));
        bar.Opacity(!numbers[i] ? .12 : i == current ? 1. : color == 3 ? .52 : .26);
        C::Grid::SetColumn(bar, i);
        if (color == 3)
            chartHint(bar, std::to_wstring(i) + L":00   " + std::to_wstring(numbers[i]) + L" tokens");
        grid.Children().Append(bar);
    }
}
void usageAxis(hstring id, Meter const &d, bool hours)
{
    int count = hours ? 24 : std::min(30, d.days());
    int labels = std::min(count, id == L"HourAxis" ? 4 : usageLayout == 0 ? 4 : hours ? 8 : 6);
    auto axis = plot(id, labels);
    for (int i = 0; i < labels; i++)
    {
        int tick = i * count / labels;
        auto t = note(hours ? std::to_wstring(tick) + (english ? L"h" : L"时")
                            : dateLabel(d.start + (tick * d.days() + count - 1) / count),
                      11, true);
        C::Grid::SetColumn(t, i);
        axis.Children().Append(t);
    }
}
void drawTimeline(Meter const &d)
{
    auto values = d.bins();
    int count = (int)values.size();
    auto bars = plot(L"Bars", count);
    auto peak = std::max_element(values.begin(), values.end());
    long long maxValue = *peak;
    if (d.hourly())
        maxValue = std::max(maxValue, *std::max_element(d.history.begin(), d.history.end()) / 30);
    auto scale = std::max(1LL, maxValue);
    text(L"AxisMax", maxValue ? compactUsage(maxValue) : L"");
    text(L"AxisMid", maxValue >= 2 ? compactUsage(maxValue / 2) : L"");
    auto bucket = [&](int i) {
        return d.hourly() ? std::to_wstring(i) + L":00" : dateLabel(d.start + (i * d.days() + count - 1) / count);
    };
    for (int i = 0; i < count; i++)
    {
        C::Grid cell;
        cell.Background(X::Media::SolidColorBrush(Windows::UI::Color{}));
        C::Grid::SetColumn(cell, i);
        C::Border bar;
        bar.VerticalAlignment(X::VerticalAlignment::Bottom);
        bar.MaxWidth(44);
        bar.Margin({usageLayout == 0 ? 1. : 3., 0, usageLayout == 0 ? 1. : 3., 0});
        bar.Height(values[i] ? std::max(2., 149. * values[i] / scale) : 0.);
        bar.Background(chartInk(0));
        bar.CornerRadius({3, 3, 0, 0});
        cell.Children().Append(bar);
        auto info = bucket(i);
        if (!d.hourly() && d.days() > count)
            info += L" – " + dateLabel(d.start + ((i + 1) * d.days() + count - 1) / count - 1);
        info += L"    " + std::to_wstring(values[i]) + L" tokens";
        if (d.hourly())
        {
            auto average = d.history[i] / 30;
            C::Border line;
            line.Height(2);
            line.CornerRadius({1, 1, 1, 1});
            line.Background(tone(L"Title"));
            line.Opacity(.48);
            line.VerticalAlignment(X::VerticalAlignment::Bottom);
            line.Margin({1, 0, 1, 149. * average / scale});
            cell.Children().Append(line);
            info += (english ? L"   30-day avg "s : L"   前 30 天平均 "s) + std::to_wstring(average);
        }
        if (values[i] && i == peak - values.begin() && usageLayout != 0)
        {
            auto label = note(compactUsage(*peak), 11);
            label.TextWrapping(X::TextWrapping::NoWrap);
            label.HorizontalAlignment(X::HorizontalAlignment::Center);
            label.VerticalAlignment(X::VerticalAlignment::Bottom);
            label.Margin({-30, 0, -30, bar.Height() + 4});
            cell.Children().Append(label);
        }
        chartHint(cell, info);
        bars.Children().Append(cell);
    }
    usageAxis(L"Axis", d, d.hourly());
    text(L"ChartTitle",
         d.hourly() ? (english ? L"Hourly usage" : L"每小时用量") : (english ? L"Token trend" : L"Token 趋势"));
    text(L"ChartLegend", d.hourly() ? (english ? L"—  Prior 30-day average" : L"—  前 30 天平均")
                                    : compactUsage(d.total.tokens) + L" tokens");
    auto desc = d.active.empty()
                    ? (english ? L"No token data"s : L"暂无 Token 记录"s)
                    : (english ? L"Peak  "s : L"最忙  "s) + bucket((int)(peak - values.begin())) + L"  ·  " +
                          compactUsage(*peak) + (english ? L"      Active  "s : L"      活跃  "s) +
                          std::to_wstring(d.active.size()) +
                          (d.hourly() ? (english ? L" h" : L" 小时") : (english ? L" days" : L" 天")) +
                          (english ? L"      Avg  "s : L"      平均  "s) +
                          compactUsage(d.total.tokens / d.active.size()) +
                          (d.hourly() ? (english ? L" / active hour" : L" / 活跃小时")
                                      : (english ? L" / active day" : L" / 活跃日"));
    text(L"Timeline", desc);
}

void activityCharts(Meter const &d, SYSTEMTIME now)
{
    int weekday = (now.wDayOfWeek + 6) % 7;
    usageView::Activity a(d.activity, weekday);
    int columns = (weekday + 364) / 7 + 1;
    auto heat = plot(L"ActivityMap", columns);
    heat.RowDefinitions().Clear();
    for (int i = 0; i < 7; i++)
        heat.RowDefinitions().Append(C::RowDefinition());
    auto months = plot(L"HeatMonths", columns);
    auto legend = stack(L"HeatLegend").Children();
    legend.Clear();
    auto shade = [&](int rank, bool selected) {
        C::Border b;
        b.CornerRadius({2, 2, 2, 2});
        b.Background(chartInk(selected ? 3 : -1));
        b.Opacity(rank ? .21 + .195 * rank : .09);
        return b;
    };
    legend.Append(note(english ? L"Less" : L"少", 11, true));
    for (int i = 0; i < 5; i++)
    {
        auto b = shade(i, true);
        b.Width(10);
        b.Height(10);
        legend.Append(b);
    }
    legend.Append(note(english ? L"More" : L"多", 11, true));
    int last = -8;
    for (int i = 0; i < 365; i++)
    {
        auto day = d.today - 364 + i;
        auto n = d.activity[i];
        int col = (weekday + i) / 7;
        auto date = dateLabel(day);
        if (date.ends_with(L"/1") && col <= columns - 4 && col - last >= (usageLayout == 0 ? 8 : 4))
        {
            auto label = note(date.substr(0, date.find(L'/')) + (english ? L"" : L"月"), 11, true);
            C::Grid::SetColumn(label, col);
            C::Grid::SetColumnSpan(label, 4);
            months.Children().Append(label);
            last = col;
        }
        auto cell = shade(n ? 1 + (int)(3. * std::sqrt(double(n) / a.peak)) : 0, day >= d.start && day <= d.end);
        if (i == 364)
        {
            cell.BorderThickness({1, 1, 1, 1});
            cell.BorderBrush(tone(L"Title"));
            cell.Opacity(1);
            if (!n)
                cell.Background(control<C::Border>(L"RightPane").BorderBrush());
        }
        C::Grid::SetColumn(cell, col);
        C::Grid::SetRow(cell, (weekday + i) % 7);
        chartHint(cell, date + L"   " + std::to_wstring(n) + L" tokens");
        heat.Children().Append(cell);
    }
    static const wchar_t *zh[] = {L"周一", L"周二", L"周三", L"周四", L"周五", L"周六", L"周日"};
    static const wchar_t *en[] = {L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat", L"Sun"};
    text(L"ActivityInfo",
         (english ? L"Days active  "s : L"活跃天数  "s) + std::to_wstring(a.days) +
             (english ? L"    Daily avg  "s : L"    日均  "s) + (a.days ? compactUsage(a.total / a.days) : L"—") +
             (english ? L"    Streak  "s : L"    连续  "s) + std::to_wstring(a.streak) +
             (english ? L"    Longest  "s : L"    最长连续  "s) + std::to_wstring(a.longest) +
             (a.days ? (english ? L"    Busiest  "s : L"    最活跃  "s) + (english ? en : zh)[a.weekday] : L""));
    auto peak = std::max_element(d.hours.begin(), d.hours.end());
    int hour = (int)(peak - d.hours.begin());
    smallBars(L"Hours", std::vector<long long>(d.hours.begin(), d.hours.end()), hour, 3, 98);
    control<C::Grid>(L"Hours").ColumnSpacing(2);
    usageAxis(L"HourAxis", d, true);
    text(L"HoursInfo", *peak ? (english ? L"Peak  "s : L"最忙  "s) + std::to_wstring(hour) + L":00   ·   " +
                                   compactUsage(*peak) + L"   ·   " + percent(*peak, d.recent.tokens)
                             : (english ? L"No usage recorded" : L"暂无用量"));
}
void drawBreakdown(Meter const &d)
{
    struct Slice
    {
        wstring name;
        long long n;
        int color;
        long long cost;
    };
    std::vector<Slice> rows;
    bool types = dimension == L"ByType";
    if (types)
    {
        std::array<wstring, 4> names = english
                                           ? std::array<wstring, 4>{L"Cache read", L"Input", L"Output", L"Cache write"}
                                           : std::array<wstring, 4>{L"缓存读取", L"输入", L"输出", L"缓存写入"};
        for (int i = 0; i < 4; i++)
            if (d.split[i])
                rows.push_back({names[i], d.split[i], i ? i + 1 : 0, -1});
    }
    else
    {
        for (auto const &[id, g] : d.groups)
        {
            auto name = dimension == L"ByProject" ? projectName(id)
                        : id == L"default"        ? (english ? L"Default"s : L"默认"s)
                        : id == L"unknown"        ? (english ? L"Unknown"s : L"未知"s)
                        : id == L"codex"          ? L"Codex"s
                        : id == L"claude"         ? L"Claude Code"s
                                                  : id;
            rows.push_back({name, g.tokens, 0, g.priced ? g.cost : -1});
        }
        std::stable_sort(rows.begin(), rows.end(), [](auto &a, auto &b) { return a.n > b.n; });
        int i = 0;
        for (auto &r : rows)
            r.color = i++;
    }
    auto ring = plot(L"UsageRing", 1);
    X::Shapes::Ellipse base;
    base.StrokeThickness(13);
    base.Stroke(control<C::Border>(L"RightPane").BorderBrush());
    ring.Children().Append(base);
    double offset = 0;
    auto list = stack(L"Shares").Children();
    list.Clear();
    auto addRow = [&](wstring name, wstring tokens, wstring share, wstring cost, int color) {
        C::Grid row;
        row.ColumnSpacing(7);
        for (double width : {10., 0., 57., types ? 0.01 : 54., 39.})
        {
            C::ColumnDefinition column;
            column.Width({width ? width : 1, width ? X::GridUnitType::Pixel : X::GridUnitType::Star});
            row.ColumnDefinitions().Append(column);
        }
        if (color >= 0)
        {
            C::Border dot;
            dot.Width(9);
            dot.Height(9);
            dot.CornerRadius({3, 3, 3, 3});
            dot.Background(chartInk(color));
            row.Children().Append(dot);
        }
        int i = 1;
        for (auto v : {name, tokens, cost, share})
        {
            auto label = note(v, 12, color < 0 || i == 4);
            label.MaxLines(1);
            label.TextTrimming(X::TextTrimming::CharacterEllipsis);
            if (i != 1)
                label.TextAlignment(X::TextAlignment::Right);
            C::Grid::SetColumn(label, i++);
            row.Children().Append(label);
        }
        list.Append(row);
        return row;
    };
    addRow(english ? L"Group" : L"分类", L"Token", english ? L"Share" : L"占比", types ? L"" : L"USD", -1);
    for (auto const &r : rows)
    {
        auto fee = r.cost < 0 ? L"—"s : std::to_wstring(r.cost / 1e6);
        if (r.cost >= 0)
        {
            while (fee.ends_with(L"0"))
                fee.pop_back();
            if (fee.ends_with(L"."))
                fee.pop_back();
        }
        auto row = addRow(r.name, compactUsage(r.n), percent(r.n, d.total.tokens), types ? L"" : fee, r.color);
        auto info = r.name + L"   " + std::to_wstring(r.n) + L" tokens" + (types ? L"" : L"   USD " + fee);
        chartHint(row, info);
        if (!d.total.tokens || !r.n)
            continue;
        double fraction = double(r.n) / d.total.tokens;
        X::Shapes::Ellipse arc;
        arc.StrokeThickness(13);
        arc.Stroke(chartInk(r.color));
        double length = 3.14159265 * 79. / 13.;
        X::Media::DoubleCollection dash;
        dash.Append(std::max(.005, fraction * length - (fraction < 1 ? .09 : 0.)));
        dash.Append(length + 1);
        arc.StrokeDashArray(dash);
        X::Media::RotateTransform rotate;
        rotate.Angle(360 * offset - 90);
        arc.RenderTransformOrigin({.5f, .5f});
        arc.RenderTransform(rotate);
        ring.Children().Append(arc);
        offset += fraction;
    }
    text(L"RingTotal", d.total.missing == d.total.rows && d.total.missing ? L"—" : compactUsage(d.total.tokens));
    text(L"RingCount", std::to_wstring(rows.size()) + (english                     ? L" groups"
                                                       : types                     ? L" 类 Token"
                                                       : dimension == L"ByProject" ? L" 个项目"
                                                       : dimension == L"ByModel"   ? L" 个模型"
                                                                                   : L" 个智能体"));
    text(L"RingMeta", percent(d.split[0], d.total.tokens) + (english ? L" from cache" : L" 来自缓存"));
}

// Serialize only on explicit export. Filtering and chart switches don't need CSV text.
wstring usageCsvText(JsonArray const &records)
{
    wstring csv =
        L"\uFEFFutc,runId,agent,tokens,cacheRead,microUSD,source,projectId,taskId,model,provider,repair,input,output,"
        L"cacheWrite,estimate,paid,cli,origin,providerVersion,reconciledAt,paidMinusEstimate\r\n";
    for (auto value : records)
    {
        auto e = value.GetObject();
        auto id = get(e, L"runId"), at = get(e, L"at"), agentName = get(e, L"agent");
        auto units = e.GetNamedValue(L"units");
        bool known = units.ValueType() == JsonValueType::Object;
        bool external = e.GetNamedBoolean(L"external", false);
        long long cache = 0, n = 0;
        if (known)
        {
            auto u = units.GetObject();
            cache = (long long)u.GetNamedNumber(L"read");
            for (auto k : {L"input", L"write", L"read", L"output"})
                n += (long long)u.GetNamedNumber(k);
        }
        long long cost = -1;
        wstring source = L"unknown";
        for (auto k : {L"paid", L"estimate", L"cli"})
            if (e.HasKey(k) && e.GetNamedValue(k).ValueType() == JsonValueType::Number)
            {
                cost = (long long)e.GetNamedNumber(k);
                source = k;
                break;
            }
        csv += at + L"," + id + L"," + agentName + L"," + (known ? std::to_wstring(n) : L"") + L"," +
               (known ? std::to_wstring(cache) : L"") + L"," + (cost >= 0 ? std::to_wstring(cost) : L"") + L"," +
               (demo ? L"demo" : source);
        for (auto k : {L"projectId", L"taskId", L"model", L"provider"})
            csv += L"," + usageCell(get(e, k));
        csv += e.GetNamedBoolean(L"repair") ? L",true" : L",false";
        for (auto k : {L"input", L"output", L"write"})
            csv += L"," + (known ? wstring(units.GetObject().GetNamedValue(k).Stringify()) : L""s);
        for (auto k : {L"estimate", L"paid", L"cli"})
            csv += L"," + (e.HasKey(k) && e.GetNamedValue(k).ValueType() == JsonValueType::Number
                               ? wstring(e.GetNamedValue(k).Stringify())
                               : L""s);
        csv += external ? L",log," : L",outman,";
        if (e.HasKey(L"providerVersion"))
            csv += wstring(e.GetNamedValue(L"providerVersion").Stringify());
        csv += L"," + usageCell(get(e, L"reconciledAt")) + L",";
        if (source == L"paid" && e.GetNamedValue(L"estimate").ValueType() == JsonValueType::Number)
            csv += std::to_wstring(cost - (long long)e.GetNamedNumber(L"estimate"));
        csv += L"\r\n";
    }
    return csv;
}
// Pages and exports are requested only by an explicit user action.
void closeUsageDetails()
{
    ++usageRequest;
    usageExpanded = usageLoading = usageMore = false;
    stack(L"UsageRows").Children().Clear();
    show(L"UsageRows", false);
    show(L"UsageMore", false);
}
void appendUsageRows(JsonArray const &records)
{
    auto list = stack(L"UsageRows").Children();
    SYSTEMTIME now{};
    GetLocalTime(&now);
    auto today = localDay(now);
    for (auto value : records)
    {
        auto e = value.GetObject();
        bool external = e.GetNamedBoolean(L"external", false);
        auto projectId = get(e, L"projectId");
        auto tid = get(e, L"taskId"), at = get(e, L"at"), id = get(e, L"runId");
        SYSTEMTIME utc{}, local{};
        if (swscanf_s(at.c_str(), L"%hu-%hu-%huT%hu:%hu:%hu", &utc.wYear, &utc.wMonth, &utc.wDay, &utc.wHour,
                      &utc.wMinute, &utc.wSecond) != 6 ||
            !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local))
            continue;
        int age = (int)(today - localDay(local));
        auto units = e.GetNamedValue(L"units");
        auto agentName = get(e, L"agent");
        long long n = 0, cache = 0;
        bool known = units.ValueType() == JsonValueType::Object;
        if (known)
        {
            auto u = units.GetObject();
            cache = (long long)u.GetNamedNumber(L"read");
            for (auto k : {L"input", L"write", L"read", L"output"})
                n += (long long)u.GetNamedNumber(k);
        }
        long long cost = -1;
        wstring source = L"unknown";
        for (auto k : {L"paid", L"estimate", L"cli"})
            if (e.HasKey(k) && e.GetNamedValue(k).ValueType() == JsonValueType::Number)
            {
                cost = (long long)e.GetNamedNumber(k);
                source = k;
                break;
            }
        {
            wstring split;
            if (known)
            {
                auto u = units.GetObject();
                split = (english ? L"\nInput "s : L"\n输入 "s) +
                        std::to_wstring((long long)u.GetNamedNumber(L"input")) +
                        (english ? L"    Output " : L"    输出 ") +
                        std::to_wstring((long long)u.GetNamedNumber(L"output")) +
                        (english ? L"    Cache read " : L"    缓存读取 ") + std::to_wstring(cache) +
                        (english ? L"    Cache write " : L"    缓存写入 ") +
                        std::to_wstring((long long)u.GetNamedNumber(L"write"));
            }
            if (source == L"paid" && e.GetNamedValue(L"estimate").ValueType() == JsonValueType::Number)
            {
                auto estimate = (long long)e.GetNamedNumber(L"estimate");
                auto difference = cost - estimate;
                split += (english ? L"\nOriginal estimate  USD "s : L"\n原估算  USD "s) + std::to_wstring(estimate / 1e6) +
                         (english ? L"    Difference  USD " : L"    差额  USD ") +
                         (difference > 0 ? L"+" : L"") + std::to_wstring(difference / 1e6);
            }
            wstring caption = agentName + L"    " + id.substr(0, 8) + L"    " +
                              (known ? std::to_wstring(n) + L" tokens" : (english ? L"Unknown usage" : L"用量未知"));
            auto fee = cost < 0 ? (english ? L"Unknown cost"s : L"费用未知"s) : L"USD " + std::to_wstring(cost / 1e6);
            if (external)
                caption = (english ? L"Log   ·   "s : L"外部日志   ·   "s) + agentName + L"   ·   " +
                          projectName(projectId) + L"   ·   " + get(e, L"model") + L"   ·   " + std::to_wstring(n) +
                          L" tokens";
            auto row = tile(L"UsageRow" + std::to_wstring(list.Size()), caption,
                            std::to_wstring(local.wYear) + L"/" + dateLabel(today - age) + L"    " + fee +
                                (demo                    ? (english ? L"  Demo" : L"  模拟")
                                 : source == L"estimate" ? (english ? L"  Estimate" : L"  估算")
                                 : source == L"cli"      ? L"  CLI"
                                 : source == L"paid"     ? (english ? L"  Paid" : L"  已支付")
                                                         : L"") +
                                (e.GetNamedBoolean(L"repair") ? (english ? L"    Repair" : L"    返工") : L"") + split,
                            [this, tid] { openTask(tid); });
            if (external)
            {
                row.IsTabStop(false);
                row.IsHitTestVisible(false);
            }
            list.Append(row);
        }
    }
}
void fetchUsageRows(bool exporting)
{
    if (!ready || page != L"Usage" || usageQuery.empty() ||
        (exporting ? usageExporting : (!usageExpanded || usageLoading)))
        return;
    const auto serial = usageRequest;
    const auto filter = usageQuery;
    auto path = (exporting ? L"usage?view=export"s
                           : L"usage?view=records&offset=" + std::to_wstring(stack(L"UsageRows").Children().Size())) +
                filter;
    if (exporting)
    {
        usageExporting = true;
        button(L"ExportUsage").IsEnabled(false);
    }
    else
    {
        usageLoading = true;
        button(L"UsageMore").IsEnabled(false);
    }
    auto api = service;
    auto q = queue;
    std::thread([=, this] {
        init_apartment();
        JsonObject data{nullptr};
        try
        {
            data = api->call(path);
        }
        catch (hresult_error const &)
        {
        }
        q.TryEnqueue([=, this] {
            if (exporting)
                usageExporting = false;
            else if (serial != usageRequest || !usageExpanded)
                return;
            else
                usageLoading = false;
            if (page != L"Usage" || api != service || filter != usageQuery)
                return;
            try
            {
                if (!data || (data.HasKey(L"logs") && data.GetNamedObject(L"logs").GetNamedBoolean(L"scanning", false)))
                    throw hresult_error(E_FAIL);
                auto rows = data.GetNamedArray(L"rows");
                if (!rows.Size())
                    throw hresult_error(E_FAIL);
                if (exporting)
                    saveMarkdown(usageCsvText(rows), true);
                else
                {
                    appendUsageRows(rows);
                    usageMore = data.GetNamedBoolean(L"more");
                }
            }
            catch (hresult_error const &)
            {
                if (!exporting)
                    closeUsageDetails();
                actionError(L"OPERATION_FAILED");
            }
            drawUsage();
        });
    }).detach();
}
static constexpr int unixEpochDay = 134774; // 1970-01-01 in Windows FILETIME days
void usageControls(Meter const &d, bool scoped, bool pending)
{
    auto filters = usageFilters;
    if (scoped && selected)
        filters[L"taskId"] = get(selected, L"id");
    wstring query = includeUsageLogs ? L"&logs=1" : L"";
    query +=
        L"&firstDay=" + std::to_wstring(d.start - unixEpochDay) + L"&lastDay=" + std::to_wstring(d.end - unixEpochDay);
    for (auto const &[k, v] : filters)
        query += L"&" + k + L"=" + wstring(winrt::Windows::Foundation::Uri::EscapeComponent(hstring(v)));
    usageSyncStatus();
    const bool available = d.total.rows > 0 && ready;
    if (!available)
        query.clear();
    if (query != usageQuery || usageCount != d.total.rows || usageEnglish != english)
    {
        bool reload = usageExpanded && available;
        closeUsageDetails();
        usageQuery = query;
        usageCount = d.total.rows;
        usageEnglish = english;
        usageExpanded = reload;
    }
    if (usageExpanded && !usageLoading && !stack(L"UsageRows").Children().Size())
        fetchUsageRows(false);
    auto label = usageExpanded ? (english ? L"Hide usage records"s : L"收起用量记录"s)
                               : (english ? L"View usage records"s : L"查看用量记录"s);
    if (usageLoading)
        label += english ? L"  ·  Loading…" : L"  ·  正在加载…";
    text(L"UsageRowsTitle", label);
    control<C::FontIcon>(L"UsageArrow").Glyph(usageExpanded ? L"\uE70E" : L"\uE70D");
    X::Automation::AutomationProperties::SetName(button(L"UsageDetails"), label);
    show(L"UsageDetails", available);
    button(L"UsageDetails").IsEnabled(!pending || usageExpanded);
    show(L"UsageRows", usageExpanded);
    show(L"UsageMore", usageExpanded && usageMore);
    button(L"UsageMore").IsEnabled(!usageLoading && !pending);
    button(L"ExportUsage").IsEnabled(available && !pending && !usageExporting);
}
void drawUsage()
{
    filterLabel(true);
    group(period, {L"Day", L"Week", L"Month", L"Quarter", L"Year", L"AnyTime"});
    group(dimension, {L"ByAgent", L"ByModel", L"ByProject", L"ByType"});
    int days = period == L"Day"       ? 1
               : period == L"Week"    ? 7
               : period == L"Month"   ? 30
               : period == L"Quarter" ? 90
               : period == L"Year"    ? 365
                                      : 0;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    auto today = localDay(now);
    if (page != L"Usage")
        return;
    logProjects.clear();
    bool scoped = control<C::ComboBox>(L"Scope").SelectedIndex() == 1;
    Meter d((int)today, period == L"Custom" ? customFirst : int(today) - std::max(0, days - 1),
            period == L"Custom" ? customLast : (int)today, now.wHour * 60 + now.wMinute, period == L"AnyTime");
    bool tight = usageLayout == 0;
    for (auto id :
         {L"Day", L"Week", L"Month", L"Quarter", L"Year", L"AnyTime", L"ByAgent", L"ByProject", L"ByType", L"ByModel"})
    {
        auto b = button(id);
        b.Padding({tight ? 4. : 6., 3, tight ? 4. : 6., 3});
        b.FontSize(tight ? 12 : 13);
        b.MinWidth(0);
    }
    mark(L"UsageDates", period == L"Custom");
    wstring sourceText =
        includeUsageLogs ? (english ? L"Logs + Outman" : L"日志 + Outman") : (english ? L"Outman only" : L"仅 Outman");
    button(L"UsageSource").Content(box_value(hstring(sourceText + L"  ⌄")));
    X::Automation::AutomationProperties::SetName(button(L"UsageSource"), sourceText);
    button(L"UsageSource").IsEnabled(!demo && ready);
    for (auto value : usageBuckets)
    {
        auto e = value.GetObject();
        auto projectId = get(e, L"projectId");
        if (e.GetNamedBoolean(L"external") && !get(e, L"projectLabel").empty())
            logProjects[projectId] = get(e, L"projectLabel");
        if (!matchesFilters(e, usageFilters) || (scoped && (!selected || get(e, L"taskId") != get(selected, L"id"))))
            continue;
        auto units = e.GetNamedValue(L"units");
        bool known = units.ValueType() == JsonValueType::Object;
        usageView::Units parts{};
        if (known)
        {
            auto u = units.GetObject();
            int part = 0;
            for (auto k : {L"read", L"input", L"output", L"write"})
                parts[part++] = (long long)u.GetNamedNumber(k);
        }
        auto key = dimension == L"ByAgent" ? get(e, L"agent") : dimension == L"ByModel" ? get(e, L"model") : projectId;
        int priced = (int)e.GetNamedNumber(L"priced");
        d.add({int(e.GetNamedNumber(L"day")) + unixEpochDay, (int)e.GetNamedNumber(L"hour"),
               (int)e.GetNamedNumber(L"minute"), key, parts, known, priced ? (long long)e.GetNamedNumber(L"cost") : -1,
               e.GetNamedBoolean(L"estimated"), (int)e.GetNamedNumber(L"count"), priced});
    }
    const auto &s = d.total;
    bool pending = includeUsageLogs && logInfo.GetNamedBoolean(L"scanning", true);
    usageControls(d, scoped, pending);
    text(L"TodayTokens",
         d.currentDay.missing && d.currentDay.missing == d.currentDay.rows ? L"—" : compactUsage(d.activity.back()));
    text(L"TodayLabel", english ? L"tokens today" : L"今日 Token");
    text(L"RecentTokens", (english ? L"30 days   "s : L"近 30 天   "s) + compactUsage(d.recent.tokens) + L" tokens");
    text(L"QuotaValue", quotaSnapshot.empty() ? (english ? L"No quota data"s : L"暂无额度数据"s) : quotaSnapshot);
    text(L"QuotaNote", quotaSnapshot.empty()
                           ? (english ? L"Check quota in provider settings" : L"在模型服务商设置中手动查询")
                           : (english ? L"Last checked · "s : L"上次查询 · "s) + quotaChecked);
    auto range = dateLabel(d.start) + (d.start == d.end ? L"" : L" – " + dateLabel(d.end));
    text(L"UsageRange", range);
    show(L"UsageRange", !tight);
    chartHint(button(L"UsageDates"), (english ? L"Date range · "s : L"日期范围 · "s) + range);
    X::Automation::AutomationProperties::SetName(button(L"QuotaLink"),
                                                 english ? L"Provider quota settings" : L"模型服务商额度设置");
    text(L"Total0", s.missing && s.rows == s.missing ? L"—" : compactUsage(s.tokens));
    text(L"Total1", compactUsage(s.rows));
    text(L"Total2", s.priced ? std::to_wstring(s.cost / 1e6) : L"—");
    text(L"Total3", percent(d.split[0], s.tokens));
    text(L"Sub0", s.missing           ? std::to_wstring(s.missing) + (english ? L" missing" : L" 条用量缺失")
                  : !d.active.empty() ? (english ? L"Active  "s : L"活跃  "s) + std::to_wstring(d.active.size()) +
                                            (d.hourly() ? (english ? L" h" : L" 小时") : (english ? L" days" : L" 天"))
                                      : (english ? L"No tokens" : L"暂无 Token"));
    text(L"Sub1", s.rows > s.missing
                      ? (english ? L"Avg  "s : L"平均  "s) + compactUsage(s.tokens / (s.rows - s.missing)) + L" tokens"
                      : L"—");
    text(L"Sub2", s.priced < s.rows ? std::to_wstring(s.rows - s.priced) + (english ? L" unpriced" : L" 条费用未知")
                  : demo            ? (english ? L"Demo cost" : L"模拟费用")
                  : s.estimated
                      ? (english ? L"Includes estimates" : L"含估算")
                      : (s.rows ? (english ? L"Paid" : L"实付") : (english ? L"No cost data" : L"暂无费用数据")));
    text(L"Sub3", (english ? L"Read "s : L"读取 "s) + compactUsage(d.split[0]) +
                      (english ? L" · Write " : L" · 写入 ") + compactUsage(d.split[3]));
    auto compare = [&](long long n, long long prior) {
        if (!prior || d.all || tight)
            return L""s;
        auto change = std::llround(100. * (n - prior) / prior);
        return (english                        ? L"vs prior "s
                : d.end == today && d.hourly() ? L"较昨日同期 "s
                                               : L"较上期 "s) +
               (change > 0 ? L"+" : L"") + std::to_wstring(change) + L"%";
    };
    text(L"Delta0", s.missing || d.prior.missing ? L"" : compare(s.tokens, d.prior.tokens));
    text(L"Delta1", compare(s.rows, d.prior.rows));
    text(L"Delta2", s.priced < s.rows || d.prior.priced < d.prior.rows ? L"" : compare(s.cost, d.prior.cost));
    smallBars(L"RecentTrend", {d.activity.end() - 30, d.activity.end()}, 29, 0, 52);
    for (int i = 0; i < 3; i++)
    {
        std::vector<long long> trend;
        for (auto &v : d.trend)
            trend.push_back(i == 0 ? v.tokens : i == 1 ? v.rows : v.cost);
        hstring id(L"Spark" + std::to_wstring(i));
        smallBars(id, trend, 6, 0, 34);
        chartHint(control<C::Grid>(id), english ? L"Seven days ending on the selected date" : L"截至所选日期的近 7 天");
    }
    auto split = plot(L"Spark3", 0);
    for (int i = 0; i < 4; i++)
    {
        if (!d.split[i])
            continue;
        C::ColumnDefinition column;
        column.Width({double(d.split[i]) / s.tokens, X::GridUnitType::Star});
        C::Border bar;
        bar.Height(9);
        bar.CornerRadius({2, 2, 2, 2});
        bar.Background(chartInk(i ? i + 1 : 0));
        C::Grid::SetColumn(bar, split.ColumnDefinitions().Size());
        split.ColumnDefinitions().Append(column);
        split.Children().Append(bar);
    }
    drawTimeline(d);
    drawBreakdown(d);
    activityCharts(d, now);
    wstring status =
        demo ? (english ? L"Offline demo · simulated usage and costs" : L"离线演示 · 模拟用量与费用") : sourceText;
    if (includeUsageLogs)
    {
        if (pending)
            status += english ? L"  ·  Reading logs…" : L"  ·  正在读取日志…";
        else
        {
            status += L"  ·  Codex / Claude Code  ·  " + std::to_wstring((int)logInfo.GetNamedNumber(L"added", 0)) +
                      (english ? L" log records" : L" 条外部记录");
            int bad = (int)logInfo.GetNamedNumber(L"bad", 0);
            if (bad)
                status += (english ? L"  ·  Incomplete, skipped "s : L"  ·  统计可能不完整，跳过异常项 "s) +
                          std::to_wstring(bad);
        }
    }
    if (!demo)
        status += english ? L"  ·  No billing connection" : L"  ·  未接入账单";
    text(L"UsageNote",
         status + (english
                       ? L"  ·  Local time. Records may differ from API requests. Unpriced entries excluded from cost."
                       : L"  ·  本地时间。记录数可能与 API 请求次数不同。费用仅合计已知金额。"));
}
