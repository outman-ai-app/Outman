// Native navigation and view-only state. Local scheduled dispatch uses the authenticated service.
wstring page = L"Workspace", filterMode = L"AllTasks", category = L"Discover", period = L"Day",
        dimension = L"ByModel";
bool board = false;
struct Location
{
    wstring page, task, filter, projectId, inboxCategory;
};
std::vector<Location> previousPages, nextPages;
wstring sessionId()
{
    return selected ? get(selected, L"id") : L"";
}
Location currentPage()
{
    return {page, sessionId(), filterMode, activeProjectId(), inboxCategory};
}
void recordPage()
{
    previousPages.push_back(currentPage());
    nextPages.clear();
}
int pageSize = -1, settingsColumns = 0;
void adaptPages(double width)
{
    int size = width < 530 ? 0 : width < 735 ? 1 : 2;
    bool side = width >= 800;
    double inset = std::max(side ? 30. : 16., (width - (side ? 188. : 0.) - 760.) / 2.);
    control<C::ScrollViewer>(L"Settings").Padding({inset, side ? 26. : 16., inset, 32});
    auto rail = control<C::Border>(L"SettingsRail");
    control<C::ColumnDefinition>(L"SettingsRailWidth").Width({side ? 188. : 0., X::GridUnitType::Pixel});
    C::Grid::SetColumn(rail, side ? 0 : 1);
    C::Grid::SetRowSpan(rail, side ? 2 : 1);
    rail.Padding(side ? X::Thickness{12, 22, 12, 12} : X::Thickness{8, 8, 8, 8});
    rail.BorderThickness(side ? X::Thickness{0, 0, 1, 0} : X::Thickness{0, 0, 0, 1});
    bool stackPicker = width - (side ? 188 : 0) - 2 * inset < 500;
    for (auto id : {L"UiLanguage", L"CloseAction"})
    {
        auto box = control<C::ComboBox>(id);
        C::Grid::SetRow(box, stackPicker ? 1 : 0);
        C::Grid::SetColumn(box, stackPicker ? 0 : 1);
        box.HorizontalAlignment(stackPicker ? X::HorizontalAlignment::Stretch : X::HorizontalAlignment::Right);
        box.Width(stackPicker ? std::numeric_limits<double>::quiet_NaN() : 216.);
    }
    int navColumns = side ? 1 : width >= 440 ? 6 : 3;
    if (settingsColumns != navColumns)
    {
        settingsColumns = navColumns;
        auto grid = control<C::Grid>(L"SettingsNav");
        grid.ColumnDefinitions().Clear();
        grid.RowDefinitions().Clear();
        for (int i = 0; i < navColumns; ++i)
            grid.ColumnDefinitions().Append(C::ColumnDefinition());
        int index = 0;
        for (auto child : grid.Children())
        {
            if (index % navColumns == 0)
            {
                C::RowDefinition row;
                row.Height({1, X::GridUnitType::Auto});
                grid.RowDefinitions().Append(row);
            }
            auto b = child.as<C::Button>();
            C::Grid::SetRow(b, index / navColumns);
            C::Grid::SetColumn(b, index % navColumns);
            b.HorizontalContentAlignment(side ? X::HorizontalAlignment::Left : X::HorizontalAlignment::Center);
            b.Padding(side ? X::Thickness{12, 10, 12, 10} : X::Thickness{3, 6, 3, 6});
            ++index;
        }
        for (int i = 0; i < 6; ++i)
            show(hstring(L"PrefIcon" + std::to_wstring(i)), side);
    }
    double pad = std::max(size == 2 ? 36. : 16., (width - 1120.) / 2.);
    for (auto id : {L"OverviewView", L"MarketView", L"ArtifactsView", L"ScheduleView", L"UsageView"})
        control<C::ScrollViewer>(id).Padding({pad, 18, pad, 36});
    int layout = width<560?0:width<900?1:width<1080?2:3;
    if (size == pageSize && layout==usageLayout)
        return;
    pageSize = size;
    usageLayout=layout;
    auto search = control<C::Grid>(L"SearchTemplates");
    search.Width(size == 2 ? 265. : std::numeric_limits<double>::quiet_NaN());
    search.HorizontalAlignment(size == 2 ? X::HorizontalAlignment::Right : X::HorizontalAlignment::Stretch);
    auto arrange = [this](hstring id, int cols) {
        auto grid = control<C::Grid>(id);
        int n = (int)grid.Children().Size();
        grid.ColumnDefinitions().Clear();
        grid.RowDefinitions().Clear();
        grid.RowSpacing(10);
        for (int i = 0; i < cols; i++)
        {
            C::ColumnDefinition c;
            double weight = (id == L"Charts" || id==L"ActivityCharts") && i == 0 ? (usageLayout>=3?1.85:1.5) : 1.;
            bool fit = ((id == L"Filters" || id == L"FilesHeader") && i == 1) ||
                       ((id == L"Categories" || id == L"Period") && i == 0 && cols > 1);
            c.Width({weight, fit ? X::GridUnitType::Auto : X::GridUnitType::Star});
            grid.ColumnDefinitions().Append(c);
        }
        for (int i = 0; i < n; i++)
        {
            if (i % cols == 0)
            {
                C::RowDefinition r;
                r.Height({1, X::GridUnitType::Auto});
                grid.RowDefinitions().Append(r);
            }
            auto child = grid.Children().GetAt(i).as<X::FrameworkElement>();
            C::Grid::SetColumn(child, i % cols);
            C::Grid::SetRow(child, i / cols);
        }
    };
    arrange(L"ShortcutGrid", size == 2 ? 2 : 1);
    arrange(L"ChannelFields", size == 0 ? 1 : 2);
    for (auto grid : {L"AuthFields", L"BillingFields", L"EndpointFields"})
        arrange(grid, size == 0 ? 1 : 2);
    arrange(L"LimitFields", size == 0 ? 1 : 2);
    arrange(L"InboxFilters", size == 0 ? 2 : 4);
    for (auto id : {L"Stats", L"InboxStats"})
        arrange(id, size == 2 ? 4 : 2);
    for (auto id : {L"Filters", L"Categories"})
        arrange(id, size == 2 ? 2 : 1);
    for (auto id : {L"PlanTop", L"PlanBottom", L"ArtTop", L"ArtBottom"})
        arrange(id, size == 0 ? 1 : 3);
    arrange(L"FilesHeader", size == 0 ? 1 : 2);
    arrange(L"UsageIntro",layout==0?1:2);
    arrange(L"Totals",layout>=2?4:2);
    arrange(L"Period",layout>=2?2:1);
    arrange(L"Charts",layout>=2?2:1);
    arrange(L"ActivityCharts",layout>=2?2:1);
    if(page==L"Usage")drawUsage();
    if (page == L"Overview")
        drawOverview();
    for (auto id : {L"Day", L"Week", L"Month", L"Quarter", L"Year", L"AnyTime"})
        button(id).MinWidth(0);
    if (page == L"Market")
        drawCatalog();
}
static int taskLane(JsonObject const &t)
{
    if (t.GetNamedBoolean(L"archived"))
        return 3;
    if (t.HasKey(L"cleanedAt"))
        return 2;
    auto s = get(t, L"status");
    if (s == L"waiting_approval")
        return 0;
    if (busy(s))
        return 1;
    return (s == L"answered" || s == L"accepted" || s == L"cancelled") ? 2 : 0;
}
JsonArray usageBuckets;
struct Plan
{
    wstring title, goal, time;
    int repeat{};
    bool enabled{};
    wstring projectId, agent, provider, model, lastRunDay;
    double providerVersion{};
    wstring permissionMode{L"read-only"};
    int timeoutSeconds{};
    int scheduleType{2};
    int intervalMinutes{60};
    unsigned weekMask{0x7f};
    wstring date, cron;
    long long lastRunEpoch{}, anchor{};
    wstring id, lastMinute;
    wstring attempt, attemptedAt, dispatch, submittedTask;
    bool allowChannel{};
    int scope{}, mode{}, keep{100};
    bool network{}, children{};
    std::vector<wstring> roots;
};
std::vector<Plan> plans;
int editing = -1, detail = -1;
std::set<int> favorites;
std::set<wstring> submittingPlans;
void syncScheduleTray()
{
    tray.enabledPlans = 0;
    tray.pendingPlans = (int)submittingPlans.size();
    tray.nextRun.clear();
    auto now = std::time(nullptr);
    if (!demo) for (const auto &p : plans)
    {
        if (!p.enabled) continue;
        ++tray.enabledPlans;
        auto at = schedule::nextMinute(p, now);
        if (!at.empty() && (tray.nextRun.empty() || at < tray.nextRun)) tray.nextRun = at;
    }
    tray.sync();
}
bool planActive(wstring const &id)
{
    if (submittingPlans.contains(id)) return true;
    for (auto value : tasks)
    {
        auto t = value.GetObject();
        if (busy(get(t,L"status")) && scheduledId(t) == id) return true;
    }
    return false;
}
wstring scheduledId(JsonObject const &task)
{
    auto runs = task.GetNamedArray(L"runs");
    if (!runs.Size()) return {};
    auto first = runs.GetAt(0).GetObject();
    return first.HasKey(L"schedule") ? get(first.GetNamedObject(L"schedule"),L"id") : L""s;
}
void checkSchedules(wstring manual = {})
{
    if (!ready || firstSnapshot || demo || !service || tray.stopping || tray.leaving)
        return;
    SYSTEMTIME local{};
    GetLocalTime(&local);
    wchar_t clock[6]{}, day[11]{};
    swprintf_s(clock, L"%02u:%02u", local.wHour, local.wMinute);
    swprintf_s(day, L"%04u-%02u-%02u", local.wYear, local.wMonth, local.wDay);
    auto weekday = (local.wDayOfWeek + 6) % 7;
    auto nowEpoch = (long long)std::time(nullptr);
    std::vector<Plan> due;
    auto next = plans;
    bool changed = false;
    for (auto &item : next)
    {
        const auto minute = wstring(day) + L"T" + clock;
        if (item.projectId.empty() || item.agent.empty() || submittingPlans.contains(item.id)) continue;
        if (!manual.empty())
        {
            if (manual != item.id || planActive(item.id)) continue;
        }
        else
        {
            if (!item.enabled || (item.lastMinute >= minute && item.scheduleType != 1)) continue;
            if (item.scheduleType == 0 && item.date + L"T" + item.time < minute)
            {
                item.enabled = false;
                item.dispatch = L"MISSED";
                item.attemptedAt = item.date + L" " + item.time;
                item.submittedTask.clear();
                changed = true;
                continue;
            }
            bool isDue = item.time == clock && item.lastRunDay != day;
            switch (item.scheduleType)
            {
            case 0: isDue = isDue && item.date == day; break;
            case 1: isDue = schedule::intervalDue(nowEpoch,item.anchor,item.intervalMinutes,item.lastRunEpoch); break;
            case 2: break;
            case 3: isDue = isDue && (item.weekMask & (1u << weekday)); break;
            case 4: isDue = schedule::cronMatches(item.cron,local.wMinute,local.wHour,local.wDay,local.wMonth,
                                                   local.wDayOfWeek); break;
            default: continue;
            }
            if (!isDue) continue;
            item.lastMinute = minute;
            item.lastRunDay = day;
            item.lastRunEpoch = nowEpoch;
            if (item.scheduleType == 0) item.enabled = false;
        }
        item.attempt = randomHex();
        item.attemptedAt = wstring(day) + L" " + clock;
        item.dispatch = L"PENDING";
        item.submittedTask.clear();
        due.push_back(item);
        changed = true;
    }
    if (!changed || !updateDrafts(std::move(next)))
    {
        syncScheduleTray();
        return;
    }
    for (auto const &item : due) submittingPlans.insert(item.id);
    syncScheduleTray();
    if (page == L"Schedule") drawPlans();
    if (editingPlan && editing >= 0 && editing < (int)plans.size())
        if (manual.empty() && plans[editing].scheduleType == 0 && !plans[editing].enabled &&
            (plans[editing].dispatch == L"MISSED" || plans[editing].lastMinute == wstring(day) + L"T" + clock))
            control<C::CheckBox>(L"PlanEnabled").IsChecked(false);
    if (due.empty()) return;
    text(L"Status", (english ? L"Scheduled task "s : L"定时任务 "s) + due.front().title +
                         (english ? L" · starting" : L" · 正在创建任务"));
    auto api = service;
    auto q = queue;
    // Submit a batch in plan order. The service owns the concurrent execution limit.
    std::thread([this, api, q, due = std::move(due)] {
        init_apartment();
        for (auto const &plan : due)
        {
            wstring outcome = L"UNKNOWN", taskId;
            try
            {
                wstring expectedTarget;
                if (!plan.provider.empty())
                {
                    bool matched = false;
                    for (auto value : api->call(L"providers").GetNamedArray(L"providers"))
                    {
                        auto provider = value.GetObject();
                        if (get(provider,L"id") != plan.provider ||
                            provider.GetNamedNumber(L"version") != plan.providerVersion) continue;
                        matched = true;
                        if (planNeedsKey(provider))
                        {
                            if (!plan.allowChannel) throw hresult_error(E_FAIL,L"CHANNEL_PERMISSION");
                            expectedTarget = CredentialStore::target(provider);
                        }
                        break;
                    }
                    if (!matched) throw hresult_error(E_FAIL,L"CHANNEL_UNAVAILABLE");
                }
                auto list = api->call(L"projects").GetNamedArray(L"projects");
                JsonObject target{nullptr};
                for (auto value : list)
                    if (get(value.GetObject(), L"id") == plan.projectId)
                        target = value.GetObject();
                if (!target)
                    throw hresult_error(E_FAIL, L"PROJECT_NOT_FOUND");
                auto create = schedule::taskRequest(target.GetNamedNumber(L"version"), plan.goal, plan.agent,
                                                    plan.provider, plan.model, plan.providerVersion);
                auto task = api->call(L"projects/" + plan.projectId + L"/tasks", create).GetNamedObject(L"task");
                taskId = get(task, L"id");
                if (get(task,L"agent") != plan.agent || get(task,L"provider") != plan.provider ||
                    (!plan.provider.empty() && (get(task,L"model") != plan.model ||
                        task.GetNamedNumber(L"providerVersion") != plan.providerVersion)))
                    throw hresult_error(E_FAIL,L"CHANNEL_UNAVAILABLE");
                auto run = schedule::runRequest(task.GetNamedNumber(L"version"),plan.agent==L"codex",plan.permissionMode);
                JsonObject policy;
                field(policy,L"id",plan.id);
                policy.SetNamedValue(L"scope",JsonValue::CreateNumberValue(plan.mode?plan.mode-1:plan.scope));
                policy.SetNamedValue(L"network",JsonValue::CreateBooleanValue(plan.network));
                policy.SetNamedValue(L"children",JsonValue::CreateBooleanValue(plan.children));
                policy.SetNamedValue(L"seconds",JsonValue::CreateNumberValue(plan.timeoutSeconds));
                policy.SetNamedValue(L"keep",JsonValue::CreateNumberValue(plan.keep));
                JsonArray paths;
                for (auto const &path:plan.roots) paths.Append(JsonValue::CreateStringValue(path));
                policy.SetNamedValue(L"roots",paths);
                run.SetNamedValue(L"schedule",policy);
                if (!expectedTarget.empty()) submitRun(*api,task,run,expectedTarget,nullptr);
                else api->call(L"tasks/" + taskId + L"/runs",run);
                if (plan.keep) q.TryEnqueue([this,api,taskId] {
                    if (api != service) return;
                    std::set<wstring> protect{pinned,sessionId(),shellOwner};
                    for (auto const &[key,value] : drafts) if (!value.empty()) protect.insert(key);
                    for (auto const &[key,value] : terminals) protect.insert(key);
                    std::thread([api,taskId,protect] {
                        init_apartment();
                        try {
                            JsonObject body;
                            field(body,L"taskId",taskId);
                            JsonArray ids;
                            for (auto const &id:protect) if(!id.empty()) ids.Append(JsonValue::CreateStringValue(id));
                            body.SetNamedValue(L"protected",ids);
                            api->call(L"schedules/retain",body);
                        } catch (...) {diagnostic("schedule retention");}
                    }).detach();
                });
                outcome = L"SUBMITTED";
            }
            catch (hresult_error const &e)
            {
                diagnostic("scheduled task", e.code());
                wstring code(e.message());
                if (!code.empty() && code.size() < 64 && code.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZ_") == wstring::npos)
                    outcome = code;
            }
            catch (...)
            {
                diagnostic("scheduled task");
            }
            q.TryEnqueue([this, id = plan.id, attempt = plan.attempt, outcome, taskId] {
                submittingPlans.erase(id);
                auto next = plans;
                for (auto &item : next)
                {
                    if (item.id != id || item.attempt != attempt) continue;
                    item.dispatch = outcome;
                    item.submittedTask = taskId;
                    if (outcome != L"SUBMITTED" && notifyError)
                        notify(english ? L"Schedule could not start" : L"定时任务未确认启动", item.title + L" · " + planResult(item), false, L"plan/" + id);
                    updateDrafts(std::move(next));
                    break;
                }
                syncScheduleTray();
                if (page == L"Schedule") drawPlans();
                scheduleRefresh();
            });
        }
    }).detach();
}
struct Template
{
    wstring id, title, group, summary, prompt;
};
const std::vector<Template> zhCatalog{
    {L"review", L"代码评审", L"Dev", L"按影响范围整理改动与回归测试建议",
     L"请审阅当前分支的变更，按影响范围列出行为变化、相关文件和建议补充的测试。"},
    {L"test-design", L"测试设计", L"Dev", L"梳理边界条件与测试用例",
     L"请先阅读现有测试，设计覆盖边界情况的测试清单，列出输入和预期行为。"},
    {L"ui-review", L"界面走查", L"Design", L"检查间距、排版和窗口缩放",
     L"检查现有界面的信息层级、排版、颜色对比度与不同窗口宽度下的布局，列出具体建议。"},
    {L"design-guide", L"设计规范", L"Design", L"汇总颜色、字号与组件规则",
     L"请整理项目中已经使用的颜色、字号、间距和交互状态，输出一份设计规范。"},
    {L"getting-started", L"上手指南", L"Writing", L"从环境准备到第一次成功运行",
     L"请根据项目内的构建脚本和测试生成一份简洁的开发者上手指南。"},
    {L"release-notes", L"版本说明", L"Writing", L"将提交整理成面向用户的更新记录",
     L"根据最近的提交，按新增功能、修复和兼容性说明编写版本记录。"},
    {L"refactor", L"重构计划", L"Dev", L"拆分步骤并明确验收条件",
     L"选择项目中一个复杂的模块，给出分步重构建议，说明每步如何验证行为保持一致。"},
    {L"accessibility", L"无障碍检查", L"Design", L"梳理焦点、键盘操作和朗读顺序",
     L"请检查应用的键盘导航、焦点管理和屏幕朗读器标识，给出优先级和修复建议。"}};
const std::vector<Template> enCatalog{
    {L"review", L"Code review", L"Dev", L"Changes, impact and regression tests",
     L"Review the changes on this branch. Summarize behavior changes by impact, list the affected files and "
     L"suggest regression tests."},
    {L"test-design", L"Test design", L"Dev", L"Edge cases and expected behavior",
     L"Read the existing tests, then list edge cases with inputs and expected results."},
    {L"ui-review", L"UI review", L"Design", L"Spacing, typography and window sizes",
     L"Review the visual hierarchy, spacing, contrast and resizing behavior. Give concrete suggestions."},
    {L"design-guide", L"Design guide", L"Design", L"Colors, type and component rules",
     L"Document the colors, type scale, spacing and interaction states used in this project."},
    {L"getting-started", L"Getting started", L"Writing", L"From setup to the first run",
     L"Write a short setup guide based on the project's build scripts and tests."},
    {L"release-notes", L"Release notes", L"Writing", L"Summarize recent changes for users",
     L"Use recent commits to write release notes covering features, fixes and compatibility."},
    {L"refactor", L"Refactoring plan", L"Dev", L"Small steps with clear acceptance criteria",
     L"Choose a complex module and plan a series of refactoring steps. Explain how to check that each step "
     L"preserves behavior."},
    {L"accessibility", L"Accessibility", L"Design", L"Focus, keyboard navigation and reading order",
     L"Review keyboard navigation, focus and screen reader labels. Prioritize the fixes."}};
#include "LocalLists.inl"
std::vector<wstring> imported;
C::StackPanel stack(hstring id)
{
    return control<C::StackPanel>(id);
}
void mark(hstring id, bool active)
{
    auto b = button(id);
    if (auto bar = root.FindName(id + L"NavBar").try_as<C::Border>())
    {
        bar.Visibility(active ? X::Visibility::Visible : X::Visibility::Collapsed);
        if (auto icon = root.FindName(id + L"Symbol").try_as<X::Shapes::Path>())
            icon.Stroke(active ? tone(L"BlueBrush") : tone(L"Status"));
        X::Automation::AutomationProperties::SetItemStatus(b, active ? (english ? L"Current page" : L"当前页面")
                                                                     : L"");
    }
    if (auto label = root.FindName(id + L"Label").try_as<C::TextBlock>())
    {
        label.Foreground(control<C::TextBlock>(active ? L"BlueBrush" : L"Title").Foreground());
        label.FontWeight(control<C::TextBlock>(active ? L"Title" : L"History").FontWeight());
    }
    if (!root.FindName(id + L"NavBar"))
        X::Automation::AutomationProperties::SetItemStatus(b,
                                                           active ? (english ? L"Selected" : L"已选中") : L"");
    if (active)
    {
        b.Background(control<C::Border>(L"ActiveBrush").Background());
        b.Foreground(control<C::TextBlock>(L"BlueBrush").Foreground());
    }
    else
    {
        b.ClearValue(C::Control::BackgroundProperty());
        b.ClearValue(C::Control::ForegroundProperty());
    }
}
void group(wstring active, std::initializer_list<wchar_t const *> ids)
{
    for (auto id : ids)
        mark(id, active == id);
}
C::TextBlock note(wstring s, int size = 14, bool muted = false)
{
    C::TextBlock v;
    v.Text(s);
    v.FontSize(size);
    v.TextWrapping(X::TextWrapping::Wrap);
    v.Foreground(control<C::TextBlock>(muted ? L"History" : L"Title").Foreground());
    if (size >= 15)
        v.FontWeight(control<C::TextBlock>(L"Title").FontWeight());
    return v;
}
C::Button tile(wstring id, wstring name, wstring sub, std::function<void()> onClick)
{
    C::Button b;
    b.Style(button(L"Rows").Style());
    b.Background(control<C::Border>(L"Composer").Background());
    b.BorderBrush(control<C::Border>(L"RightPane").BorderBrush());
    b.BorderThickness({1, 1, 1, 1});
    b.CornerRadius({10, 10, 10, 10});
    b.Padding({16, 13, 16, 13});
    b.HorizontalAlignment(X::HorizontalAlignment::Stretch);
    b.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
    C::StackPanel content;
    content.Spacing(5);
    content.Children().Append(note(name, 15));
    if (!sub.empty())
        content.Children().Append(note(sub, 13, true));
    b.Content(content);
    b.Foreground(control<C::TextBlock>(L"Title").Foreground());
    X::Automation::AutomationProperties::SetName(b, name);
    X::Automation::AutomationProperties::SetAutomationId(b, id);
    b.Click([this, onClick](auto &&, auto &&) {
        try
        {
            onClick();
        }
        catch (...)
        {
            text(L"Status", L"操作失败，请重试");
        }
    });
    return b;
}
void openTask(wstring id, wstring target = L"Checks")
{
    for (auto v : tasks)
        if (get(v.GetObject(), L"id") == id)
        {
            selectTask(v.GetObject());
            if (target != L"Checks")
                action(target);
            return;
        }
}
wstring projectName(wstring id)
{
    if(id.starts_with(L"log-")) return logProjects.contains(id)?logProjects.at(id):(english?L"External project":L"外部项目");
    if (id == L"chat")
        return english ? L"Chat" : L"普通对话";
    for (auto v : projects)
        if (get(v.GetObject(), L"id") == id)
            return get(v.GetObject(), L"name");
    return L"—";
}
using Filters = std::map<wstring, wstring>;
Filters taskFilters, usageFilters;
wstring filterValue(JsonObject const &entry, wstring const &key)
{
    if (key == L"status" && get(entry, L"status") == L"running" && entry.HasKey(L"preparation") &&
        get(entry.GetNamedObject(L"preparation"), L"status") == L"running")
        return L"preparing";
    if (key == L"status" && entry.HasKey(L"cleanedAt"))
        return L"cleaned";
    if (entry.GetNamedBoolean(L"external",false) && key==L"repair") return L"external";
    if (key == L"repair")
        return entry.GetNamedBoolean(L"repair", false) ? L"1" : L"0";
    return get(entry, hstring(key));
}
bool matchesFilters(JsonObject const &entry, Filters const &filters)
{
    for (auto const &[key, value] : filters)
        if (filterValue(entry, key) != value)
            return false;
    return true;
}
void filterLabel(bool usage)
{
    auto count = (usage ? usageFilters : taskFilters).size();
    auto b = button(usage ? L"UsageFilters" : L"TaskFilters");
    wstring label = usage ? (english ? L"Filter usage" : L"筛选用量") : (english ? L"Filter tasks" : L"筛选任务");
    if (count)
        label += L"  ·  " + std::to_wstring(count);
    b.Content(box_value(hstring(label)));
    X::Automation::AutomationProperties::SetName(b, label);
}
winrt::fire_and_forget chooseFilters(bool usage)
{
    if (dialogOpen)
        co_return;
    dialogOpen = true;
    try
    {
        auto dialog =
            prompt(usage ? (english ? L"Filter usage" : L"筛选用量") : (english ? L"Filter tasks" : L"筛选任务"),
                   L"\uE71C", english ? L"Apply" : L"应用");
        dialog.SecondaryButtonText(english ? L"Clear filters" : L"清除筛选");
        auto &current = usage ? usageFilters : taskFilters;
        C::StackPanel body;
        body.Spacing(12);
        std::map<wstring, C::ComboBox> fields;
        std::map<wstring, wstring> names;
        for (auto v : tasks)
            names[get(v.GetObject(), L"id")] = get(v.GetObject(), L"title");
        for (auto v : channels)
            names[get(v.GetObject(), L"id")] = get(v.GetObject(), L"name");
        auto add = [&](wstring key, hstring title) {
            C::ComboBox box;
            box.Header(box_value(title));
            box.HorizontalAlignment(X::HorizontalAlignment::Stretch);
            X::Automation::AutomationProperties::SetAutomationId(box, L"Filter_" + key);
            box.Items().Append(box_value(hstring(english ? L"All" : L"全部")));
            std::set<wstring> values;
            for (auto entry : usage ? usageBuckets : tasks)
                values.insert(filterValue(entry.GetObject(), key));
            auto chosen = current.find(key);
            if (chosen != current.end())
                values.insert(chosen->second);
            int selectedIndex = 0;
            for (auto const &id : values)
            {
                wstring caption = id;
                if (key == L"projectId")
                    caption = projectName(id) + (id == L"chat" ? L""s : L" · " + id.substr(0, 8));
                if ((key == L"taskId" || key == L"provider") && names.contains(id))
                    caption = names[id].substr(0, 60) + L" · " + id.substr(0, 8);
                if (key == L"taskId" && id.starts_with(L"log-"))
                    caption = (english ? L"External session · "s : L"外部会话 · "s) + id.substr(4, 8);
                if (key == L"provider" && id == L"external")
                    caption = english ? L"Local logs" : L"本机日志";
                if (key == L"repair")
                    caption = id == L"1" ? (english ? L"Repairs" : L"返工") : (english ? L"Other runs" : L"非返工");
                if (key == L"status")
                    caption = label(id);
                if (id == L"default")
                    caption = english ? L"Default" : L"默认";
                if(id==L"external")caption=english?L"Agent logs":L"外部日志";
                if (caption.empty())
                    caption = english ? L"Unknown" : L"未知";
                C::ComboBoxItem item;
                item.Tag(box_value(hstring(id)));
                item.Content(box_value(hstring(caption)));
                box.Items().Append(item);
                if (chosen != current.end() && id == chosen->second)
                    selectedIndex = (int)box.Items().Size() - 1;
            }
            box.SelectedIndex(selectedIndex);
            fields.emplace(key, box);
            body.Children().Append(box);
        };
        add(L"projectId", english ? L"Project" : L"项目");
        if (usage)
            add(L"taskId", english ? L"Task" : L"任务");
        add(L"agent", L"Agent");
        if (usage)
        {
            add(L"model", english ? L"Model" : L"模型");
            add(L"provider", english ? L"Provider channel" : L"服务商渠道");
            add(L"repair", english ? L"Run type" : L"运行类型");
        }
        else
            add(L"status", english ? L"Status" : L"状态");
        C::ScrollViewer scroll;
        scroll.MaxHeight(std::clamp(root.ActualHeight() - 230., 140., 490.));
        scroll.Content(body);
        dialog.Content(scroll);
        auto result = co_await dialog.ShowAsync();
        if (result != C::ContentDialogResult::None)
        {
            Filters next;
            if (result == C::ContentDialogResult::Primary)
                for (auto const &[key, box] : fields)
                    if (box.SelectedIndex() > 0)
                        next[key] = wstring(unbox_value<hstring>(box.SelectedItem().as<C::ComboBoxItem>().Tag()));
            current = std::move(next);
            if (usage)
                drawUsage();
            else
                drawOverview();
        }
    }
    catch (...)
    {
        actionError(L"OPERATION_FAILED");
    }
    dialogOpen = false;
}
#include "Inbox.inl"
void drawOverview()
{
    bool mail = filterMode == L"Inbox";
    show(L"Stats", !mail);
    show(L"InboxStats", mail);
    show(L"InboxFilters", mail);
    show(L"OverviewFilters", !mail);
    show(L"TaskFilters", !mail);
    text(L"OverviewTitle", mail ? (english ? L"Inbox" : L"收件箱") : (english ? L"Overview" : L"总览"));
    text(L"OverviewIntro", mail ? (english ? L"Across all projects. Each task is counted once." : L"汇总所有项目的待办，同一任务只计一次。") :
        (english ? L"Track progress across projects and see what needs your attention." : L"查看所有项目的进展，优先处理需要你确认的事项。"));
    filterLabel(false);
    group(filterMode, {L"AllTasks", L"ActiveFilter", L"Pending", L"Finished", L"Archived"});
    mark(L"Board", board);
    mark(L"Rows", !board);
    auto rows = stack(L"OverviewRows");
    rows.Children().Clear();
    static constexpr std::array modes{L"Pending", L"ActiveFilter", L"Finished", L"Archived"};
    bool all = filterMode == L"AllTasks";
    for (int i = 0; i < 4; i++)
        stack(hstring(L"Lane" + std::to_wstring(i))).Children().Clear();
    int counts[4] = {}, total = 0;
    if (mail)
        total = drawInbox(board ? stack(L"Lane0") : rows);
    else for (auto v : tasks)
    {
        auto t = v.GetObject();
        if (!matchesFilters(t,taskFilters)) continue;
        auto state = get(t, L"status"), id = get(t, L"id");
        bool archived = t.GetNamedBoolean(L"archived");
        int lane = taskLane(t);
        counts[lane]++;
        if (all ? archived : filterMode != modes[lane])
            continue;
        auto b = tile(L"OverviewTask" + std::to_wstring(total++), get(t, L"title"),
                      projectName(get(t, L"projectId")) + L"    " + taskLabel(t), [this, id] { openTask(id); });
        auto copy = b.Content().as<C::StackPanel>();
        auto stateLabel = copy.Children().GetAt(1).as<C::TextBlock>();
        if (state == L"waiting_approval")
        {
            for (auto item : t.GetNamedArray(L"approvals"))
            {
                auto request = item.GetObject();
                if (request.HasKey(L"decision"))
                    continue;
                auto summary = note(approvalTitle(request), 13);
                summary.MaxLines(2);
                summary.TextTrimming(X::TextTrimming::CharacterEllipsis);
                copy.Children().Append(summary);
                break;
            }
        }
        stateLabel.Foreground(tone(t.HasKey(L"cleanedAt") ? L"History" : state == L"check_failed" || state == L"failed" ? L"FailColor"
                                   : lane == 2                                    ? L"PassColor"
                                   : lane == 0                                    ? L"BlueBrush"
                                                                                  : L"History"));
        if (!board)
        {
            b.BorderThickness({0, 0, 0, 1});
            b.CornerRadius({0, 0, 0, 0});
        }
        b.ContextFlyout(taskMenu(t));
        if (board)
            stack(hstring(L"Lane" + std::to_wstring(lane))).Children().Append(b);
        else
            rows.Children().Append(b);
    }
    for (int i = 0; i < 4; i++)
    {
        auto index = std::to_wstring(i);
        auto target = modes[i];
        text(hstring(L"Metric" + index), std::to_wstring(counts[i]));
        auto tile = button(hstring(L"Stat" + index));
        auto label = X::Automation::AutomationProperties::GetName(button(target));
        X::Automation::AutomationProperties::SetName(tile, label + L" " + to_hstring(counts[i]));
        if (filterMode == target)
            tile.Background(control<C::Border>(L"ActiveBrush").Background());
        else
            tile.Background(control<C::Border>(L"Composer").Background());
        tile.BorderBrush(filterMode == target ? tone(L"BlueBrush")
                                              : control<C::Border>(L"RightPane").BorderBrush());
        if (i == 3)
            text(L"LaneArchived", label.c_str());
        text(hstring(L"LaneCount" + index), std::to_wstring(mail && !i ? total : counts[i]));
    }
    auto kanban = control<C::Grid>(L"Kanban");
    kanban.ColumnDefinitions().Clear();
    kanban.RowDefinitions().Clear();
    kanban.RowSpacing(12);
    int pos = 0;
    for (int i = 0; i < 4; ++i)
    {
        auto index = std::to_wstring(i);
        bool visible = mail ? i == 0 : all ? i != 3 : filterMode == modes[i];
        show(hstring(L"Column" + index), visible);
        if (!visible)
            continue;
        if (pageSize == 2 || !pos)
            kanban.ColumnDefinitions().Append(C::ColumnDefinition());
        if (pageSize != 2 || !pos)
        {
            C::RowDefinition r;
            r.Height({1, X::GridUnitType::Auto});
            kanban.RowDefinitions().Append(r);
        }
        auto col = stack(hstring(L"Column" + index));
        C::Grid::SetColumn(col, pageSize == 2 ? pos : 0);
        C::Grid::SetRow(col, pageSize == 2 ? 0 : pos);
        ++pos;
        auto lane = stack(hstring(L"Lane" + index));
        if (board && total && !lane.Children().Size())
            lane.Children().Append(note(english ? L"No tasks yet" : L"暂无任务", 13, true));
    }
    show(L"OverviewRows", !board && total);
    show(L"Kanban", board && total);
    show(L"OverviewEmpty", !total);
    text(L"LanePending", mail ? inboxLabel(inboxCategory) : (english ? L"Pending"s : L"待处理"s));
    if (mail) {
        bool filtered = inboxCategory != L"all";
        text(L"OverviewEmptyTitle", filtered ? (english ? L"No tasks in this category" : L"当前分类没有任务") :
            (english ? L"All caught up" : L"已处理完所有待办"));
        text(L"EmptyHint", filtered ? (english ? L"See the other categories for more tasks." : L"切换分类查看其他任务。") :
            (english ? L"New requests and alerts will appear here." : L"新的审批、验收和提醒会显示在这里。"));
        button(L"EmptyAction").Content(box_value(hstring(filtered ? (english ? L"All requests" : L"查看全部待办") :
            (english ? L"Show all tasks" : L"查看全部任务"))));
        return;
    }
    bool reset = filterMode != L"AllTasks" || !taskFilters.empty();
    button(L"EmptyAction")
        .Content(box_value(hstring(reset ? (english ? L"Show all tasks" : L"查看全部任务")
                                         : (english ? L"New session" : L"新建会话"))));
    text(L"EmptyHint",
         reset ? (english ? L"Choose another filter to see more tasks." : L"可以切换筛选条件查看其他任务。")
               : (english ? L"Start a session to track your work here."
                          : L"创建会话后，可以在这里跟踪任务进度。"));
    text(L"OverviewEmptyTitle", filterMode == L"Pending"
                                    ? (english ? L"All caught up" : L"已处理完所有待办")
                                    : (english ? L"No tasks here yet" : L"这里还没有任务"));
}
wstring fileSource = L"FilesAll";
void drawFiles()
{
    group(fileSource, {L"FilesAll", L"FilesChanges", L"FilesLocal"});
    auto list = stack(L"RecentFiles").Children();
    list.Clear();
    auto add = [&](wstring key, wstring name, wstring subtitle, bool local, std::function<void()> click) {
        auto b = tile(key, name, subtitle, click);
        auto copy = b.Content().as<C::StackPanel>();
        b.Content(nullptr);
        C::Grid row;
        row.ColumnSpacing(14);
        for (int j = 0; j < 3; j++)
        {
            C::ColumnDefinition def;
            def.Width({1, j == 1 ? X::GridUnitType::Star : X::GridUnitType::Auto});
            row.ColumnDefinitions().Append(def);
        }
        C::FontIcon icon;
        icon.Glyph(local ? L"\uE8A5" : L"\uE943");
        icon.Foreground(tone(local ? L"BlueBrush" : L"PassColor"));
        icon.FontSize(19);
        row.Children().Append(icon);
        C::Grid::SetColumn(copy, 1);
        row.Children().Append(copy);
        C::FontIcon arrow;
        arrow.Glyph(L"\uE76C");
        arrow.FontSize(12);
        arrow.Foreground(tone(L"History"));
        C::Grid::SetColumn(arrow, 2);
        row.Children().Append(arrow);
        b.Content(row);
        b.BorderThickness({0, 0, 0, 1});
        b.CornerRadius({0, 0, 0, 0});
        b.Padding({8, 12, 8, 12});
        X::Automation::AutomationProperties::SetName(b, name + L"  " + subtitle);
        list.Append(b);
    };
    if (fileSource != L"FilesChanges")
        for (auto const &p : imported)
            add(L"Imported" + std::to_wstring(list.Size()), fs::path(p).filename().wstring(),
                (english ? L"Local file · View path" : L"本机文件 · 查看路径"), true,
                [this, p] { showLocalPath(p); });
    int index = 0;
    if (fileSource != L"FilesLocal")
        for (auto v : tasks)
        {
            auto t = v.GetObject();
            auto reports = t.GetNamedArray(L"reports");
            if (!reports.Size())
                continue;
            auto id = get(t, L"id");
            for (auto f : reports.GetAt(reports.Size() - 1).GetObject().GetNamedArray(L"files"))
            {
                auto entry = wstring(f.GetString());
                auto path = changes::reportPath(entry);
                auto status = entry.starts_with(L"? ")    ? (english ? L"Untracked" : L"未跟踪")
                              : entry.starts_with(L"D\t") ? (english ? L"Deleted" : L"已删除")
                              : entry.starts_with(L"A\t") ? (english ? L"Added" : L"已添加")
                              : entry.starts_with(L"R")   ? (english ? L"Renamed" : L"已重命名")
                                                          : (english ? L"Changed" : L"已变更");
                add(L"ArtifactFile" + std::to_wstring(index++), path,
                    get(t, L"title") + L"  ·  " + status + (english ? L"    View changes" : L"    查看变更"),
                    false, [this, id, path, snapshot = get(reports.GetAt(reports.Size() - 1).GetObject(), L"snapshotId")] {
                        openTask(id);
                        openDiffFile(id, path, snapshot);
                    });
            }
        }
    show(L"NoFiles", !list.Size());
    show(L"RecentFiles", !!list.Size());
    text(L"NoFilesText",
         fileSource == L"FilesLocal"
             ? (english ? L"Import a local file to view its path here." : L"导入本机文件后，可在这里查看路径。")
         : fileSource == L"FilesChanges"
             ? (english ? L"Changes appear after a task runs checks." : L"任务检查后，变更文件会显示在这里。")
             : (english ? L"Import a file or run task checks to see files here."
                        : L"导入文件或完成任务检查后，文件会显示在这里。"));
}
void editPlan(int i, Plan p)
{
    loadingPlan=true;
    if (i<0 && p.projectId.empty() && project)
    {
        p.projectId = get(project, L"id");
        auto selectedAgent = control<C::ComboBox>(L"Agent");
        if (selectedAgent.SelectedIndex() >= 0)
            p.agent = wstring(unbox_value<hstring>(selectedAgent.SelectedItem()));
        auto route = control<C::ComboBox>(L"ComposerChannel");
        auto index = route.SelectedIndex();
        if (index > 0 && index <= (int)channels.Size() && !demo)
        {
            auto selectedRoute = channels.GetAt(index - 1).GetObject();
            p.provider = get(selectedRoute, L"id");
            p.providerVersion = selectedRoute.GetNamedNumber(L"version");
            p.model = wstring(control<C::ComboBox>(L"ComposerModel").Text());
        }
    }
    editing = i;
    editingPlan = true;
    fillPlanProjects(p.projectId);
    auto agentPicker = control<C::ComboBox>(L"PlanAgent");
    agentPicker.Items().Clear();
    int selectedAgentIndex = -1;
    for (auto value : installed)
    {
        auto info = value.GetObject();
        auto id = get(info, L"id");
        if ((id!=L"codex" && id!=L"claude") || !info.GetNamedBoolean(L"available", false)) continue;
        C::ComboBoxItem item;
        auto label = get(info, L"name");
        item.Content(box_value(hstring(label.empty() ? id : label)));
        item.Tag(box_value(hstring(id)));
        agentPicker.Items().Append(item);
        if (id == p.agent) selectedAgentIndex = (int)agentPicker.Items().Size() - 1;
    }
    if (!p.agent.empty() && selectedAgentIndex < 0)
    {
        C::ComboBoxItem item;
        item.Content(box_value(hstring((english ? L"Unavailable Agent · "s : L"未检测到 Agent · "s) + p.agent)));
        item.Tag(box_value(hstring(p.agent)));
        agentPicker.Items().Append(item);
        selectedAgentIndex = (int)agentPicker.Items().Size() - 1;
    }
    agentPicker.SelectedIndex(i<0 && selectedAgentIndex<0 && agentPicker.Items().Size()?0:selectedAgentIndex);
    agentPicker.PlaceholderText(agentPicker.Items().Size() ? (english?L"Select agent":L"选择智能体") :
                                                     (english?L"None found":L"未检测到"));
    agentPicker.IsEnabled(agentPicker.Items().Size()>0);
    using Names=X::Automation::AutomationProperties;
    Names::SetName(agentPicker,english?L"Agent":L"智能体");
    Names::SetName(control<C::ComboBox>(L"PlanChannel"),english?L"Provider channel":L"服务商渠道");
    Names::SetName(control<C::ComboBox>(L"PlanModel"),english?L"Model":L"模型");
    Names::SetName(control<C::ComboBox>(L"PlanPermission"),english?L"Session permissions":L"会话权限模式");
    Names::SetName(control<C::ComboBox>(L"PlanTimeout"),english?L"Time limit":L"时间限制");
    Names::SetName(control<C::ComboBox>(L"PlanKeep"),english?L"Sessions to keep":L"保留的运行会话");
    Names::SetName(control<C::ToggleSwitch>(L"PlanNetwork"),english?L"Network access":L"使用网络");
    Names::SetName(control<C::ToggleSwitch>(L"PlanChildren"),english?L"Allow subagents":L"允许派生子会话");
    Names::SetName(control<C::TextBox>(L"PlanTime"),english?L"Time":L"时间");
    Names::SetName(control<C::TextBox>(L"PlanInterval"),english?L"Interval in minutes":L"间隔分钟数");
    Names::SetName(control<C::TextBox>(L"PlanCron"),english?L"Cron expression":L"Cron 表达式");
    Names::SetName(control<C::CalendarDatePicker>(L"PlanDate"),english?L"Date":L"日期");
    fillPlanChannels(p.provider,p.providerVersion,p.model);
    syncPlanPermission(p.allowChannel);
    control<C::TextBox>(L"PlanName").Text(p.title);
    control<C::TextBox>(L"PlanGoal").Text(p.goal);
    control<C::TextBox>(L"PlanTime").Text(p.time);
    planType=p.scheduleType;
    planMask=p.weekMask;
    planRoots=p.roots;
    auto date=control<C::CalendarDatePicker>(L"PlanDate");
    auto now=winrt::clock::now();
    if (validPlanDate(p.date))
    {
        SYSTEMTIME local{},utc{};
        local.wYear=(WORD)std::stoi(p.date.substr(0,4));
        local.wMonth=(WORD)std::stoi(p.date.substr(5,2));
        local.wDay=(WORD)std::stoi(p.date.substr(8,2));
        local.wHour=12;
        FILETIME ft{};
        if (TzSpecificLocalTimeToSystemTime(nullptr,&local,&utc) && SystemTimeToFileTime(&utc,&ft))
            now=winrt::clock::from_file_time(ft);
    }
    else now+=std::chrono::hours(24);
    date.Date(now);
    control<C::TextBox>(L"PlanInterval").Text(std::to_wstring(p.intervalMinutes));
    control<C::TextBox>(L"PlanCron").Text(p.cron.empty()?L"0 9 * * 1-5"s:p.cron);
    for(int k=0;k<3;++k)
        control<C::RadioButton>(hstring(L"PlanScope"+std::to_wstring(k))).IsChecked(k==p.scope);
    auto mode=control<C::ComboBox>(L"PlanPermission");
    mode.Items().Clear();
    for(auto label: english ? std::array{L"Use scope above",L"Read only",L"Edit project",L"Edit and run commands"} :
                              std::array{L"遵循上方权限范围",L"只读",L"编辑项目",L"编辑并运行命令"})
        mode.Items().Append(box_value(hstring(label)));
    mode.SelectedIndex(p.mode);
    control<C::ToggleSwitch>(L"PlanNetwork").IsOn(p.network);
    control<C::ToggleSwitch>(L"PlanChildren").IsOn(p.children);
    fillPlanLimit(L"PlanTimeout",i<0?3600:p.timeoutSeconds,{0,300,900,1800,3600,7200,14400,28800,86400});
    fillPlanLimit(L"PlanKeep",p.keep,{0,1,5,10,25,50,100,200});
    control<C::CheckBox>(L"PlanEnabled").IsChecked(p.enabled);
    drawPlanRoots();
    syncPlanScheduleFields();
    show(L"PlanError",false);
    planDirty=i<0;
    loadingPlan=false;
    planStatus();
    planHistoryKey.clear();
    drawPlans();
    control<C::ScrollViewer>(L"ScheduleView").ChangeView(nullptr, 0.0, nullptr, true);
    control<C::TextBox>(L"PlanName").Focus(X::FocusState::Programmatic);
}
int planDay = -1;
bool editingPlan = false;
bool planIncludesWeekday(Plan const &p, int day)
{
    if (p.scheduleType == 2) return true;
    if (p.scheduleType == 3) return (p.weekMask & (1u << day)) != 0;
    using namespace std::chrono;
    SYSTEMTIME local{};
    GetLocalTime(&local);
    auto today = sys_days{year{local.wYear}/local.wMonth/local.wDay};
    auto next = today + days{(day + 7 - int((local.wDayOfWeek+6)%7))%7};
    if (p.scheduleType == 0) return p.date == schedule::dateString(year_month_day{next});
    if (p.scheduleType == 1) return true;
    schedule::Cron c;
    auto d = year_month_day{next};
    return c.parse(p.cron) && c.date(unsigned(d.day()),unsigned(d.month()),(day+1)%7);
}
wstring planFrequency(Plan const &p)
{
    if (p.scheduleType == 0) return (english ? L"Once · "s : L"一次 · "s) + p.date;
    if (p.scheduleType == 1) return (english ? L"Every "s : L"每隔 "s) + std::to_wstring(p.intervalMinutes) +
        (english ? L" minutes" : L" 分钟");
    if (p.scheduleType == 2) return english ? L"Daily" : L"每天";
    if (p.scheduleType == 4) return L"Cron · " + p.cron;
    auto days = english ? std::array{L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat", L"Sun"}
                        : std::array{L"一", L"二", L"三", L"四", L"五", L"六", L"日"};
    wstring value = english ? L"Weekly · " : L"每周 ";
    for (int day = 0; day < 7; ++day)
        if (p.weekMask & (1u << day)) value += wstring(days[day]) + L" ";
    return value;
}
#include "ScheduleEditor.inl"
void drawPlans()
{
    showLocalStatus(true);
    if (editingPlan) drawPlanHistory();
    auto list = stack(L"PlanList").Children();
    list.Clear();
    if (plans.empty())
        planDay = -1;
    show(L"ScheduleHeading",!editingPlan);
    show(L"WeekPreview", !editingPlan && !plans.empty());
    show(L"EmptyPlan", !editingPlan && plans.empty());
    show(L"PlanList", !editingPlan && !plans.empty());
    show(L"AddPlan", !editingPlan);
    show(L"PlanEditor", editingPlan);
    show(L"ExamplesTitle", !editingPlan);
    show(L"PlanExamples", !editingPlan);
    if (editingPlan || plans.empty())
        return;
    auto days = english ? std::array{L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat", L"Sun"}
                        : std::array{L"周一", L"周二", L"周三", L"周四", L"周五", L"周六", L"周日"};
    std::array<int, 7> totals{};
    std::vector<int> order;
    for (int i = 0; i < (int)plans.size(); i++)
    {
        for (int d = 0; d < 7; d++)
            if (planIncludesWeekday(plans[i], d))
                ++totals[d];
        if (planDay < 0 || planIncludesWeekday(plans[i], planDay))
            order.push_back(i);
    }
    std::stable_sort(order.begin(), order.end(),
                     [this](int a, int b) { return plans[a].time < plans[b].time; });
    for (int d = 0; d < 7; d++)
    {
        auto suffix = std::to_wstring(d);
        auto id = hstring(L"WeekDay" + suffix);
        mark(id, planDay == d);
        text(hstring(L"WeekName" + suffix), days[d]);
        text(hstring(L"WeekCount" + suffix), std::to_wstring(totals[d]));
        X::Automation::AutomationProperties::SetName(button(id), wstring(days[d]) + L" " +
                                                                     std::to_wstring(totals[d]) +
                                                                     (english ? L" drafts" : L" 份草稿"));
        X::Automation::AutomationProperties::SetItemStatus(
            button(id), planDay == d ? (english ? L"Selected" : L"已选中") : L"");
    }
    show(L"WeekReset", planDay >= 0);
    if (order.empty())
        list.Append(note(english ? L"No drafts on this day. Choose a different day or show all."
                                 : L"这一天没有草稿。可以切换日期或查看全部。",
                         14, true));
    for (int i : order)
    {
        auto p = plans[i];
        auto freq = planFrequency(p);
        if (p.scheduleType != 1 && p.scheduleType != 4) freq += L"   " + p.time;
        C::Grid row;
        auto b = tile(L"EditPlan" + std::to_wstring(i), p.title, p.goal, [this, i] { if (i < (int)plans.size()) editPlan(i, plans[i]); });
        auto copy = b.Content().as<C::StackPanel>();
        auto desc = copy.Children().GetAt(1).as<C::TextBlock>();
        desc.MaxLines(2);
        desc.TextTrimming(X::TextTrimming::CharacterEllipsis);
        auto when = note(freq +
                         (p.enabled ? (english ? L"     Enabled" : L"     已启用")
                                    : (english ? L"     Paused" : L"     已暂停")), 13);
        when.Foreground(tone(L"BlueBrush"));
        copy.Children().InsertAt(0, when);
        auto next = schedule::nextMinute(p, std::time(nullptr));
        if (!next.empty()) copy.Children().Append(note((english ? L"Next · " : L"下次运行 · ") + next,13,true));
        auto result = planResult(p);
        if (!result.empty()) copy.Children().Append(note(result,13,true));
        X::Automation::AutomationProperties::SetName(b, p.title + L" " + freq +
            (p.enabled ? (english ? L" Enabled" : L" 已启用") : (english ? L" Paused" : L" 已暂停")) +
            (next.empty() ? L""s : (english ? L" Next · " : L" 下次运行 · ") + next) +
            (result.empty() ? L""s : L" · " + result));
        b.Margin({0, 0, 82, 0});
        row.Children().Append(b);
        C::Button del;
        del.Style(button(L"CancelPlan").Style());
        X::Automation::AutomationProperties::SetAutomationId(del, L"RemovePlan" + std::to_wstring(i));
        del.Content(box_value(hstring(english ? L"Remove" : L"移除")));
        del.HorizontalAlignment(X::HorizontalAlignment::Right);
        del.Click([this, i](auto &&, auto &&) { removePlan(i); });
        row.Children().Append(del);
        list.Append(row);
    }
}
wstring renderedCatalog;
std::map<int, C::Button> stars, templateCards;
void toggleFavorite(int i)
{
    auto next = favorites;
    if (!next.erase(i))
        next.insert(i);
    if (!writeLocalList(false, [&](JsonArray const &items) {
            for (auto index : next)
                items.Append(JsonValue::CreateStringValue(zhCatalog.at(index).id));
        }))
        return;
    favorites.swap(next);
    if (category == L"Saved" && detail == i && !favorites.contains(i))
        detail = -1;
    drawCatalog();
}
void drawCatalog()
{
    showLocalStatus(false);
    auto const &catalog = english ? enCatalog : zhCatalog;
    group(category, {L"Discover", L"Dev", L"Design", L"Writing", L"Saved"});
    show(L"MarketDetail", detail >= 0);
    if (detail >= 0)
    {
        auto &m = catalog[detail];
        text(L"ItemTitle", m.title);
        text(L"ItemDescription", m.summary);
        text(L"ItemPrompt", m.prompt);
        auto verb =
            favorites.contains(detail) ? (english ? L"Unsave" : L"取消收藏") : (english ? L"Save" : L"收藏");
        button(L"Favorite").Content(box_value(hstring(verb)));
        X::Automation::AutomationProperties::SetName(button(L"Favorite"), verb);
        C::ToolTipService::SetToolTip(button(L"Favorite"), box_value(hstring(verb)));
    }
    auto list = stack(L"MarketList").Children();
    wstring q = control<C::TextBox>(L"MarketSearch").Text().c_str();
    int columns = pageSize == 2 ? 2 : 1;
    std::vector<int> matches;
    wstring layoutKey = category + std::to_wstring(columns) + std::to_wstring(english) +
                        std::to_wstring((int)root.ActualTheme());
    for (int i = 0; i < (int)catalog.size(); i++)
    {
        auto &m = catalog[i];
        if (category == L"Saved" ? !favorites.contains(i) : category != L"Discover" && category != m.group)
            continue;
        if (!q.empty() &&
            FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMSTART | NORM_IGNORECASE,
                            (m.title + m.summary).c_str(), -1, q.c_str(), -1, nullptr, nullptr, nullptr, 0) < 0)
            continue;
        matches.push_back(i);
        layoutKey += L"/" + std::to_wstring(i) + (favorites.contains(i) ? L"*" : L"");
    }
    text(L"ResultsTitle", (english ? L"Templates  "s : L"模板  "s) + std::to_wstring(matches.size()));
    text(L"SavedCount", (english ? L"Saved  "s : L"已收藏  "s) + std::to_wstring(favorites.size()));
    show(L"NoTemplates", matches.empty());
    show(L"MarketList", !matches.empty());
    bool emptySaved = category == L"Saved" && favorites.empty();
    control<C::FontIcon>(L"BlankSymbol").Glyph(emptySaved ? L"\uE734" : L"\uE721");
    text(L"BlankTitle", emptySaved ? (english ? L"No saved templates" : L"暂无收藏的模板")
                                   : (english ? L"No matching templates" : L"没有找到相关模板"));
    auto resetLabel = english ? L"Browse all templates" : L"浏览全部模板";
    button(L"ResetMarket").Content(box_value(hstring(resetLabel)));
    auto markPreview = [&](int index, C::Button const &card) {
        card.BorderBrush(index == detail ? tone(L"BlueBrush") : control<C::Border>(L"RightPane").BorderBrush());
        X::Automation::AutomationProperties::SetItemStatus(card, index == detail ? (english ? L"Preview" : L"预览中") : L"");
    };
    if (renderedCatalog == layoutKey)
    {
        for (auto const &[index, card] : templateCards)
            markPreview(index, card);
        return;
    }
    renderedCatalog = layoutKey;
    stars.clear();
    templateCards.clear();
    list.Clear();
    int n = 0;
    C::Grid row{nullptr};
    for (auto i : matches)
    {
        auto &m = catalog[i];
        if (n % columns == 0)
        {
            row = C::Grid();
            row.ColumnSpacing(14);
            for (int k = 0; k < columns; k++)
                row.ColumnDefinitions().Append(C::ColumnDefinition());
            list.Append(row);
        }
        auto b = tile(L"Template" + std::to_wstring(i), m.title, m.summary, [this, i] {
            detail = i;
            drawCatalog();
            reveal(stack(L"MarketDetail"));
            button(L"ApplyTemplate").Focus(X::FocusState::Programmatic);
            control<C::ScrollViewer>(L"MarketView").ChangeView(nullptr, 0.0, nullptr, true);
        });
        templateCards.insert_or_assign(i, b);
        static constexpr wchar_t const *symbols[] = {L"\uE943", L"\uE9D5", L"\uE7F4", L"\uE790",
                                                     L"\uE82D", L"\uE8AB", L"\uE8FD", L"\uE776"};
        // Category is stable when the template list is filtered or translated.
        auto accent = tone(m.group == L"Dev" ? L"BlueBrush" : m.group == L"Design" ? L"PassColor" : L"WritingInk");
        C::Grid content;
        content.ColumnSpacing(15);
        for (int col = 0; col < 2; ++col)
        {
            C::ColumnDefinition def;
            def.Width({1, col == 1 ? X::GridUnitType::Star : X::GridUnitType::Auto});
            content.ColumnDefinitions().Append(def);
        }
        C::Border badge;
        badge.Width(44);
        badge.Height(44);
        badge.CornerRadius({12, 12, 12, 12});
        C::Grid stamp;
        C::Border tint;
        tint.Background(accent);
        tint.Opacity(0.12);
        tint.CornerRadius(badge.CornerRadius());
        stamp.Children().Append(tint);
        C::FontIcon icon;
        icon.Glyph(symbols[i % std::size(symbols)]);
        icon.FontSize(21);
        icon.Foreground(accent);
        stamp.Children().Append(icon);
        badge.Child(stamp);
        content.Children().Append(badge);
        auto copy = b.Content().as<C::StackPanel>();
        b.Content(nullptr);
        copy.VerticalAlignment(X::VerticalAlignment::Center);
        C::Grid::SetColumn(copy, 1);
        content.Children().Append(copy);
        b.Content(content);
        b.CornerRadius({14, 14, 14, 14});
        b.Padding({16, 17, 53, 17});
        b.VerticalAlignment(X::VerticalAlignment::Stretch);
        b.MinHeight(86);
        markPreview(i, b);
        X::Automation::AutomationProperties::SetName(b, m.title + L" · " + m.summary);
        C::Grid cell;
        cell.Children().Append(b);
        C::Button star;
        star.Style(button(L"Theme").Style());
        star.Margin({0, 0, 10, 0});
        star.HorizontalAlignment(X::HorizontalAlignment::Right);
        X::Automation::AutomationProperties::SetAutomationId(star, L"SaveTemplate" + std::to_wstring(i));
        C::FontIcon iconStar;
        iconStar.Glyph(favorites.contains(i) ? L"\uE735" : L"\uE734");
        iconStar.FontSize(17);
        iconStar.Foreground(tone(favorites.contains(i) ? L"BlueBrush" : L"History"));
        star.Content(iconStar);
        auto verb =
            favorites.contains(i) ? (english ? L"Unsave " : L"取消收藏 ") : (english ? L"Save " : L"收藏 ");
        X::Automation::AutomationProperties::SetName(star, verb + m.title);
        C::ToolTipService::SetToolTip(star, box_value(hstring(verb + m.title)));
        star.Click([this, i](auto &&, auto &&) {
            toggleFavorite(i);
            auto found = stars.find(i);
            if (found != stars.end())
                found->second.Focus(X::FocusState::Programmatic);
            else
                button(L"Saved").Focus(X::FocusState::Programmatic);
        });
        stars.insert_or_assign(i, star);
        cell.Children().Append(star);
        C::Grid::SetColumn(cell, n++ % columns);
        row.Children().Append(cell);
    }
}

// Group entries using the local calendar, including days with a daylight-saving transition.
static long long localDay(SYSTEMTIME t)
{
    t.wHour = t.wMinute = t.wSecond = t.wMilliseconds = 0;
    FILETIME f{};
    SystemTimeToFileTime(&t, &f);
    ULARGE_INTEGER n{};
    n.LowPart = f.dwLowDateTime;
    n.HighPart = f.dwHighDateTime;
    return n.QuadPart / 864000000000ULL;
}
static wstring dateLabel(long long day)
{
    ULARGE_INTEGER raw{};
    raw.QuadPart = day * 864000000000ULL;
    FILETIME file{raw.LowPart, raw.HighPart};
    SYSTEMTIME t{};
    FileTimeToSystemTime(&file, &t);
    return std::to_wstring(t.wMonth) + L"/" + std::to_wstring(t.wDay);
}
wstring usageCell(wstring value)
{
    if (!value.empty() && wstring(L"=+-@\t\r\n").find(value.front()) != wstring::npos) value.insert(0,1,L'\'');
    wstring cell = L"\"";
    for (auto c : value)
    {
        if(c == L'"') cell += c;
        cell += c;
    }
    return cell + L"\"";
}
#include "Usage.inl"

wstring pref = L"Pref0";
JsonObject spending{nullptr};
wstring spendingTask;
bool limitsSaved = false;
bool checkLimits()
{
    auto cap = wstring(control<C::TextBox>(L"Cap").Text());
    auto seconds = wstring(control<C::TextBox>(L"Seconds").Text());
    auto rates = wstring(control<C::TextBox>(L"Rates").Text());
    auto day = wstring(control<C::TextBox>(L"DayCap").Text());
    auto month = wstring(control<C::TextBox>(L"MonthCap").Text());
    auto micros = limits::amount(cap), time = limits::amount(seconds);
    bool priced = demo || (selected && selected.HasKey(L"price")) || limits::ratesReady(rates);
    // Keep an existing draft editable when the user clears pricing to set only a time limit.
    control<C::TextBox>(L"Cap").IsEnabled(priced || !cap.empty());
    control<C::TextBox>(L"DayCap").IsEnabled(priced || !day.empty());
    control<C::TextBox>(L"MonthCap").IsEnabled(priced || !month.empty());
    bool dirty = !cap.empty() || !day.empty() || !month.empty() || !seconds.empty() || !rates.empty();
    wstring warning;
    if (!rates.empty() && !limits::ratesReady(rates))
        warning = english ? L"Enter four non-negative integer rates separated by commas."
                          : L"请用英文逗号分隔四个非负整数单价。";
    else if ((!cap.empty() && (!priced || micros <= 0)) ||
             (!day.empty() && (!priced || limits::amount(day) <= 0)) ||
             (!month.empty() && (!priced || limits::amount(month) <= 0)))
        warning = !priced ? (english ? L"Set the four rates first." : L"请先填写四项单价。")
                          : (english ? L"Enter a positive whole number in microdollars."
                                     : L"预算请填写正整数，单位为微美元。");
    else if (!seconds.empty() && (time < 1 || time > 86400))
        warning = english ? L"Choose a time limit from 1 to 86,400 seconds."
                          : L"单次运行时限请填写 1 到 86400 之间的整数。";
    bool valid = warning.empty();
    button(L"Budget").IsEnabled(selected && ready && dirty && valid);
    if (valid && !cap.empty())
        warning = (english ? L"New soft budget   "s : L"新软预算   "s) + limits::usd(micros);
    if (valid && !day.empty())
        warning += (english ? L"  Project/day "s : L"  项目每日 "s) + limits::usd(limits::amount(day));
    if (valid && !month.empty())
        warning += (english ? L"  Account/month "s : L"  账户每月 "s) + limits::usd(limits::amount(month));
    if (valid && (!day.empty() || !month.empty()))
        warning += english ? L"\nShared limits can stop other active tasks." : L"\n共享预算达到上限时，其他相关任务也会停止。";
    if (!dirty && limitsSaved)
        warning = english ? L"Limits saved" : L"预算设置已保存";
    show(L"LimitFeedback", !warning.empty());
    text(L"LimitFeedback", warning);
    control<C::TextBlock>(L"LimitFeedback")
        .Foreground(tone(!valid  ? L"FailColor"
                         : dirty ? L"BlueBrush"
                                 : L"PassColor"));
    text(L"LimitNote",
         !priced ? (english ? L"Add pricing to enable a monetary budget. Time limits are available now."
                            : L"填写单价后可设置金额预算。当前可设置运行时限。")
                 : (english ? L"Blank fields keep existing limits. Actual costs may exceed this soft budget."
                            : L"留空保留原设置。实际费用可能超出软预算。"));
    return selected && ready && dirty && valid;
}
void drawLimits()
{
    show(L"BudgetAdvice", !selected);
    text(L"BudgetAdvice",
         english ? L"Open a task to edit its name and limits." : L"请先打开一个任务，再修改名称和预算。");
    if (!selected)
        return;
    auto current = selected.GetNamedObject(L"limits", JsonObject());
    auto cap = (long long)current.GetNamedNumber(L"task", 0),
         seconds = (long long)current.GetNamedNumber(L"seconds", 0);
    bool loaded = spendingTask == sessionId();
    bool known = loaded && spending && spending.GetNamedValue(L"micros").ValueType() == JsonValueType::Number;
    auto spent = known ? (long long)spending.GetNamedNumber(L"micros") : 0;
    bool incomplete = loaded && spending && spending.GetNamedNumber(L"missing") > 0;
    text(L"SpendTitle", demo ? (english ? L"Simulated task cost" : L"当前任务费用（模拟）")
                             : (english ? L"Known task cost" : L"当前任务已知费用"));
    text(L"SpendValue", known        ? limits::usd(spent)
                        : !loaded    ? (english ? L"Loading…" : L"读取中…")
                        : !spending  ? (english ? L"Cost unavailable" : L"费用暂不可用")
                        : incomplete ? (english ? L"Unknown cost" : L"费用未知")
                                     : (english ? L"No usage yet" : L"暂无用量"));
    auto pct = cap ? 100.0 * spent / cap : 0.;
    show(L"SpendProgress", known && cap);
    auto progress = control<C::ProgressBar>(L"SpendProgress");
    progress.Value(std::min(100., pct));
    auto brush = tone(pct >= 100 ? L"FailColor" : L"BlueBrush");
    progress.Foreground(brush);
    control<C::TextBlock>(L"SpendPercent").Foreground(brush);
    text(L"SpendPercent", known && cap ? std::to_wstring((long long)pct) + L"%" : L"");
    auto unset = english ? L"Unset"s : L"未设置"s;
    wstring info = (english ? L"Soft budget   " : L"软预算   ") + (cap ? limits::usd(cap) : unset) +
                   (english ? L"       Time limit   " : L"       单次时限   ") +
                   (seconds ? std::to_wstring(seconds) + L" s" : unset);
    if (loaded && spending && spending.HasKey(L"sharedLimits"))
    {
        auto shared = spending.GetNamedObject(L"sharedLimits");
        if (shared.HasKey(L"day"))
            info += (english ? L"\nProject/day   "s : L"\n项目每日   "s) + limits::usd((long long)shared.GetNamedNumber(L"day"));
        if (shared.HasKey(L"month"))
            info += (english ? L"\nAccount/month   "s : L"\n账户每月   "s) + limits::usd((long long)shared.GetNamedNumber(L"month"));
    }
    if (incomplete)
        info += english ? L"\nSome usage is unpriced." : L"\n部分用量没有价格，预算覆盖不完整。";
    text(L"SpendLimit", info);
    checkLimits();
}
JsonArray installed;
#include "ProviderEditor.inl"
#include "Channels.inl"
#include "Providers.inl"
#include "General.inl"
#include "Notifications.inl"
void drawSettings()
{
    drawRunLimits();
    group(pref, {L"Pref0", L"Pref1", L"Pref2", L"Pref4", L"Pref3", L"Pref5"});
    show(L"GeneralSection", pref == L"Pref0");
    show(L"NotificationSection", pref == L"Pref5");
    show(L"ProjectSection", pref == L"Pref1");
    show(L"AgentSection", pref == L"Pref2");
    show(L"ProviderSection", pref == L"Pref4");
    show(L"ProviderOverlay", pref == L"Pref4" && channelEditing);
    show(L"TaskSection", pref == L"Pref3");
    if (!demo)
        channelControls();
    drawGeneral();
    drawNotifications();
    auto chosen = root.RequestedTheme() == X::ElementTheme::Default ? L"SetSystem"s
                  : root.RequestedTheme() == X::ElementTheme::Dark  ? L"SetDark"s
                                                                    : L"SetLight"s;
    for (auto id : {L"SetLight", L"SetDark", L"SetSystem"})
    {
        bool active = chosen == id;
        mark(id, active);
        auto b = button(id);
        b.BorderBrush(active ? tone(L"BlueBrush") : control<C::Border>(L"RightPane").BorderBrush());
        show(hstring(wstring(id) + L"Tick"), active);
        X::Automation::AutomationProperties::SetItemStatus(b,
                                                           active ? (english ? L"Selected" : L"已选中") : L"");
    }
    group(wrapCode ? L"WrapOn" : L"WrapOff", {L"WrapOn", L"WrapOff"});
    group(pageMotion ? L"MotionSystem" : L"MotionOff", {L"MotionSystem", L"MotionOff"});
    for (auto id : {wrapCode ? L"WrapOn" : L"WrapOff",
                    pageMotion ? L"MotionSystem" : L"MotionOff"})
    {
        button(id).Background(control<C::Border>(L"Composer").Background());
        button(id).FontWeight(control<C::TextBlock>(L"Title").FontWeight());
    }
    for (auto id : {wrapCode ? L"WrapOff" : L"WrapOn",
                    pageMotion ? L"MotionOff" : L"MotionSystem"})
        button(id).ClearValue(C::Control::FontWeightProperty());
    text(L"ProjectInfo", project ? get(project, L"name") + L"    ·    " + get(project, L"branch")
                                 : (english ? L"No project selected" : L"还未选择项目"));
    show(L"DemoChecks", demo);
    auto path = project && !demo ? get(project, L"root") : L""s;
    text(L"ProjectPath", demo ? (english ? L"Temporary Git repository" : L"临时 Git 仓库") : path);
    show(L"ProjectPath", demo || !path.empty());
    text(L"ProjectAdvice",
         demo ? (english
                     ? L"Each demo runs in its own worktree. Choose the base branch and checks in local mode."
                     : L"每个示例在独立工作目录中运行。正式模式下可选择基准分支和检查命令。")
              : (english ? L"New tasks start from a commit. Local changes stay in your original folder. Checks "
                           L"run project code."
                         : L"新任务从已提交版本创建，原目录未提交的修改不会复制。检查会执行项目中的代码。"));
    auto cards = stack(L"AgentCards").Children();
    cards.Clear();
    JsonObject codex{nullptr};
    int available = 0;
    for (auto item : installed)
    {
        auto a = item.GetObject();
        if (get(a, L"id") == L"codex")
            codex = a;
        bool ok = a.GetNamedBoolean(L"available");
        C::StackPanel row;
        if (ok)
            ++available;
        bool isCodex = get(a, L"id") == L"codex";
        C::Grid entry;
        entry.ColumnSpacing(14);
        entry.BorderBrush(control<C::Border>(L"RightPane").BorderBrush());
        if (cards.Size())
            entry.BorderThickness({0, 1, 0, 0});
        entry.Padding({16, 14, 16, 14});
        for (int col = 0; col < 3; ++col)
        {
            C::ColumnDefinition def;
            if (col != 1)
                def.Width({1, X::GridUnitType::Auto});
            entry.ColumnDefinitions().Append(def);
        }
        C::Border badge;
        badge.Background(control<C::Border>(isCodex ? L"AgentBlue" : L"AgentAmber").Background());
        badge.Width(38);
        badge.Height(38);
        badge.CornerRadius({11, 11, 11, 11});
        C::FontIcon glyph;
        glyph.Glyph(demo ? L"\uE945" : isCodex ? L"\uE756" : L"\uE8BD");
        glyph.FontSize(19);
        glyph.Foreground(tone(isCodex ? L"AgentBlueInk" : L"AgentAmberInk"));
        badge.Child(glyph);
        entry.Children().Append(badge);
        row.Spacing(3);
        row.VerticalAlignment(X::VerticalAlignment::Center);
        auto name = demo ? (english ? L"Offline demo" : L"离线演示") : isCodex ? L"Codex" : L"Claude Code";
        row.Children().Append(note(name, 16));
        auto versionText = get(a, L"version");
        auto detail = demo ? (english ? L"Pricing and writing"s : L"计费与文案示例"s)
                    : !ok ? (english ? L"Select the installed program"s : L"可手动选择已安装的程序"s)
                    : versionText.empty() ? (isCodex ? L"Codex CLI"s : L"Claude Code CLI"s) : versionText;
        row.Children().Append(note(detail, 13, true));
        C::Grid::SetColumn(row, 1);
        entry.Children().Append(row);
        auto state = note(ok ? (english ? L"●  Available" : L"●  可用")
                             : (english ? L"○  Not found" : L"○  未检测到"), 13, true);
        state.VerticalAlignment(X::VerticalAlignment::Center);
        if (ok)
            state.Foreground(tone(L"PassColor"));
        C::Grid::SetColumn(state, 2);
        entry.Children().Append(state);
        cards.Append(entry);
    }
    text(L"AgentCount", (english ? L"Available on this PC  "s : L"本机可用  "s) + std::to_wstring(available));
    bool showCodexAuth = !demo && codex && codex.GetNamedBoolean(L"available", false);
    show(L"CodexAuth", showCodexAuth);
    if (showCodexAuth)
    {
        auto auth = get(codex, L"auth");
        auto status = auth == L"chatgpt" ? (english ? L"●  ChatGPT account connected" : L"●  ChatGPT 账号已连接")
                    : auth == L"api_key" ? (english ? L"●  API key connected" : L"●  API Key 已连接")
                    : auth == L"signed_out" ? (english ? L"○  Not signed in" : L"○  尚未登录")
                    : (english ? L"○  Login status unavailable" : L"○  暂无登录状态");
        text(L"CodexAuthTitle", english ? L"Codex account" : L"Codex 账号");
        text(L"CodexAuthStatus", status);
        control<C::TextBlock>(L"CodexAuthStatus").Foreground(
            tone(auth == L"chatgpt" || auth == L"api_key" ? L"PassColor" : L"History"));
        text(L"CodexAuthHint", english
                                  ? L"Codex CLI manages sign-in and stores your credentials."
                                  : L"由 Codex CLI 管理登录和凭据，工作台不会读取你的密钥。");
        button(L"CodexLogin").Content(box_value(hstring(english ? L"Sign in with ChatGPT" : L"使用 ChatGPT 登录")));
        button(L"CodexApiKeyLogin").Content(box_value(hstring(english ? L"Use API key" : L"使用 API Key 登录")));
        button(L"CodexAuthRefresh").Content(box_value(hstring(english ? L"Refresh" : L"刷新")));
    }
    text(L"ModelAdvice",
         demo ? (english ? L"Demo mode uses no model quota. Start without --demo to configure local tools and "
                           L"provider channels."
                         : L"演示模式不消耗模型额度。正常启动后，可选择本机程序并配置模型渠道。")
              : (english ? L"Manage the local programs that run your tasks and sign in to Codex."
                         : L"管理在这台电脑上执行任务的程序，以及 Codex 的登录方式。"));
    drawProviders();
    drawLimits();
}

void syncPage()
{
    bool workspace = page == L"Workspace";
    show(L"MainPanel", workspace);
    show(L"SettingsFrame", page == L"Options");
    show(L"TaskPrefs", !!selected);
    for (auto n : {L"Overview", L"Artifacts", L"Market", L"Schedule", L"Usage"})
        show(hstring(wstring(n) + L"View"), page == n);
    for (auto n : {L"Split", L"Console", L"Inspector", L"More", L"Branch"})
        show(n, workspace && selected && (!isChat() || wstring(n) == L"More"));
    for (auto n : {L"New", L"Overview", L"Artifacts", L"Schedule", L"Market", L"Usage", L"Inbox", L"Options"})
        mark(n, (page == L"Overview" && filterMode == L"Inbox" ? wstring(n) == L"Inbox" : page == n) ||
                    (workspace && wstring(n) == L"New" && !selected));
    show(L"GoBack", !previousPages.empty());
    show(L"GoForward", !nextPages.empty());
    button(L"GoBack").IsEnabled(!previousPages.empty());
    button(L"GoForward").IsEnabled(!nextPages.empty());
    show(L"Title", workspace && selected);
    if (!workspace)
        pane = false;
    if (page == L"Overview")
        drawOverview();
    if (page == L"Artifacts")
        drawFiles();
    if (page == L"Schedule")
        drawPlans();
    if (page == L"Market")
        drawCatalog();
    if (page == L"Usage")
        drawUsage();
    if (page == L"Options")
        drawSettings();
}
void navigate(wstring target, bool record = true, wstring settingsTab = L"Pref0")
{
    ++inspectorIntent;
    bool changed = page != target;
    if (changed && record)
    {
        recordPage();
    }
    if (changed && !lastError.empty())
        actionError(L"");
    if (changed && page == L"Schedule" && editingPlan)
        expandPlanProjects(false);
    if (page == L"Usage" && changed)
    {
        usageTimer.Stop();
        usagePoll.Stop();
        closeUsageDetails();
        usageQuery.clear();
    }
    page = target;
    if (page == L"Options")
        adaptPages(root.ActualWidth());
    if (page == L"Usage" && changed)
    {
        forceUsageScan = includeUsageLogs;
        usageTimer.Start();
    }
    smallNav = false;
    compactDetails = false;
    pane = page == L"Workspace" && selected;
    if (page == L"Options")
    {
        pref = settingsTab;
        readLogin();
        control<C::AutoSuggestBox>(L"SettingsSearch").Text(L"");
        limitsSaved = false;
        spendingTask.clear();
        control<C::ScrollViewer>(L"Settings").ChangeView(nullptr, 0.0, nullptr, true);
        if (selected)
            control<C::TextBox>(L"TaskName").Text(get(selected, L"title"));
        for (auto key : {L"Cap", L"DayCap", L"MonthCap", L"Seconds", L"Rates"})
            control<C::TextBox>(key).Text(L"");
    }

    tab = L"Checks";
    render();
    if (changed)
        reveal(control<X::FrameworkElement>(hstring(page == L"Workspace" ? L"MainPanel"s
                                                    : page == L"Options" ? L"SettingsFrame"s
                                                                         : page + L"View")));
    if (ready && (page != L"Options" || pref == L"Pref3"))
        refresh();
}
void prefill(wstring s)
{
    if (!ready)
        return;
    selectTask(nullptr);
    auto value = wstring(goal().Text());
    if (demo && value == L"实现计费逻辑")
        value.clear();
    if (!value.empty())
        value += L"\n";
    goal().Text(value + s);
    goal().Focus(X::FocusState::Keyboard);
    goal().SelectionStart((int)goal().Text().size());
}
bool pageCommand(wstring const &n)
{
    if (n == L"ReviewLimit")
    {
        navigate(L"Options", true, L"Pref3");
        return true;
    }
    if (n == L"WrapOn" || n == L"WrapOff" || n == L"MotionSystem" || n == L"MotionOff")
    {
        if (n.starts_with(L"Wrap"))
        {
            wrapCode = n == L"WrapOn";
            wrapOverrides.clear();
            for (auto &p : parked) p.wrapped.clear();
            paintedThread.clear();
        }
        else
            pageMotion = n == L"MotionSystem";
        drawSettings();
        savePreferences();
        return true;
    }
    if (n == L"ReloadProviders")
    {
        reloadProviders();
        return true;
    }
    if (n == L"NewChannel" || n == L"CancelChannel")
    {
        if (!demo && !channelSaving)
            channelForm(n != L"CancelChannel");
        return true;
    }
    if (n.starts_with(L"Pref"))
    {
        bool changed = pref != n;
        if (changed && !lastError.empty())
            actionError(L"");
        pref = n;
        if (pref == L"Pref0")
            readLogin();
        if (pref == L"Pref4")
            reloadProviders();
        drawSettings();
        if (changed)
            reveal(stack(pref == L"Pref0"   ? L"GeneralSection"
                         : pref == L"Pref1" ? L"ProjectSection"
                         : pref == L"Pref2" ? L"AgentSection"
                         : pref == L"Pref4" ? L"ProviderSection"
                         : pref == L"Pref5" ? L"NotificationSection"
                                            : L"TaskSection"));
        if (pref == L"Pref3" && selected)
            refresh();
        control<C::ScrollViewer>(L"Settings").ChangeView(nullptr, 0.0, nullptr, true);
        return true;
    }
    if (n == L"GoBack" || n == L"GoForward" || n == L"Done")
    {
        bool back = n != L"GoForward";
        auto &from = back ? previousPages : nextPages;
        auto &to = back ? nextPages : previousPages;
        if (!from.empty())
        {
            auto target = from.back();
            from.pop_back();
            to.push_back(currentPage());
            if (target.task != sessionId() || target.projectId != activeProjectId())
            {
                JsonObject t{nullptr};
                for (auto v : tasks)
                    if (get(v.GetObject(), L"id") == target.task)
                    {
                        t = v.GetObject();
                        break;
                    }
                setSession(t, target.projectId);
            }
            filterMode = target.filter;
            inboxCategory = target.inboxCategory;
            navigate(target.page, false);
        }
        else if (n == L"Done")
            navigate(L"Workspace");
        if (n == L"Done")
            focusEditor();
        return true;
    }
    if (n == L"Inbox" || n == L"Overview")
    {
        wstring mode = n == L"Inbox" ? L"Inbox" : L"AllTasks";
        if (page != L"Overview" || filterMode != mode)
            recordPage();
        if (n == L"Inbox") inboxCategory = L"all";
        filterMode = mode;
        navigate(L"Overview", false);
        control<C::ScrollViewer>(L"OverviewView").ChangeView(nullptr, 0., nullptr, true);
        return true;
    }
    if (n == L"Usage" || n == L"Market" || n == L"Artifacts" || n == L"Schedule" || n == L"Options")
    {
        navigate(n);
        return true;
    }
    if (n == L"EmptyAction")
    {
        if (filterMode == L"Inbox" && inboxCategory != L"all")
        {
            inboxCategory = L"all";
            drawOverview();
            return true;
        }
        bool reset = filterMode != L"AllTasks" || !taskFilters.empty();
        taskFilters.clear();
        return pageCommand(reset ? L"AllTasks" : L"CreateTask");
    }
    if (n == L"FilesAll" || n == L"FilesChanges" || n == L"FilesLocal")
    {
        fileSource = n;
        drawFiles();
        return true;
    }
    if (n == L"WeekReset" || n.starts_with(L"WeekDay"))
    {
        int day = n == L"WeekReset" ? -1 : n.back() - L'0';
        planDay = day == planDay ? -1 : day;
        drawPlans();
        return true;
    }
    if (n == L"ResetMarket")
    {
        category = L"Discover";
        detail = -1;
        control<C::TextBox>(L"MarketSearch").Text(L"");
        drawCatalog();
        button(L"Discover").Focus(X::FocusState::Programmatic);
        return true;
    }
    if (n == L"CreateTask")
    {
        action(L"New");
        return true;
    }
    if (n == L"AllTasks" || n == L"Pending" || n == L"ActiveFilter" || n == L"Finished" || n == L"Archived")
    {
        filterMode = n;
        syncPage();
        return true;
    }
    if (n == L"Stat0" || n == L"Stat1" || n == L"Stat2" || n == L"Stat3")
    {
        auto target = std::array{L"Pending", L"ActiveFilter", L"Finished", L"Archived"}[n.back() - L'0'];
        return pageCommand(filterMode == target ? L"AllTasks" : target);
    }
    if (n == L"Rows" || n == L"Board")
    {
        board = n == L"Board";
        drawOverview();
        return true;
    }
    if (n == L"Day" || n == L"Week" || n == L"Month" || n == L"Quarter" || n == L"Year" || n == L"AnyTime")
    {
        period = n;
        drawUsage();
        return true;
    }
    if(n==L"UsageDates"){selectUsageDates();return true;}
    if(n==L"QuotaLink"){navigate(L"Options",true,L"Pref4");return true;}
    if (n == L"UsageMore")
    {
        fetchUsageRows(false);
        return true;
    }
    if (n == L"ByAgent" || n == L"ByModel" || n == L"ByProject" || n == L"ByType")
    {
        dimension = n;
        drawUsage();
        return true;
    }
    if (n == L"ExportUsage")
    {
        fetchUsageRows(true);
        return true;
    }
    if (n == L"ImportFile")
    {
        auto path = folder(false, true);
        if (!path.empty() && std::find(imported.begin(), imported.end(), path) == imported.end())
            imported.push_back(path);
        if (!path.empty())
            fileSource = L"FilesAll";
        drawFiles();
        return true;
    }
    if (n == L"SetDark" || n == L"SetLight" || n == L"SetSystem")
    {
        chooseTheme(n == L"SetSystem"  ? X::ElementTheme::Default
                    : n == L"SetLight" ? X::ElementTheme::Light
                                       : X::ElementTheme::Dark);

        return true;
    }
    if (n == L"Discover" || n == L"Dev" || n == L"Design" || n == L"Writing" || n == L"Saved")
    {
        category = n;
        detail = -1;
        drawCatalog();
        return true;
    }
    if (n == L"Favorite" || n == L"ApplyTemplate" || n == L"CloseTemplate")
    {
        if (detail < 0)
            return true;
        if (n == L"ApplyTemplate")
        {
            prefill((english ? enCatalog : zhCatalog)[detail].prompt);
            return true;
        }
        if (n == L"CloseTemplate")
        {
            auto card = templateCards.find(detail);
            detail = -1;
            if (card != templateCards.end())
                card->second.Focus(X::FocusState::Keyboard);
        }
        else
        {
            toggleFavorite(detail);
            if (detail < 0)
                button(L"Saved").Focus(X::FocusState::Programmatic);
            return true;
        }
        drawCatalog();
        return true;
    }
    if (n == L"AddPlan" || n == L"EmptyPlan")
    {
        Plan fresh{L"", L"", L"09:00", 0};
        fresh.scheduleType = 0;
        editPlan(-1, fresh);
        return true;
    }
    if (n == L"SavePlan" || n == L"CancelPlan")
    {
        if (n == L"SavePlan")
        {
            Plan p;
            if (editing >= 0) p=plans.at(editing);
            if (!readPlan(p)) return true;
            auto next = plans;
            if (editing < 0)
                next.push_back(p);
            else
                next.at(editing) = p;
            if (!updateDrafts(std::move(next)))
                return true;
        }
        if (n == L"SavePlan")
            planDay = -1;
        expandPlanProjects(false);
        editingPlan = false;
        drawPlans();
        control<C::ScrollViewer>(L"ScheduleView").ChangeView(nullptr,0.,nullptr,true);
        button(plans.empty() ? L"EmptyPlan" : L"AddPlan").Focus(X::FocusState::Programmatic);
        return true;
    }
    if (isChat() && (n == L"IdeaExplain" || n == L"IdeaTest" || n == L"IdeaDoc"))
    {
        prefill(n == L"IdeaExplain" ? (english ? L"Explain this with a simple example: " : L"请用一个简单的例子解释这个概念：") :
                n == L"IdeaTest" ? (english ? L"Compare these options and explain the trade-offs: " : L"请比较以下方案的优缺点，并给出选择建议：") :
                (english ? L"Rewrite this more clearly while preserving the meaning: " : L"请保留原意，让这段文字更清晰自然："));
        return true;
    }
    static const std::map<wstring, wstring> prompts = {
        {L"IdeaExplain", L"请梳理项目目录结构、启动入口和主要模块的职责。"},
        {L"IdeaTest", L"请分析项目中缺少测试的关键逻辑，补充边界用例。"},
        {L"IdeaDoc", L"根据代码和现有说明起草一份项目文档。"},
        {L"ArtDocument", L"请为当前项目制作文档，用于说明、规范与笔记。具体要求如下。"},
        {L"ArtSlides", L"请为当前项目制作幻灯片，用于演示与项目汇报。具体要求如下。"},
        {L"ArtSheet", L"请为当前项目制作表格，用于数据与公式。具体要求如下。"},
        {L"ArtSite", L"请为当前项目制作网页，用于交互原型与页面。具体要求如下。"},
        {L"ArtCanvas", L"请为当前项目制作画布，用于架构与流程图。具体要求如下。"},
        {L"ArtCode", L"请为当前项目制作代码，用于实现与单元测试。具体要求如下。"}};
    if (auto it = prompts.find(n); it != prompts.end())
    {
        static const std::map<wstring, wstring> englishPrompts = {
            {L"IdeaExplain", L"Explain the project structure, entry points and main modules."},
            {L"IdeaTest", L"Find gaps in the tests and add edge cases for important behavior."},
            {L"IdeaDoc", L"Draft project documentation based on the code and existing notes."},
            {L"ArtDocument", L"Draft a document for this project. Requirements:"},
            {L"ArtSlides", L"Create a presentation for this project. Requirements:"},
            {L"ArtSheet", L"Create a spreadsheet with data and formulas. Requirements:"},
            {L"ArtSite", L"Create a website prototype for this project. Requirements:"},
            {L"ArtCanvas", L"Create an architecture or workflow diagram. Requirements:"},
            {L"ArtCode", L"Implement the feature and its unit tests. Requirements:"}};
        prefill(english ? englishPrompts.at(n) : it->second);
        return true;
    }
    if (n.starts_with(L"Preset"))
    {
        auto i = n.back() - L'0';
        auto presetText = [&](wstring prefix) {
            return wstring(control<C::TextBlock>(hstring(prefix + std::to_wstring(i))).Text());
        };
        auto time = presetText(L"PresetTime");
        Plan preset{presetText(L"PresetTitle"), presetText(L"PresetGoal"), time.substr(time.size() - 5),
                      std::array<int, 6>{1, 0, 2, 3, 0, 3}.at(i)};
        preset.scheduleType = preset.repeat ? 3 : 2;
        preset.weekMask = schedule::legacyMask(preset.repeat);
        editPlan(-1, preset);
        return true;
    }
    return false;
}
