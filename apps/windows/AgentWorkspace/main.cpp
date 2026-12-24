#include <windows.h>
#include <dwmapi.h>
#include <shlwapi.h>
#include <shcore.h>
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shcore.lib")
#undef GetCurrentTime
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#pragma comment(lib, "dwmapi.lib")
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>
#include <winrt/Microsoft.UI.Xaml.Media.Animation.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Documents.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include "Diff.h"
#include "Limits.h"
#include "Schedule.h"
#include <algorithm>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.XamlTypeInfo.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.h>
#include <microsoft.ui.xaml.window.h>
#include <MddBootstrap.h>
#include "ServiceHost.h"
#include "Terminal.h"
#include "CredentialStore.h"
#include "CodexModel.h"
#include "Tray.h"
namespace X = winrt::Microsoft::UI::Xaml;
namespace C = X::Controls;
using namespace std::literals;
using winrt::Microsoft::UI::Dispatching::DispatcherQueue;
static bool demo = false, isolatedProfile = false;
static fs::path dataDir;
static HWND hwnd;
#include "Diagnostics.h"
static void diagnostic(const char *stage, winrt::hresult code = {})
{
    std::ofstream log(dataDir / L"startup.log", std::ios::app);
    writeDiagnostic(log, stage, code);
}
static wstring get(JsonObject const &o, hstring key)
{
    return wstring(o.GetNamedString(key, L""));
}
#include "Channel.h"
#include "Transcript.h"
#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <sstream>
#include <array>
#include <limits>
#include <cmath>
#include <algorithm>
#include <set>
// Decode local resources once. The unpackaged client has no ms-appx asset root.
static X::Media::Imaging::BitmapImage brandImage(int id)
{
    using winrt::Windows::Storage::Streams::IRandomAccessStream;
    auto module = GetModuleHandleW(nullptr);
    auto resource = check_pointer(FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA));
    auto data = check_pointer(LockResource(check_pointer(LoadResource(module, resource))));
    com_ptr<IStream> memory;
    memory.attach(check_pointer(SHCreateMemStream(static_cast<const BYTE *>(data), SizeofResource(module, resource))));
    IRandomAccessStream stream{nullptr};
    check_hresult(CreateRandomAccessStreamOverStream(memory.get(), BSOS_DEFAULT,
                                                     guid_of<IRandomAccessStream>(), put_abi(stream)));
    X::Media::Imaging::BitmapImage bitmap;
    bitmap.SetSource(stream);
    return bitmap;
}
static wstring folder(bool cli = false, bool file = false)
{
    com_ptr<IFileOpenDialog> dialog;
    check_hresult(
        CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.put())));
    dialog->SetOptions(((cli || file) ? FOS_FILEMUSTEXIST : FOS_PICKFOLDERS) | FOS_FORCEFILESYSTEM |
                       FOS_PATHMUSTEXIST | FOS_DONTADDTORECENT);
    if (cli)
    {
        COMDLG_FILTERSPEC filter{L"Agent CLI", L"codex.exe;claude.exe"};
        dialog->SetFileTypes(1, &filter);
    }
    if (FAILED(dialog->Show(hwnd)))
        return {};
    com_ptr<IShellItem> item;
    check_hresult(dialog->GetResult(item.put()));
    PWSTR raw;
    check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &raw));
    wstring s = raw;
    CoTaskMemFree(raw);
    return s;
}
static void saveMarkdown(wstring markdown, bool usageCsv = false)
{
    com_ptr<IFileSaveDialog> dialog;
    check_hresult(
        CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.put())));
    FILEOPENDIALOGOPTIONS options{};
    check_hresult(dialog->GetOptions(&options));
    check_hresult(dialog->SetOptions(options | FOS_DONTADDTORECENT | FOS_FORCEFILESYSTEM));
    COMDLG_FILTERSPEC filter{usageCsv ? L"CSV" : L"Markdown", usageCsv ? L"*.csv" : L"*.md"};
    dialog->SetFileTypes(1, &filter);
    dialog->SetDefaultExtension(usageCsv ? L"csv" : L"md");
    dialog->SetFileName(usageCsv ? L"outman-Usage.csv" : L"outman.md");

    if (FAILED(dialog->Show(hwnd)))
        return;
    com_ptr<IShellItem> item;
    check_hresult(dialog->GetResult(item.put()));
    PWSTR raw;
    check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &raw));
    fs::path path(raw);
    CoTaskMemFree(raw);
    std::ofstream file(path, std::ios::binary);
    file << to_string(hstring(markdown));
    file.flush();
    if (!file)
        throw hresult_error(E_FAIL, L"保存失败");
}
static bool openCodexLogin(bool apiKey)
{
    auto command = apiKey ? L"codex login --with-api-key"s : L"codex login"s;
    wstring args = L"-NoExit -Command \""s + command + L"\"";
    auto result = reinterpret_cast<INT_PTR>(
        ShellExecuteW(hwnd, L"open", L"powershell.exe", args.c_str(), nullptr, SW_SHOWNORMAL));
    return result > 32;
}
struct App : X::ApplicationT<App, X::Markup::IXamlMetadataProvider>
{
    X::XamlTypeInfo::XamlControlsXamlMetaDataProvider provider;
    X::Markup::IXamlType GetXamlType(winrt::Windows::UI::Xaml::Interop::TypeName const &n)
    {
        return provider.GetXamlType(n);
    }
    X::Markup::IXamlType GetXamlType(hstring const &n)
    {
        return provider.GetXamlType(n);
    }
    auto GetXmlnsDefinitions()
    {
        return provider.GetXmlnsDefinitions();
    }
    X::Window window{nullptr};
    C::Grid root{nullptr};
    DispatcherQueue queue{nullptr};
    std::shared_ptr<ServiceHost> service = std::make_shared<ServiceHost>();
    JsonObject selected{nullptr}, project{nullptr};
    JsonArray tasks;
    std::vector<JsonObject> visible;
    std::map<wstring, std::unique_ptr<Terminal>> terminals;
    std::map<wstring, wstring> output;
    std::set<wstring> clippedLogs;
    wstring pinned;
    bool english = false;
    void localize()
    {
        std::ifstream file(::base() / (english ? L"en-US.json" : L"zh-CN.json"));
        std::string raw((std::istreambuf_iterator<char>(file)), {});
        auto labels = JsonObject::Parse(to_hstring(raw));
        for (auto pair : labels)
        {
            auto name = wstring(pair.Key());
            if (name.ends_with(L"Hint"))
            {
                auto field = root.FindName(hstring(name.substr(0, name.size() - 4))).try_as<C::TextBox>();
                if (field)
                {
                    field.PlaceholderText(pair.Value().GetString());
                    continue;
                }
            }
            auto saved = windowButtons.find(pair.Key());
            auto node = saved == windowButtons.end()
                            ? root.FindName(pair.Key())
                            : saved->second.as<winrt::Windows::Foundation::IInspectable>();
            if (auto b = node.try_as<C::Button>())
            {
                auto name = pair.Key();
                auto value = pair.Value().GetString();
                if (auto label = root.FindName(name + L"Label").try_as<C::TextBlock>())
                    label.Text(value);
                else if (!b.Content().try_as<C::IconElement>())
                    b.Content(box_value(value));
                X::Automation::AutomationProperties::SetName(b, value);
                if (!isNavigationRow(wstring(name)))
                    C::ToolTipService::SetToolTip(b, box_value(value));
            }
            else if (auto t = node.try_as<C::TextBlock>())
                t.Text(pair.Value().GetString());
            else if (auto field = node.try_as<C::TextBox>())
                field.Header(box_value(pair.Value().GetString()));
            else if (auto combo = node.try_as<C::ComboBox>())
                combo.Header(box_value(pair.Value().GetString()));
            else if (auto option = node.try_as<C::ComboBoxItem>())
                option.Content(box_value(pair.Value().GetString()));
        }
        window.Title(demo ? (english ? L"Outman · Offline demo" : L"Outman · 离线演示")
                          : L"Outman");
        if (ready)
            text(L"Status", english ? L"Ready" : L"就绪");
        goal().PlaceholderText(english ? L"Task goal or follow-up" : L"输入任务目标或续聊内容");
        control<C::TextBox>(L"Search").PlaceholderText(english ? L"Search tasks" : L"搜索任务");
        X::Automation::AutomationProperties::SetName(control<C::ComboBox>(L"ProjectPicker"),
                                                     english ? L"Switch project" : L"切换项目");
        if (ready)
            syncProjectPicker(true);
        button(L"BranchMenu").Content(box_value(hstring(english ? L"Branches" : L"选择分支")));
        labelInputs();
        for (auto id : {L"Send", L"Start"})
            C::ToolTipService::SetToolTip(
                button(id),
                box_value(X::Automation::AutomationProperties::GetName(button(id)) + L"   Shift+Enter"));
        C::ToolTipService::SetToolTip(
            button(L"Stop"),
            box_value(X::Automation::AutomationProperties::GetName(button(L"Stop")) + L"   Ctrl+Shift+F6"));
        text(L"Mode", demo ? (english ? L"Offline demo" : L"离线演示") : (english ? L"Local" : L"本机"));
        text(L"Hint", demo ? (english ? L"Simulated agent · Real Git and node --test"
                                      : L"模拟 Agent · 真实 Git 与 node --test · 首次检查将失败")
                           : (english ? L"Context goes to your model provider. No automatic checks configured."
                                      : L"必要上下文会发往所选模型提供方。未配置自动检查。"));
    }
    Tray tray;
    bool rendering = false, ready = false, connecting = false;
    wstring tab = L"Checks";
    uint64_t request = 0;
    template <class T> T control(hstring name)
    {
        auto node = root.FindName(name);
        if (!node)
            throw hresult_error(E_UNEXPECTED, hstring(L"Missing control: " + wstring(name)));
        return node.as<T>();
    }
    void text(hstring name, std::wstring_view value)
    {
        control<C::TextBlock>(name).Text(hstring(value));
    }
    std::map<hstring, C::Button> windowButtons;
    auto button(hstring name)
    {
        auto it = windowButtons.find(name);
        if (it == windowButtons.end())
            it = windowButtons.emplace(name, control<C::Button>(name)).first;
        return it->second;
    }
    auto list()
    {
        return control<C::ListView>(L"Tasks");
    }
    auto agent()
    {
        return control<C::ComboBox>(L"Agent");
    }
    auto goal()
    {
        return control<C::TextBox>(L"Goal");
    }
    void shutdown()
    {
        auto api = service;
        auto q = queue;
        std::thread([=, this] {
            init_apartment();
            try
            {
                for (int i = 0; i < 60; i++)
                {
                    auto rows = api->call(L"tasks").GetNamedArray(L"tasks");
                    bool running = false;
                    for (auto v : rows)
                    {
                        auto task = v.GetObject();
                        auto state = get(task, L"status");
                        if (!busy(state))
                            continue;
                        running = true;
                        if (state == L"stopping")
                            continue;
                        auto runs = task.GetNamedArray(L"runs");
                        if (!runs.Size())
                            continue;
                        JsonObject b;
                        version(b, task.GetNamedNumber(L"version"));
                        field(b, L"taskId", get(task, L"id"));
                        try
                        {
                            api->call(L"runs/" + get(runs.GetAt(runs.Size() - 1).GetObject(), L"id") +
                                          L"/interrupt",
                                      b);
                        }
                        catch (hresult_error const &)
                        {
                        }
                    }
                    if (!running)
                        break;
                    Sleep(150);
                }
            }
            catch (...)
            {
            }
            q.TryEnqueue([this] {
                tray.leaving = true;
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
            });
        }).detach();
    }
    static bool busy(wstring const &state)
    {
        return state == L"running" || state == L"queued" || state == L"verifying" ||
               state == L"waiting_approval" || state == L"stopping";
    }
    // View state belongs to this window. No task or evidence is written outside the API.
    bool smallNav = false, historyOpen = true;
    bool newTask = false, pane = false, nav = true;
    std::map<wstring, wstring> drafts;
    JsonArray projects;
    void show(hstring name, bool on)
    {
        control<X::FrameworkElement>(name).Visibility(on ? X::Visibility::Visible : X::Visibility::Collapsed);
    }
    void caption()
    {
        BOOL dark = root.ActualTheme() == X::ElementTheme::Dark;
        DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        COLORREF color = dark ? RGB(32, 32, 36) : RGB(255, 255, 255);
        DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &color, sizeof(color));
        auto bar = window.AppWindow().TitleBar();
        using winrt::Windows::UI::Color;
        Color ink = dark ? Color{255, 244, 244, 248} : Color{255, 35, 35, 39};
        bar.ButtonForegroundColor(ink);
        bar.ButtonInactiveForegroundColor(dark ? Color{255, 164, 164, 177} : Color{255, 103, 103, 112});
        bar.ButtonHoverForegroundColor(ink);
        bar.ButtonHoverBackgroundColor(dark ? Color{255, 60, 60, 66} : Color{255, 235, 235, 239});
    }
#include "Views/Window.inl"
    bool compactDetails = false;
    bool singleColumn() const
    {
        return root.ActualWidth() > 0 && root.ActualWidth() < 740;
    }
    void fitComposer()
    {
        // The offline and error banners take space from the content area.
        auto available = control<C::Grid>(L"MainPanel").ActualHeight();
        auto width = control<C::Grid>(L"MainPanel").ActualWidth();
        bool chooseChannel = !demo && !selected && channels && channels.Size() > 0;
        updateRunSettings();
        bool wrap = chooseChannel && width < 760;
        auto route = control<C::Grid>(L"ComposerRoute");
        show(L"ComposerRoute", chooseChannel);
        bool chooseModel = chooseChannel && pick(L"ComposerChannel") > 0;
        show(L"ComposerModel", chooseModel);
        show(L"RefreshModels", chooseModel);
        button(L"RefreshModels").IsEnabled(ready && !refreshingModels);
        show(L"ModelFeedback", chooseModel && !control<C::TextBlock>(L"ModelFeedback").Text().empty());
        C::Grid::SetColumn(route, wrap ? 0 : 1);
        C::Grid::SetColumnSpan(route, wrap ? 4 : 1);
        route.Margin({0, 0, 0, wrap ? 6. : 0.});
        C::Grid::SetRow(control<C::Grid>(L"ComposerProject"), wrap ? 1 : 0);
        C::Grid::SetRow(stack(L"ComposerAgent"), wrap ? 1 : 0);
        C::Grid::SetRow(stack(L"ComposerActions"), wrap ? 1 : 0);
        if (available < 520)
            show(L"SubmitHelp", false);
        bool guide = !demo || !project;
        double height = available - (guide ? 38 : 0) - (wrap ? 38 : 0) - (codexComposer() ? 38 : 0);
        auto art = control<C::Viewbox>(L"Flight");
        bool full = height >= 565;
        art.Width(full ? 354 : 200);
        art.Height(full ? 126 : 71);
        show(L"Flight", height >= 425);
        show(L"Guide", available >= 365 && guide);
        show(L"Ideas", !selected && height >= 365 && width >= 400);
        bool hints = !selected && height >= 550 && width >= 680;
        for (auto id : {L"IdeaExplainHint", L"IdeaTestHint", L"IdeaDocHint"})
            show(id, hints);
        control<C::TextBlock>(L"Prompt").FontSize(available >= 485 ? 30 : 24);
        goal().MaxHeight(available < 360 ? 84 : available < 495 ? 106 : 142);
    }
    void layout()
    {
        auto width = root.ActualWidth();
        bool single = singleColumn();
        if (!single || !pane)
            compactDetails = false;
        if (single && !compactDetails)
            pane = false;
        show(L"WorkspaceFrame", !(single && pane));
        bool narrow = width > 0 && width < 1030;
        bool compact = width > 0 && width < 760;
        bool rail = nav && !(pane && narrow) && !compact;
        if (!compact)
            smallNav = false;
        bool drawer = compact && smallNav && !pane;
        show(L"Nav", rail || drawer);
        show(L"NavShade", drawer);
        control<C::Grid>(L"Nav").TabFocusNavigation(drawer ? X::Input::KeyboardNavigationMode::Cycle
                                                         : X::Input::KeyboardNavigationMode::Local);
        auto height = root.ActualHeight();
        control<C::Border>(L"RailTop").Width(rail ? (width < 1200 ? 215. : 242.) : 0.);
        control<C::ScrollViewer>(L"NavLinks").MaxHeight(std::max(110., height - 232.));
        fitComposer();
        show(L"NewKey", width >= 1200 || !english);
        control<C::ColumnDefinition>(L"LeftWidth")
            .Width({rail ? (width < 1200 ? 215.0 : 242.0) : 0.0, X::GridUnitType::Pixel});
        show(L"RightPane", pane);
        bool overlay = single;
        auto right = control<C::Border>(L"RightPane");
        C::Grid::SetColumn(right, overlay ? 1 : 2);
        right.HorizontalAlignment(single ? X::HorizontalAlignment::Stretch : X::HorizontalAlignment::Right);
        if (compact)
        {
            auto left = control<C::Grid>(L"Nav");
            C::Grid::SetColumn(left, 1);
            C::Canvas::SetZIndex(left, 2);
            left.Width(225);
            left.HorizontalAlignment(X::HorizontalAlignment::Left);

        }
        else
        {
            auto left = control<C::Grid>(L"Nav");
            C::Grid::SetColumn(left, 0);
            left.ClearValue(X::FrameworkElement::WidthProperty());
            left.HorizontalAlignment(X::HorizontalAlignment::Stretch);
        }
        double content = width - (rail ? (width < 1200 ? 215 : 242) : 0);
        show(L"ResizePane", pane && !overlay);
        if (single)
            right.ClearValue(X::FrameworkElement::WidthProperty());
        else if (pane)
        {
            double pixels = workspaceLayout::details(content, preferredPane);
            right.Width(pixels);
            content -= pixels;
            X::Automation::AutomationProperties::SetItemStatus(control<C::Primitives::Thumb>(L"ResizePane"),
                                                              to_hstring((int)pixels) + L" px");
        }
        control<C::TextBlock>(L"Location").MaxWidth(std::clamp(content - 465., 104., 212.));
        bool branchVisible = content >= 510 && !isChat() && (selected || project) &&
                             (selected || demo || !channels || !channels.Size() || content < 710);
        show(L"BaseInfo", branchVisible);
        control<C::TextBlock>(L"BaseName").MaxWidth(content < 625 ? 78. : 135.);
        show(L"ModeBadge", content > (english ? 660 : 580));
        show(L"Split", page == L"Workspace" && selected && !isChat() && content >= 570);
        control<C::ColumnDefinition>(L"OtherColumn")
            .Width({pinned.empty() || content < 570 ? 0.0 : 1.0, X::GridUnitType::Star});
        if (page != L"Workspace")
            adaptPages(content);
    }
    wstring label(wstring const &s)
    {
        static std::map<wstring, std::pair<wstring, wstring>> const states{
            {L"waiting_approval", {L"等待审批", L"Awaiting approval"}},
            {L"needs_review", {L"待验收", L"Ready for review"}},
            {L"answered", {L"已回复", L"Answered"}},
            {L"accepted", {L"已验收", L"Accepted"}},
            {L"queued", {L"排队中", L"Queued"}},
            {L"running", {L"运行中", L"Running"}},
            {L"failed", {L"运行失败", L"Failed"}},
            {L"cancelled", {L"已取消", L"Cancelled"}},
            {L"stopping", {L"正在停止", L"Stopping"}},
            {L"check_failed", {L"需复查", L"Needs attention"}},
            {L"interrupted", {L"已中断", L"Interrupted"}},
            {L"budget_blocked", {L"已达预算上限", L"Budget reached"}},
            {L"verifying", {L"检查中", L"Verifying"}},
            {L"draft", {L"草稿", L"Draft"}}};
        auto i = states.find(s);
        if (i == states.end())
            return s;
        return english ? i->second.second : i->second.first;
    }
#include "Views/Projects.inl"
    void setSession(JsonObject t, wstring nextProject = L"")
    {
        drafts[draftKey()] = goal().Text().c_str();
        selected = t;
        newTask = !t;
        if (t)
            changeProject(get(t, L"projectId"));
        else if (!nextProject.empty())
            changeProject(nextProject);
        goal().Text(drafts[draftKey()]);
    }
    void selectTask(JsonObject t)
    {
        if (page != L"Workspace" || sessionId() != (t ? get(t, L"id") : L""))
            recordPage();
        setSession(t);
        navigate(L"Workspace", false);
    }
    wstring reviewGoal(JsonObject task, JsonObject report)
    {
        for (auto value : task.GetNamedArray(L"runs"))
        {
            auto run = value.GetObject();
            if (get(run, L"id") != get(report, L"runId")) continue;
            if (run.GetNamedBoolean(L"repair", false))
                return (english ? L"Repair · "s : L"返工 · "s) + get(task, L"goal");
            if (!get(run, L"message").empty()) return get(run, L"message");
        }
        return get(task, L"goal");
    }
    wstring reviewLabel(JsonObject report)
    {
        auto review = get(report, L"review");
        if (review.empty()) return {};
        auto split = review.find(L" · ");
        auto reason = split == wstring::npos ? split : review.find(L" · ", split + 3);
        wstring result = review.starts_with(L"accepted") ? (english ? L"Accepted manually" : L"人工已通过")
                                                         : (english ? L"Changes requested" : L"已退回修改");
        if (split != wstring::npos) result += L"  " + localClock(review.substr(split + 3));
        if (reason != wstring::npos && review.substr(reason + 3) != L"用户手动确认当前快照")
            result += L"\n" + review.substr(reason + 3);
        return result;
    }
    void renderChecks(JsonObject t)
    {
        auto stack = control<C::StackPanel>(L"Evidence");
        auto reports = t.GetNamedArray(L"reports");
        text(L"PaneTitle", english ? L"Review" : L"任务验收");
        text(L"PaneNote", reports.Size() ? (english ? L"Select a request to revisit its reply." : L"点击需求标题，回看对应回复")
                                         : (english ? L"No results yet" : L"等待检查结果"));
        auto signature = get(t, L"id") + std::to_wstring((int)t.GetNamedNumber(L"version")) +
                         std::to_wstring(english) + std::to_wstring((int)root.ActualTheme());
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
            auto r = item.GetObject();
            auto checks = r.GetNamedArray(L"checks");
            C::StackPanel card;
            card.Spacing(10);
            card.Padding({12, 12, 12, 12});
            card.CornerRadius({12, 12, 12, 12});
            card.Background(control<C::Grid>(L"NoticePanel").Background());
            card.BorderThickness({1, 1, 1, 1});
            card.BorderBrush(control<C::Border>(L"RightPane").BorderBrush());
            auto line = [&](wstring value, bool code = false) {
                C::TextBlock b;
                b.Text(value);
                b.TextWrapping(X::TextWrapping::Wrap);
                b.IsTextSelectionEnabled(true);
                b.FontSize(13);
                b.LineHeight(20);
                b.Foreground(tone(L"Title"));
                if (code)
                    b.FontFamily(control<C::TextBlock>(L"Details").FontFamily());
                card.Children().Append(b);
                return b;
            };
            C::Grid row;
            C::StackPanel heading;
            heading.Orientation(C::Orientation::Horizontal);
            heading.Spacing(8);
            auto passed = get(r, L"result") == L"passed";
            bool manual = !checks.Size() || r.GetNamedBoolean(L"stale");
            C::FontIcon symbol;
            symbol.Glyph(manual ? L"\uE946" : passed ? L"\uE73E" : L"\uE711");
            symbol.FontSize(14);
            symbol.Foreground(tone(manual ? L"History" : passed ? L"PassColor" : L"FailColor"));
            heading.Children().Append(symbol);
            heading.Children().Append(note((english ? L"Review "s : L"记录 "s) + std::to_wstring(reportNumber), 13, true));
            row.Children().Append(heading);
            auto clock = note(localClock(get(r, L"at")), 12, true);
            clock.VerticalAlignment(X::VerticalAlignment::Center);
            clock.HorizontalAlignment(X::HorizontalAlignment::Right);
            row.Children().Append(clock);
            card.Children().Append(row);
            auto runId = get(r, L"runId");
            auto request = reviewGoal(t, r);
            auto link = mini(L"ReviewTurn" + std::to_wstring(reportNumber), request);
            link.HorizontalAlignment(X::HorizontalAlignment::Stretch);
            link.HorizontalContentAlignment(X::HorizontalAlignment::Stretch);
            link.Padding({0, 3, 0, 3});
            auto caption = note(request + L"  ›", 15);
            caption.MaxLines(3);
            caption.TextTrimming(X::TextTrimming::CharacterEllipsis);
            caption.Foreground(tone(L"BlueBrush"));
            link.Content(caption);
            link.IsEnabled(!runId.empty());
            link.Click([this, runId, id = get(t,L"id")](auto &&, auto &&) {
                if (id == sessionId()) jumpToTurn(runId);
            });
            card.Children().Append(link);
            auto files = r.GetNamedArray(L"files");
            if (files.Size())
            {
                C::Expander list;
                list.HorizontalAlignment(X::HorizontalAlignment::Stretch);
                list.Header(box_value(hstring(std::to_wstring(files.Size()) +
                    (english ? L" files at review" : L" 个文件变更"))));
                wstring names;
                for (auto file : files) names += wstring(file.GetString()) + L"\n";
                list.Content(prose(names, true));
                card.Children().Append(list);
            }
            else line(english ? L"No file changes recorded" : L"未记录文件变更");
            if (r.GetNamedBoolean(L"stale"))
                line(english ? L"Outdated. Run checks again." : L"结果已过期，请重新检查");
            if (!checks.Size())
                line(english ? L"No automated checks ran" : L"未执行自动检查");
            else line(passed ? (english ? L"Automated checks passed" : L"自动检查通过")
                             : (english ? L"Automated checks failed" : L"自动检查未通过"));
            int checkNumber = 0;
            for (auto c : checks)
            {
                ++checkNumber;
                auto check = c.GetObject(), spec = check.GetNamedObject(L"spec");
                auto cmd = get(spec, L"program");
                for (auto arg : spec.GetNamedArray(L"args"))
                    cmd += L" " + wstring(arg.GetString());
                bool ok = get(check, L"status") == L"passed";
                auto code = check.GetNamedValue(L"exitCode");
                auto title = line(cmd, true);
                auto resultRow = line((code.ValueType() == JsonValueType::Number
                                           ? L"exit " + wstring(code.Stringify())
                                           : get(check, L"status")) +
                                          L"    ·    " + std::to_wstring((int)check.GetNamedNumber(L"durationMs")) +
                                          L" ms",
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
                    X::Automation::AutomationProperties::SetAutomationId(
                        exp, L"CheckLog" + std::to_wstring(reportNumber) + L"_" + std::to_wstring(checkNumber));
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
            if (r.HasKey(L"review"))
                line(reviewLabel(r));
            else if (get(t,L"status") == L"needs_review" && reportNumber == (int)reports.Size())
                line(english ? L"Awaiting your decision" : L"等待人工验收").Foreground(tone(L"BlueBrush"));
            stack.Children().Append(card);
        }
    }
    wstring messages(JsonObject t)
    {
        wstring log;
        for (auto m : t.GetNamedArray(L"log"))
            log += wstring(m.GetString());
        if (!demo)
            return log;
        return demoMessage(log);
    }
    wstring demoMessage(wstring log)
    {
        std::wistringstream lines(log);
        wstring row;
        log.clear();
        while (std::getline(lines, row))
        {
            JsonObject obj{nullptr};
            if (JsonObject::TryParse(row, obj) && get(obj, L"type") == L"message")
                row = get(obj, L"text");
            if (row == L"离线演示 · billing")
                row = english ? L"Implementing the pricing rules in `billing.mjs` and adding tests."
                              : L"正在为 `billing.mjs` 实现计费逻辑，并添加单元测试。";
            if (row == L"离线演示 · repair")
                row = english ? L"Fixing the missing **output charge** in `billing.mjs`."
                              : L"正在修复 `billing.mjs` 中漏算的**输出费用**。";
            if (row == L"离线演示 · copy")
                row = english ? L"Writing the bilingual copy." : L"正在写入中英文提示文案。";
            if (row == L"文件已写入任务目录")
                row = english ? L"Saved changes to the task worktree." : L"已将改动写入任务目录。";
            if (!row.empty())
                log += row + L"\n";
        }
        return log;
    }
#include "Views/Conversation.inl"
#include "Views/Diff.inl"
    void drawHistory()
    {
        show(L"RecentTasks", historyOpen);
        control<C::FontIcon>(L"HistoryArrow").Glyph(historyOpen ? L"\uE70D" : L"\uE76C");
        auto name = historyOpen ? (english ? L"Collapse recent tasks" : L"折叠最近任务")
                                : (english ? L"Expand recent tasks" : L"展开最近任务");
        X::Automation::AutomationProperties::SetName(button(L"ToggleHistory"), name);
        C::ToolTipService::SetToolTip(button(L"ToggleHistory"), box_value(hstring(name)));
    }
    void render()
    {
        wstring names;
        rendering = true;
        auto items = list().Items();
        items.Clear();
        visible.clear();
        wstring filter = control<C::TextBox>(L"Search").Text().c_str();
        int index = -1, pending = 0;
        for (auto v : tasks)
        {
            auto t = v.GetObject();
            auto state = get(t, L"status");
            auto title = get(t, L"title");
            if (busy(state))
                names += title + L"\n";
            bool needs = taskLane(t) == 0;
            if (needs)
                pending++;
            if (get(t, L"projectId") != activeProjectId())
                continue;
            if (t.GetNamedBoolean(L"archived"))
                title = (english ? L"[Archived] " : L"[归档] ") + title;
            if (title.find(filter) == wstring::npos)
                continue;
            if (page == L"Workspace" && selected && get(selected, L"id") == get(t, L"id"))
            {
                index = (int)visible.size();
                selected = t;
            }
            visible.push_back(t);
            C::StackPanel row;
            bool chatRow = get(t, L"mode") == L"chat";
            row.Orientation(C::Orientation::Horizontal);
            C::StackPanel lines;
            lines.Spacing(3);
            if (chatRow)
                lines.Width(128);
            X::Automation::AutomationProperties::SetName(row, title + L" · " + label(state));
            row.ContextFlyout(taskMenu(t));
            row.Padding({0, 6, 0, 6});
            C::TextBlock name;
            name.Text(title);
            name.MaxWidth(chatRow ? 128 : 159);
            C::ToolTipService::SetToolTip(name, box_value(hstring(title)));
            name.TextTrimming(X::TextTrimming::CharacterEllipsis);
            lines.Children().Append(name);
            C::TextBlock status;
            status.FontSize(12);
            status.Text(L"●  " + label(state));
            auto color = state == L"accepted"                             ? L"PassColor"
                         : state == L"check_failed" || state == L"failed" ? L"FailColor"
                         : needs                                          ? L"Mode"
                                                                          : L"History";
            status.Foreground(control<C::TextBlock>(color).Foreground());
            lines.Children().Append(status);
            row.Children().Append(lines);
            if (chatRow)
            {
                C::Button more;
                more.Style(button(L"More").Style());
                more.Width(30);
                more.Height(30);
                more.Padding({0, 0, 0, 0});
                more.VerticalAlignment(X::VerticalAlignment::Center);
                C::FontIcon dots;
                dots.Glyph(L"\uE712");
                dots.FontSize(15);
                more.Content(dots);
                more.Flyout(taskMenu(t));
                X::Automation::AutomationProperties::SetName(more, (english ? L"Chat actions · "s : L"对话操作 · "s) + title);
                X::Automation::AutomationProperties::SetAutomationId(more, L"ChatActions" + std::to_wstring(visible.size()-1));
                row.Children().Append(more);
            }
            items.Append(row);
        }
        tray.update(names);
        list().SelectedIndex(index);
        highlightResult(searchIndex < (int)visible.size() ? searchIndex : -1);
        rendering = false;
        text(L"InboxKey", pending ? std::to_wstring(pending) : L"");
        text(L"Count", std::to_wstring(visible.size()));
        text(L"History", isChat() ? (english ? L"Recent chats" : L"最近对话") : (english ? L"Recent tasks" : L"最近任务"));
        show(L"Count", !visible.empty());
        drawHistory();

        show(L"NoTasks", visible.empty());
        text(L"NoTasks", isChat() ? (filter.empty() ? (english ? L"No chats yet" : L"暂无对话") : (english ? L"No matching chats" : L"没有匹配的对话"))
                         : filter.empty() ? (english ? L"No tasks yet" : L"暂无任务")
                                        : (english ? L"No matching tasks" : L"没有匹配的任务"));
        auto location = project ? get(project, L"name") : (english ? L"Chat"s : L"普通对话"s);
        text(L"Project", location);
        auto contextLabel = selected && isChat() ? get(selected, L"model") : location;
        text(L"Location", contextLabel);
        show(L"ProjectGlyph", !selected || !isChat());
        for (auto id : {L"Project", L"Location"})
            C::ToolTipService::SetToolTip(control<C::TextBlock>(id),
                                          box_value(hstring(project && !demo ? get(project, L"root") : contextLabel)));
        show(L"Dirty", project && project.GetNamedBoolean(L"dirty"));
        text(L"Dirty", english ? L"Uncommitted changes stay here." : L"未提交的改动不会带入任务");
        bool has = !!selected;
        auto state = has ? get(selected, L"status") : L"";
        bool chat = isChat();
        if (chat)
        {
            pane = false;
            tab = L"Checks";
        }
        auto area = control<C::Grid>(L"ComposeArea");
        C::Grid::SetRow(area, has ? 1 : 0);
        C::Grid::SetRowSpan(area, has ? 1 : 2);
        area.VerticalAlignment(has ? X::VerticalAlignment::Bottom : X::VerticalAlignment::Center);
        auto idea = [&](hstring id, hstring caption, hstring hint) {
            text(id + L"Label", caption);
            text(id + L"Hint", hint);
            X::Automation::AutomationProperties::SetName(button(id), caption);
            C::ToolTipService::SetToolTip(button(id), box_value(caption));
        };
        if (chat)
        {
            idea(L"IdeaExplain", english ? L"Explain" : L"解释概念", english ? L"Use a simple example" : L"用例子讲清楚");
            idea(L"IdeaTest", english ? L"Compare" : L"比较方案", english ? L"Weigh the trade-offs" : L"梳理利弊和建议");
            idea(L"IdeaDoc", english ? L"Rewrite" : L"润色文字", english ? L"Make a draft clearer" : L"让表达更清晰");
        }
        else
        {
            idea(L"IdeaExplain", english ? L"Explore" : L"读懂项目", english ? L"Structure and entry points" : L"梳理目录和启动入口");
            idea(L"IdeaTest", english ? L"Add tests" : L"补充测试", english ? L"Find missing edge cases" : L"找出遗漏的边界用例");
            idea(L"IdeaDoc", english ? L"Draft docs" : L"起草文档", english ? L"Write a setup guide" : L"根据代码写上手指南");
        }
        show(L"Welcome", !has);
        fitComposer();
        show(L"Location", has || !!project);
        show(L"Stream", has);
        updateWait();
        goal().MinHeight(has ? 50 : 82);
        show(L"Hint", !has || !demo);
        show(L"Choose", chat && !has);
        show(L"Start", !has);
        auto submitName = hstring(chat ? (english ? L"Send" : L"发送") : (english ? L"Start" : L"开始"));
        X::Automation::AutomationProperties::SetName(button(L"Start"), submitName);
        C::ToolTipService::SetToolTip(button(L"Start"), box_value(submitName + L"   Shift+Enter"));
        show(L"Agent", !has);
        show(L"CurrentAgent", has);
        text(L"CurrentAgent",
             has ? (demo ? (get(selected, L"mode") == L"copy" ? (english ? L"B · Copy"s : L"B · 文案"s)
                                                              : (english ? L"A · Pricing"s : L"A · 计费"s))
                         : get(selected, L"agent"))
                 : L"");
        if (demo && agent().Items().Size() == 2)
        {
            auto idx = agent().SelectedIndex();
            if (unbox_value<hstring>(agent().Items().GetAt(0)) != (english ? L"A · Pricing" : L"A · 计费"))
            {
                agent().Items().SetAt(0, box_value(hstring(english ? L"A · Pricing" : L"A · 计费")));
                agent().Items().SetAt(1, box_value(hstring(english ? L"B · Copy" : L"B · 文案")));
                agent().SelectedIndex(idx);
            }
        }
        if (demo)
            text(L"Hint", english ? L"Offline simulation with real Git worktrees. No model calls."
                                  : L"离线演示使用真实 Git 工作目录，不调用模型。 ");
        else if (ready)
        {
            text(L"Hint", chat ? chatHint() : !gitReady ? (english ? L"Install Git for Windows and restart." : L"请安装 Git for Windows 后重启。")
                         : !project ? (english ? L"Open a trusted Git repository to start." : L"请选择一个信任的 Git 仓库。")
                         : !canSubmit() ? (english ? L"Choose the required CLI in Settings → Agents." : L"请在设置 → 智能体中选择所需的 CLI。")
                         : (english ? L"Task context is shared with the selected provider." : L"必要上下文会发往所选模型提供方。"));
            show(L"ProjectSettings", !!project);
            if (project && refsLoaded)
                text(L"BranchInfo", L"HEAD · " + get(project, L"head").substr(0, 8) +
                     (english ? L"   ·   Select a local branch or enter a commit." : L"   ·   可选本地分支或输入提交号。"));
        }
        X::Automation::AutomationProperties::SetName(goal(), chat && !has ? (english ? L"Message" : L"对话消息") : has ? (english ? L"Follow-up message" : L"续聊消息")
                                                              : (english ? L"Task goal" : L"任务目标"));
        goal().PlaceholderText(chat ? (has ? (english ? L"Ask a follow-up…" : L"继续提问…") : (english ? L"Ask anything…" : L"有什么想问的？")) : has ? (english ? L"Send a follow-up…" : L"继续向 Agent 提问或补充要求…")
                                   : (english ? L"Describe the task…" : L"描述你想完成的任务…"));
        show(L"Send", has && !busy(state));
        show(L"Stop", has && busy(state));
        updateDraft();

        text(L"Prompt", english ? L"What would you like to build?" : L"今天想做点什么？");
        text(L"Guide", chat ? (english ? L"Ask directly, or choose a Git project to work with code."
                                           : L"直接提问，或选择 Git 项目开始编程。")
                                : (english ? L"Each task starts in a separate Git worktree."
                                           : L"每个任务都会使用独立的 Git 工作目录。"));
        text(L"Title", has ? get(selected, L"title") : (english ? L"New task" : L"新建任务"));
        text(L"Branch", has ? get(selected, L"branch") : L"");
        auto base = wstring(control<C::TextBox>(L"BaseRef").Text());
        if (base.starts_with(L"refs/heads/"))
            base.erase(0, 11);
        if (project && (base.empty() || base == L"HEAD"))
            base = get(project, L"branch").empty() ? get(project, L"head").substr(0, 8) : get(project, L"branch");
        text(L"BaseName", has ? get(selected, L"base").substr(0, 8) : project ? base : L"");
        show(L"Shell", has && tab == L"Console");
        if (tab != L"Console" || logTask != sessionId())
        {
            followLog = true;
            lastLogOffset = 0;
            logTask = sessionId();
        }
        show(L"LogLatest", has && tab == L"Console" && !followLog);
        show(L"ReviewActions", has && tab == L"Checks" && !busy(state));
        show(L"Repair", state == L"check_failed");
        show(L"Accept", state == L"needs_review");
        auto evidence = control<C::StackPanel>(L"Evidence");
        if (!has || tab != L"Checks")
        {
            evidence.Children().Clear();
            paintedChecks.clear();
            failureLogs.clear();
        }
        for (auto n : {L"Checks", L"Diff", L"ShellTab"})
        {
            bool active = pane && (tab == n || (tab == L"Console" && wstring(n) == L"ShellTab"));
            mark(n, active);
        }
        text(L"PaneTitle", tab == L"Diff"
      ? (english ? L"Changes" : L"文件变更")
                           : tab == L"Console" ? (english ? L"Terminal" : L"终端")
                                               : L"");
        text(L"PaneNote", L"");
        updateDiff();
        syncPage();
        layout();
        if (!has)
        {
            text(L"Details", L"");
            return;
        }
        auto t = selected;
        auto path = get(t, L"worktree");
        C::ToolTipService::SetToolTip(control<C::TextBlock>(L"Branch"), box_value(hstring(path)));
        drawThread(t);
        wstring notices;
        std::map<wstring, wstring> alerts;
        for (auto a : t.GetNamedArray(L"notices", JsonArray()))
        {
            wstring alert = a.GetString().c_str();
            auto key = alert.substr(0, alert.find(L':'));
            if (key == L"TIMEOUT")
                alerts[key] = english ? L"Run time limit reached" : L"已达到单次运行时限";
            else if (alert.ends_with(L":80") || alert.ends_with(L":100"))
            {
                wstring scope = key == L"day"
     ? (english ? L"Project daily budget" : L"项目日预算")
                                : key == L"month" ? (english ? L"Monthly budget" : L"本机月预算")
                                                  : (english ? L"Task budget" : L"任务预算");
                alerts[key] =
                    scope + (alert.ends_with(L":100") ? (english ? L" reached. Review limits before continuing."
                                                                 : L"已达上限，请调整预算后再继续。")
                                                      : (english ? L" reached 80%" : L"已达到 80% 提醒线"));
            }
        }
        for (auto const &[key, alert] : alerts)
            notices += (notices.empty() ? L""s : L"\n"s) + alert;
        text(L"Notice", notices);
        show(L"NoticePanel", !notices.empty());
        button(L"Export").IsEnabled(ready && t.GetNamedArray(L"reports").Size() > 0);
        renderApproval();
        button(L"Auto").IsEnabled(ready && !busy(state));
        button(L"Auto").Content(
            box_value(hstring(t.GetNamedNumber(L"autoRepair", 0) > 0
                                  ? (english ? L"Disable auto-fix" : L"关闭自动修复")
                                  : (english ? L"Enable auto-fix ≤ 2" : L"启用自动修复 ≤ 2 次"))));
        button(L"Repair").IsEnabled(ready && state == L"check_failed");
        button(L"Stop").IsEnabled(ready && (state == L"running" || state == L"queued" ||
                                            state == L"verifying" || state == L"waiting_approval"));
        button(L"Accept").IsEnabled(ready && state == L"needs_review");
        if (!pinned.empty())
            for (auto item : tasks)
            {
                auto other = item.GetObject();
                if (get(other, L"id") == pinned)
                {
                    wstring second = get(other, L"title") + L" · " + label(get(other, L"status")) + L"\n";
                    second += messages(other);
                    text(L"OtherLog", second);
                }
            }
        if (tab == L"Console")
        {
            text(L"Details", output[get(t, L"id")]);
            if (clippedLogs.contains(logTask))
                text(L"PaneNote",
                     english ? L"Showing the latest 64,000 characters." : L"仅保留最近的 64,000 个字符。");
            scrollLog();
        }
        if (!chat && tab == L"Checks")
        {
            text(L"Details", L"");
            renderChecks(t);
        }
    }
    int64_t lastSnapshot = -1;
#include "Views/Connection.inl"
    void refresh(wstring select = L"")
    {
        if (!ready)
            return;
        refreshing = true;
        updates.Stop();
        auto serial = ++request;
        auto api = service;
        auto q = queue;
        auto view = tab;
        bool loadUsage = page == L"Usage";
        bool loadSpend = page == L"Options" && pref == L"Pref3" && selected;
        auto key = select.empty() && selected ? get(selected, L"id") : select;
        auto query = page != L"Workspace" || (newTask && key.empty())
                         ? L"tasks"s
                         : L"tasks?conversation=" + (key.empty() ? L"first"s : key);
        std::thread([=, this] {
            init_apartment();
            try
            {
                auto snapshot = api->call(query);
                auto items = snapshot.GetNamedArray(L"tasks");
                wstring details;
                bool truncated = false, unavailable = false;
                if (view == L"Diff" && !key.empty())
                {
                    // Git errors must not block task events, especially pending approvals.
                    try
                    {
                        auto diff = api->call(L"tasks/" + key + L"/diff");
                        details = get(diff, L"diff");
                        truncated = diff.GetNamedBoolean(L"truncated");
                    }
                    catch (hresult_error const &)
                    {
                        unavailable = true;
                    }
                }
                JsonObject spend{nullptr};
                if (loadSpend)
                {
                    try
                    {
                        spend = api->call(L"usage?taskId=" + key);
                    }
                    catch (hresult_error const &)
                    {
                        // Cost display is optional. Still apply the task snapshot.
                    }
                }
                JsonArray usageRows;
                if (loadUsage)
                    usageRows = api->call(L"usage").GetNamedArray(L"rows");
                q.TryEnqueue([=, this] {
                    if (serial != request)
                        return;
                    refreshing = false;
                    auto seq = (int64_t)snapshot.GetNamedNumber(L"lastEventSeq");
                    // Keep focused task and artifact controls alive across no-op refreshes.
                    if (seq == lastSnapshot && page != L"Workspace" && !loadUsage && !loadSpend &&
                        select.empty())
                    {
                        text(L"Status", english ? L"Ready" : L"就绪");
                        return;
                    }
                    lastSnapshot = seq;
                    tasks = items;
                    if (loadSpend && sessionId() == key)
                    {
                        spending = spend;
                        spendingTask = key;
                    }
                    if (snapshot.HasKey(L"runUsage"))
                    {
                        auto usage = snapshot.GetNamedObject(L"runUsage");
                        if (usage.Stringify() != runUsage.Stringify())
                            paintedThread.clear();
                        runUsage = usage;
                    }
                    if (snapshot.HasKey(L"conversation"))
                        mergeThread(snapshot.GetNamedObject(L"conversation"));
                    if (loadUsage)
                        ledger = usageRows;
                    for (auto item : tasks)
                        if (get(item.GetObject(), L"id") == key || (!newTask && !selected && key.empty()))
                        {
                            if (!selected)
                            {
                                pane = true;
                                goal().Text(L"");
                            }
                            selected = item.GetObject();
                            changeProject(get(selected, L"projectId"));
                        }
                    render();
                    if (view == L"Diff" && tab == view && key == sessionId() && selected)
                    {
                        if (!diffReady || diffText != details || diffTruncated != truncated ||
                            diffUnavailable != unavailable)
                        {
                            diffText = details;
                            diffTruncated = truncated;
                            diffUnavailable = unavailable;
                            diffReady = !unavailable;
                            diffPaint.clear();
                            if (details.empty())
                                stack(L"DiffFiles").Children().Clear();
                        }
                        updateDiff();
                    }
                    text(L"Status", english ? L"Ready" : L"就绪");
                });
            }
            catch (hresult_error const &e)
            {
                q.TryEnqueue([this, serial, msg = e.message()] {
                    if (serial != request)
                        return;
                    refreshing = false;
                    actionError(wstring(msg));
                });
            }
        }).detach();
    }
    JsonArray channels;
    void restoreModel(hstring const &value)
    {
        auto box = control<C::ComboBox>(L"ComposerModel");
        auto items = box.Items();
        for (uint32_t i = 0; i < items.Size(); ++i)
            if (unbox_value<hstring>(items.GetAt(i)) == value)
            {
                box.SelectedIndex(i);
                return;
            }
        box.SelectedIndex(-1);
        box.Text(value);
    }
    void loadModels(int index)
    {
        auto model = control<C::ComboBox>(L"ComposerModel");
        model.Items().Clear();
        model.Text(L"");
        if (index <= 0 || index > (int)channels.Size())
            return;
        auto channel = channels.GetAt(index - 1).GetObject();
        std::set<wstring> unique;
        auto add = [&](wstring const &id) {
            if (!id.empty() && unique.insert(id).second)
                model.Items().Append(box_value(hstring(id)));
        };
        add(get(channel, L"model"));
        if (get(channel, L"protocol") == L"responses")
        {
            auto url = channel.HasKey(L"options") ? get(channel.GetNamedObject(L"options"), L"responses") : L""s;
            auto local = localCodexModel(url.empty() ? get(channel, L"base") : url);
            if (!local.empty())
                add(wstring(to_hstring(local)));
        }
        for (auto row : tasks)
        {
            auto task = row.GetObject();
            if (get(task, L"provider") == get(channel, L"id") &&
                task.GetNamedNumber(L"providerVersion", 0) == channel.GetNamedNumber(L"version"))
                add(get(task, L"model"));
        }
        if (channel.HasKey(L"models"))
            for (auto value : channel.GetNamedArray(L"models"))
                add(wstring(value.GetString()));
        if (!get(channel, L"model").empty())
            model.SelectedIndex(0);
    }
    void loadChannels(JsonArray items)
    {
        channels = items;
        auto picker = control<C::ComboBox>(L"ComposerChannel");
        picker.Items().Clear();
        auto label = hstring(english ? L"Default CLI login" : L"CLI 默认认证");
        picker.Items().Append(box_value(label));
        std::map<wstring, int> counts;
        for (auto value : channels)
            ++counts[get(value.GetObject(), L"name")];
        for (auto value : channels)
        {
            auto p = value.GetObject();
            auto name = get(p, L"name");
            auto label = name;
            if (!get(p, L"model").empty())
                label += L" · " + get(p, L"model");
            if (counts[name] > 1)
                name = label;
            picker.Items().Append(box_value(hstring(name)));
        }
        picker.SelectedIndex(0);
        drawProviders();
        fitComposer();
    }
    void connect(bool resume = false)
    {
        if (connecting)
            return;
        connecting = true;
        showConnection();
        auto api = service;
        auto q = queue;
        std::thread([=, this] {
            init_apartment();
            try
            {
                if (!resume)
                    api->start(dataDir, demo);
                auto health = api->call(L"health");
                auto availableChannels = api->call(L"providers").GetNamedArray(L"providers");
                if (!demo && !resume)
                    std::thread(broker, api, !isolatedProfile).detach();
                auto agents = api->call(L"agents").GetNamedArray(L"agents");
                auto ps = api->call(L"projects").GetNamedArray(L"projects");
                JsonObject p{nullptr};
                if (ps.Size())
                    p = ps.GetAt(ps.Size() - 1).GetObject();
                else if (demo)
                {
                    JsonObject b;
                    version(b, 0);
                    b.SetNamedValue(L"trusted", JsonValue::CreateBooleanValue(true));
                    p = api->call(L"projects", b).GetNamedObject(L"project");
                }
                auto cursor = static_cast<uint64_t>(api->call(L"tasks").GetNamedNumber(L"lastEventSeq"));
                q.TryEnqueue([=, this] {
                    if (service != api)
                        return;
                    auto previousAgent = agent().SelectedIndex();
                    auto previousProject = project || resume || recovering || selected ? activeProjectId() : restoreProject;
                    auto previousModel = control<C::ComboBox>(L"ComposerModel").Text();
                    auto previousChannel = control<C::ComboBox>(L"ComposerChannel").SelectedIndex();
                    auto channelId = previousChannel > 0 && previousChannel <= (int)channels.Size()
                                         ? get(channels.GetAt(previousChannel - 1).GetObject(), L"id")
                                         : L""s;
                    ready = true;
                    gitReady = health.GetNamedBoolean(L"git");
                    connecting = false;
                    recovering = mismatch = streamOnly = refreshing = false;
                    showConnection();
                    if (!demo)
                        channelBusy(false);
                    project = previousProject == L"chat" ? nullptr : p;
                    projects = ps;
                    for (auto v : projects)
                        if (get(v.GetObject(), L"id") == previousProject)
                            project = v.GetObject();
                    if (demo && !projects.Size())
                        projects.Append(p);
                    syncProjectPicker(true);
                    readBranches();
                    if (!demo)
                        cliModel = to_hstring(localCodexModel(L"")).c_str();
                    installed = agents;
                    loadChannels(availableChannels);
                    catalogLoading = false;
                    if (pref == L"Pref4")
                        reloadProviders();
                    // Reconcile a committed save whose response was lost on disconnect.
                    if (channelEditing)
                    {
                        for (auto value : channels)
                            if (get(value.GetObject(), L"id") == editingId)
                                editingProvider = value.GetObject();
                        checkStoredKey();
                        channelControls();
                    }
                    for (uint32_t i = 0; i < channels.Size(); ++i)
                        if (get(channels.GetAt(i).GetObject(), L"id") == channelId)
                        {
                            control<C::ComboBox>(L"ComposerChannel").SelectedIndex(i + 1);
                            restoreModel(previousModel);
                            break;
                        }
                    auto previousName =
                        previousAgent < 0 ? L""s : wstring(unbox_value<hstring>(agent().SelectedItem()));
                    agent().Items().Clear();
                    for (auto a : agents)
                        if (a.GetObject().GetNamedBoolean(L"available"))
                            agent().Items().Append(demo ? box_value(L"A · 计费")
                                                        : box_value(a.GetObject().GetNamedString(L"id")));
                    if (demo)
                        agent().Items().Append(box_value(L"B · 文案"));
                    if (agent().Items().Size())
                    {
                        agent().SelectedIndex(0);
                        for (uint32_t i = 0; i < agent().Items().Size(); ++i)
                            if (demo ? previousAgent == (int)i
                                     : unbox_value<hstring>(agent().Items().GetAt(i)) == previousName)
                                agent().SelectedIndex(i);
                    }
                    else
                        text(L"Hint", english ? L"Install Codex or Claude Code to start a task."
                                              : L"未找到可用 CLI，请安装 Codex 或 Claude Code。");
                    if (!health.GetNamedBoolean(L"git"))
                        text(L"Hint", english ? L"Install Git for Windows and reopen the app."
                                              : L"请安装 Git for Windows 后重启。");
                    if (isChat() && !selected && channels.Size() == 1 && previousChannel < 0)
                        control<C::ComboBox>(L"ComposerChannel").SelectedIndex(1);
                    auto initialTask = restoreProject == activeProjectId() ? restoreTask : L""s;
                    if (!restoreProject.empty() && initialTask.empty())
                        newTask = true;
                    restoreTask.clear();
                    restoreProject.clear();
                    refresh(initialTask);
                });
                api->call(L"events?after=" + std::to_wstring(cursor), nullptr, [=, this](JsonObject) {
                    q.TryEnqueue([this, api] {
                        if (api == service)
                            scheduleRefresh();
                    });
                });
            }
            catch (hresult_error const &e)
            {
                diagnostic("service", e.code());
                if (api->process.h)
                    WaitForSingleObject(api->process.h, 200);
                bool incompatible = e.message() == L"Protocol mismatch";
                q.TryEnqueue([this, api, incompatible] { offline(api, incompatible); });
                return;
            }
            catch (...)
            {
                diagnostic("service error");
            }
            if (api->process.h)
                WaitForSingleObject(api->process.h, 200);
            q.TryEnqueue([this, api] { offline(api, false); });
        }).detach();
    }
#include "Views/Pages.inl"
#include "Views/Commands.inl"
#include "Views/Input.inl"
    void shortcut(
        winrt::Windows::System::VirtualKey key, wstring command,
        winrt::Windows::System::VirtualKeyModifiers mods = winrt::Windows::System::VirtualKeyModifiers::Control)
    {
        X::Input::KeyboardAccelerator a;
        a.Key(key);
        a.Modifiers(mods);
        a.Invoked([this, command](auto &&, auto &&args) {
            if (inputBusy() || (command != L"Dismiss" &&
                                control<C::TextBox>(L"Line").FocusState() != X::FocusState::Unfocused))
                return;
            auto search = control<C::TextBox>(L"Search");
            if (smallNav && command == L"Stop")
                return;
            if (command == L"Stop" && (page != L"Workspace" || !selected || !button(L"Stop").IsEnabled() ||
                                       button(L"Stop").Visibility() != X::Visibility::Visible))
                return;
            if (command == L"SavePlan" && (page != L"Schedule" || !editingPlan))
                return;
            if (command == L"Dismiss")
            {
                if (!lastError.empty())
                    actionError(L"");
                else if (search.FocusState() != X::FocusState::Unfocused)
                {
                    if (!search.Text().empty())
                        search.Text(L"");
                    else
                    {
                        smallNav = false;
                        layout();
                        focusEditor();
                    }
                }
                else if (smallNav && root.ActualWidth() < 760)
                {
                    smallNav = false;
                    layout();
                    button(L"Sidebar").Focus(X::FocusState::Keyboard);
                }
                else if (pane && root.ActualWidth() < 740)
                    action(L"HidePane");
                else if (page == L"Options" && pref == L"Pref4" && !channelSaving &&
                         control<C::StackPanel>(L"ChannelEditor").Visibility() == X::Visibility::Visible)
                    action(L"CancelChannel");
                else if (page == L"Market" && detail >= 0)
                    action(L"CloseTemplate");
                else if (page == L"Market" && !control<C::TextBox>(L"MarketSearch").Text().empty())
                    control<C::TextBox>(L"MarketSearch").Text(L"");
                else if (page == L"Options")
                    action(L"Done");
                else
                    return;
                args.Handled(true);
                return;
            }
            args.Handled(true);
            if (command == L"New")
            {
                action(L"New");
            }
            else if (command == L"Search")
            {
                if (control<C::Grid>(L"Nav").Visibility() != X::Visibility::Visible)
                    action(L"Sidebar");
                historyOpen = true;
                drawHistory();
                search.Focus(X::FocusState::Keyboard);
                search.SelectAll();
            }
            else if (command == L"Options")
            {
                if (page != L"Options")
                    action(command);
                queue.TryEnqueue([this] {
                    if (page == L"Options")
                    {
                        root.UpdateLayout();
                        button(hstring(pref)).Focus(X::FocusState::Keyboard);
                    }
                });
            }
            else
                action(command);
        });
        root.KeyboardAccelerators().Append(a);
    }
    void action(wstring name, wstring approvalId = L"", wstring reviewReason = L"")
    {
        if (name == L"Accept")
        {
            reviewCurrent();
            return;
        }
        if (name == L"ToggleHistory")
        {
            historyOpen = !historyOpen;
            drawHistory();
            if (historyOpen)
                reveal(control<C::Grid>(L"RecentTasks"));
            return;
        }
        if (name == L"DismissError")
        {
            actionError(L"");
            focusEditor();
            return;
        }
        if (!lastError.empty() && name != L"Language" && name != L"SetLang")
            actionError(L"");
        if ((name == L"Send" || name == L"Start") && goal().Text().size() > 16000)
        {
            actionError(L"TOO_LONG");
            return;
        }
        if (name == L"DiffMode")
        {
            rawDiff = !rawDiff;
            updateDiff();
            control<C::ScrollViewer>(L"LogView").ChangeView(nullptr, 0., nullptr, true);
            return;
        }
        if (name == L"LogLatest")
        {
            followLog = true;
            scrollLog();
            return;
        }
        if (name == L"Reconnect")
        {
            reconnect();
            return;
        }
        if (name == L"More")
        {
            if (selected)
                taskMenu(selected).ShowAt(button(L"More"));
            return;
        }
        if (name == L"Earlier")
        {
            earlier();
            return;
        }
        if (name == L"Latest")
        {
            scrollEnd();
            return;
        }
        if (pageCommand(name))
            return;
        if ((name == L"Send" || name == L"Start") &&
            (!canSubmit() || page != L"Workspace" ||
             wstring(goal().Text()).find_first_not_of(L" \t\r\n") == wstring::npos ||
             (selected && busy(get(selected, L"status")))))
            return;
        if (name == L"Choose")
            name = L"Open";
        if (name == L"ShellTab")
            name = L"Console";
        if (name == L"New")
        {
            compactDetails = false;
            selectTask(nullptr);
            goal().Focus(X::FocusState::Keyboard);
            return;
        }
        if (name == L"Send" && !selected)
            name = L"Start";
        if (name == L"Sidebar")
        {
            if (root.ActualWidth() < 760)
            {
                smallNav = !smallNav;
                pane = false;
            }
            else if (root.ActualWidth() < 1030 && pane)
            {
                pane = false;
                nav = true;
            }
            else
                nav = !nav;
            layout();
            reveal(control<C::Grid>(L"Nav"), true);
            if (smallNav)
                button(L"New").Focus(X::FocusState::Keyboard);
            else if (root.ActualWidth() < 760)
                button(L"Sidebar").Focus(X::FocusState::Keyboard);
            if (root.ActualWidth() >= 760)
                savePreferences();
            return;
        }
        if (isChat() && (name == L"Inspector" || name == L"Console" || name == L"Diff" ||
                         name == L"Checks" || name == L"Split"))
            return;
        if (name == L"Inspector" || name == L"HidePane")
        {
            pane = name == L"Inspector" && !pane;
            compactDetails = pane && singleColumn();
            layout();
            if (pane)
                reveal(control<C::Border>(L"RightPane"));
            if (singleColumn() && pane)
                button(L"HidePane").Focus(X::FocusState::Keyboard);
            else if (name == L"HidePane")
                button(L"Inspector").Focus(X::FocusState::Keyboard);
            return;
        }

        if (name == L"Language")
        {
            english = !english;
            savePreferences();
            localize();
            auto channelsBox = control<C::ComboBox>(L"ComposerChannel");
            if (channelsBox.Items().Size())
            {
                auto index = channelsBox.SelectedIndex();
                auto label = hstring(english ? L"Default CLI login" : L"CLI 默认认证");
                channelsBox.Items().SetAt(0, box_value(label));
                channelsBox.SelectedIndex(index);
                drawProviders();
            }
            actionError(lastError);
            showConnection();
            render();
            refresh();
            return;
        }
        if (name == L"Split" && selected)
        {
            pinned = pinned.empty() ? get(selected, L"id") : L"";
            root.FindName(L"OtherColumn")
                .as<C::ColumnDefinition>()
                .Width({pinned.empty() ? 0.0 : 1.0, X::GridUnitType::Star});
            render();
            return;
        }
        if (name == L"Enter" || name == L"Break" || name == L"EndShell")
        {
            if (!selected)
                return;
            auto id = get(selected, L"id");
            if (!terminals.count(id))
                return;
            try
            {
                if (name == L"EndShell")
                {
                    terminals.erase(id);
                    tab = L"Checks";
                    render();
                    refresh();
                    return;
                }
                if (name == L"Break")
                {
                    terminals[id]->send("\x03");
                    return;
                }
                auto box = control<C::TextBox>(L"Line");
                auto line = to_string(box.Text());
                if (line.find_first_of("\r\n") != line.npos &&
                    MessageBoxW(hwnd, english ? L"Run multiple lines?" : L"执行多行输入？", L"Outman",
                                MB_YESNO | MB_DEFBUTTON2) != IDYES)
                    return;
                terminals[id]->send(line + "\r");
                box.Text(L"");
            }
            catch (...)
            {
                text(L"Status", english ? L"Terminal disconnected" : L"终端已断开");
            }
            return;
        }
        if (name == L"Theme")
        {
            chooseTheme(root.ActualTheme() == X::ElementTheme::Dark ? X::ElementTheme::Light
                                                                    : X::ElementTheme::Dark);
            refresh();
            return;
        }
        if (!ready)
        {
            if (name == L"Refresh" && !connecting)
            {
                reconnect();
            }
            return;
        }
        if (name == L"Diff" || name == L"Checks")
        {
            pane = !!selected;
            compactDetails = singleColumn();
            bool transitioning = tab != name;
            tab = name;
            diffUnavailable = false;
            render();
            if (transitioning)
                reveal(control<C::ScrollViewer>(L"LogView"));
            refresh();
            return;
        }
        if (name == L"Refresh")
        {
            readBranches();
            refresh();
            return;
        }
        if (name == L"Allow" || name == L"Deny")
        {
            auto a = pendingApproval();
            if (!submittingApproval.empty())
                return;
            if (!a || !stillPending(a) || (!approvalId.empty() && get(a, L"id") != approvalId))
            {
                actionError(L"STALE_APPROVAL");
                return;
            }
            if (name == L"Allow" && approvalId.empty())
            {
                confirmApproval(a);
                return;
            }
            approvalId = get(a, L"id");
            submittingApproval = approvalId;
            renderApproval();
        }
        auto t = selected;
        auto p = project;
        wstring value = goal().Text().c_str(), path, adapter;
        if (agent().SelectedIndex() >= 0)
            adapter = demo ? (agent().SelectedIndex() == 1 ? L"B · 文案"s : L"A · 计费"s)
                           : wstring(unbox_value<hstring>(agent().SelectedItem()));
        auto read = [this](hstring id) { return wstring(control<C::TextBox>(id).Text()); };
        auto baseRef = read(L"BaseRef"), newTitle = read(L"TaskName"), cap = read(L"Cap"),
             seconds = read(L"Seconds");
        auto checked = [this](hstring name) {
            auto value = control<C::CheckBox>(name).IsChecked();
            return value && value.Value();
        };
        double channelVersion = 0;
        wstring channelId, chosenModel, expectedTarget, rates = read(L"Rates");
        auto idx = control<C::ComboBox>(L"ComposerChannel").SelectedIndex();
        if (idx > 0 && idx <= (int)channels.Size())
        {
            auto chosen = channels.GetAt(idx - 1).GetObject();
            if (name == L"Start" && (get(chosen,L"protocol") == L"responses" ? L"codex" : L"claude") != adapter)
            {
                actionError(L"CHANNEL_UNAVAILABLE");
                return;
            }
            channelId = get(chosen, L"id");
            channelVersion = chosen.GetNamedNumber(L"version");
            if (name == L"Start")
            {
                auto model = control<C::ComboBox>(L"ComposerModel");
                expectedTarget = CredentialStore::target(chosen);
                chosenModel = model.Text();
                if (!codexModel::valid(to_string(hstring(chosenModel))))
                {
                    actionError(L"INVALID_MODEL");
                    model.Focus(X::FocusState::Keyboard);
                    return;
                }
            }
        }
        bool chat = isChat();
        bool testNode = !chat && checked(L"TestNode"), gitStatus = !chat && checked(L"GitStatus");
        bool configureRun = (name == L"Start" || name == L"Send") && codexComposer();
        auto options = configureRun ? settingsByDraft[draftKey()] : ComposerSettings{};
        if (configureRun)
            reconcileOptions(options, activeOptions());
        if (chat)
        {
            options.permission = 0;
            options.plan = false;
        }
        bool fullAccess = configureRun && !options.plan && options.permission == 3;
        if (fullAccess && MessageBoxW(hwnd,
                english ? L"Allow full access for this turn? Codex can change files outside the workspace and use the network without additional approval."
                        : L"允许本轮完全访问？Codex 可修改工作区外的文件并访问网络，执行时不再逐项确认。",
                L"Outman", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
            return;
        if (name == L"Budget" && !checkLimits())
            return;
        if (name == L"AddChannel")
        {
            saveChannel();
            return;
        }
        else if (name == L"CLI")
        {
            path = folder(true);
            if (path.empty() || MessageBoxW(hwnd, (L"信任并执行此程序的 --version？\n" + path).c_str(),
                                            L"Outman", MB_YESNO | MB_DEFBUTTON2) != IDYES)
                return;
        }
        else if (name == L"CodexLogin" || name == L"CodexApiKeyLogin")
        {
            if (!openCodexLogin(name == L"CodexApiKeyLogin"))
                throw hresult_error(E_FAIL, L"无法打开登录终端");
            text(L"Status", english ? L"Login terminal opened" : L"已打开登录终端");
            return;
        }
        else if (name == L"CodexAuthRefresh")
        {
            auto api = service;
            auto q = queue;
            std::thread([this, api, q] {
                init_apartment();
                try
                {
                    auto updated = api->call(L"agents").GetNamedArray(L"agents");
                    q.TryEnqueue([this, api, updated] {
                        if (api != service)
                            return;
                        installed = updated;
                        drawSettings();
                        text(L"Status", english ? L"Connection status refreshed" : L"连接状态已刷新");
                    });
                }
                catch (...)
                {
                    q.TryEnqueue([this] { actionError(L"OPERATION_FAILED"); });
                }
            }).detach();
            return;
        }
        else if (name == L"Open")
        {
            if (!dialogOpen)
                confirmProject(folder());
            return;
        }
        else if (name == L"Start")
        {
            if (!demo && (testNode || gitStatus) &&
                MessageBoxW(hwnd,
                            (L"允许在任务目录执行选定检查？\n"s + (testNode ? L"node --test\n" : L"") +
                             (gitStatus ? L"git status --short" : L""))
                                .c_str(),
                            L"Outman", MB_YESNO | MB_DEFBUTTON2) != IDYES)
                return;
            if ((!p && (!chat || channelId.empty())) || adapter.empty() || value.empty())
            {
                actionError(L"NO_PROJECT");
                return;
            }
        }
        else if (!t)
            return;
        if (name == L"Start" || name == L"Send")
        {
            submittingMessage = true;
            updateDraft();
        }
        auto api = service;
        auto q = queue;
        text(L"Status", english ? L"Working…" : L"处理中…");
        std::thread([=, this]() mutable {
            init_apartment();
            try
            {
                JsonObject b;
                if (name == L"CLI")
                {
                    auto filename = fs::path(path).stem().wstring();
                    if (filename != L"codex" && filename != L"claude")
                        throw hresult_error(E_FAIL, L"请选择 codex.exe 或 claude.exe");
                    version(b, 0);
                    for (auto item : api->call(L"agents").GetNamedArray(L"paths"))
                        if (get(item.GetObject(), L"id") == filename)
                            version(b, item.GetObject().GetNamedNumber(L"version"));
                    field(b, L"file", path);
                    b.SetNamedValue(L"confirmed", JsonValue::CreateBooleanValue(true));
                    api->call(L"agents/" + filename, b);
                    auto updated = api->call(L"agents").GetNamedArray(L"agents");
                    q.TryEnqueue([this, updated] {
                        installed = updated;
                        if (page == L"Options")
                            drawSettings();
                        agent().Items().Clear();
                        for (auto a : updated)
                            if (a.GetObject().GetNamedBoolean(L"available"))
                                agent().Items().Append(box_value(a.GetObject().GetNamedString(L"id")));
                        if (agent().Items().Size())
                            agent().SelectedIndex(0);
                        render();
                        text(L"Status", english ? L"CLI updated" : L"CLI 已更新");
                    });
                    return;
                }
                if (name == L"Console")
                {
                    auto key = get(t, L"id");
                    auto info = api->call(L"tasks/" + key + L"/terminal");
                    q.TryEnqueue([=, this] {
                        if (service != api || !ready || page != L"Workspace" || !selected ||
                            get(selected, L"id") != key)
                            return;
                        try
                        {
                            if (!terminals.count(key))
                            {
                                auto shell = std::make_unique<Terminal>();
                                shell->start(get(info, L"worktree"), [=, this](auto chunk) {
                                    q.TryEnqueue([=, this] {
                                        auto &s = output[key];
                                        auto value = to_hstring(chunk);
                                        if (transcript::appendLog(s, value))
                                            clippedLogs.insert(key);
                                        if (tab == L"Console" && sessionId() == key && !logUpdates.IsRunning())
                                            logUpdates.Start();
                                    });
                                });
                                terminals.emplace(key, std::move(shell));
                            }
                            pane = true;
                            compactDetails = singleColumn();
                            tab = L"Console";
                            render();
                            control<C::TextBox>(L"Line").Focus(X::FocusState::Programmatic);
                            text(L"Status", info.GetNamedBoolean(L"active")
                                                ? (english ? L"Task running in parallel" : L"任务正在并行修改")
                                                : (english ? L"Ready" : L"就绪"));
                        }
                        catch (...)
                        {
                            text(L"Status", english ? L"Terminal unavailable" : L"终端不可用");
                        }
                    });
                    return;
                }
                if (name == L"Start")
                {
                    field(b, L"goal", value);
                    field(b, L"agent", adapter);
                    if (!demo)
                    {
                        if (!chat)
                            field(b, L"base", baseRef);
                        if (!channelId.empty())
                        {
                            field(b, L"provider", channelId);
                            field(b, L"model", chosenModel);
                            b.SetNamedValue(L"providerVersion", JsonValue::CreateNumberValue(channelVersion));
                        }
                        JsonArray ids;
                        if (testNode)
                            ids.Append(JsonValue::CreateStringValue(L"node-test"));
                        if (gitStatus)
                            ids.Append(JsonValue::CreateStringValue(L"git-status"));
                        if (!chat)
                        {
                            b.SetNamedValue(L"checkIds", ids);
                            b.SetNamedValue(L"confirmed", JsonValue::CreateBooleanValue(true));
                        }
                    }
                    if (demo && adapter == L"B · 文案")
                        field(b, L"mode", L"copy");
                    version(b, chat ? 0 : p.GetNamedNumber(L"version"));
                    auto endpoint = chat ? L"chats"s : L"projects/" + get(p, L"id") + L"/tasks";
                    t = api->call(endpoint, b).GetNamedObject(L"task");
                    if (!demo && (get(t, L"provider") != channelId || get(t, L"agent") != adapter ||
                                  (!channelId.empty() && get(t, L"model") != chosenModel)))
                        throw hresult_error(E_FAIL, L"CHANNEL_UNAVAILABLE");
                    b = JsonObject();
                }
                auto id = get(t, L"id");
                version(b, t.GetNamedNumber(L"version"));
                auto url = L"tasks/" + id + L"/";
                if (name == L"Rename")
                {
                    url += L"settings";
                    field(b, L"title", newTitle);
                }
                else if (name == L"Budget")
                {
                    url += L"budget";
                    auto number = [](wstring s) {
                        if (limits::amount(s) < 0)
                            throw hresult_error(E_FAIL, L"请输入正整数");
                        return JsonValue::CreateNumberValue(static_cast<double>(limits::amount(s)));
                    };
                    if (!rates.empty())
                    {
                        std::wistringstream parts(rates);
                        JsonObject values, price;
                        wstring part;
                        for (auto key : {L"input", L"read", L"write", L"output"})
                        {
                            if (!std::getline(parts, part, L','))
                                throw hresult_error(E_FAIL, L"需要四个价格");
                            values.SetNamedValue(key, number(part));
                        }
                        if (!parts.eof())
                            throw hresult_error(E_FAIL, L"需要四个价格");
                        price.SetNamedValue(L"rates", values);
                        b.SetNamedValue(L"price", price);
                    }
                    if (!seconds.empty())
                        b.SetNamedValue(L"seconds", number(seconds));
                    if (!cap.empty())
                        b.SetNamedValue(L"task", number(cap));
                }
                else if (name == L"Archive" || name == L"Auto")
                {
                    url += L"settings";
                    if (name == L"Archive")
                        b.SetNamedValue(L"archived",
                                        JsonValue::CreateBooleanValue(!t.GetNamedBoolean(L"archived")));
                    else
                        b.SetNamedValue(L"autoRepair", JsonValue::CreateNumberValue(
                                                           t.GetNamedNumber(L"autoRepair", 0) > 0 ? 0 : 2));
                }
                else if (name == L"Allow" || name == L"Deny")
                {
                    for (auto item : t.GetNamedArray(L"approvals"))
                    {
                        auto a = item.GetObject();
                        if (a.HasKey(L"decision") || get(a, L"id") != approvalId)
                            continue;
                        url = L"approvals/" + get(a, L"id") + L"/decision";
                        field(b, L"taskId", id);
                        field(b, L"native", get(a, L"native"));
                        field(b, L"runId", get(a, L"runId"));
                        field(b, L"decision", name == L"Allow" ? L"allow" : L"deny");
                        break;
                    }
                    if (!url.starts_with(L"approvals/"))
                        throw hresult_error(E_FAIL, L"STALE_APPROVAL");
                }
                else if (name == L"Retry")
                    url += L"checks";
                else if (name == L"Stop")
                {
                    auto runs = t.GetNamedArray(L"runs");
                    if (!runs.Size())
                        throw hresult_error(E_FAIL, L"没有活动运行");
                    url = L"runs/" + get(runs.GetAt(runs.Size() - 1).GetObject(), L"id") + L"/interrupt";
                    field(b, L"taskId", id);
                }
                else if (name == L"Export")
                {
                    auto report = api->call(url + L"export");
                    q.TryEnqueue([this, report] {
                        try
                        {
                            saveMarkdown(get(report, L"markdown"));
                            refresh();
                        }
                        catch (...)
                        {
                            actionError(L"保存失败");
                        }
                    });
                    return;
                }
                else if (name == L"ApproveReview" || name == L"RejectReview")
                {
                    url += L"review";
                    auto reports = t.GetNamedArray(L"reports");
                    auto r = reports.GetAt(reports.Size() - 1).GetObject();
                    field(b, L"reportId", get(r, L"id"));
                    field(b, L"snapshotId", get(r, L"snapshotId"));
                    field(b, L"decision", name == L"ApproveReview" ? L"accepted" : L"rejected");
                    field(b, L"reason", reviewReason);
                }
                else if (name == L"Start" || name == L"Send" || name == L"Repair")
                {
                    url += L"runs";
                    if (name == L"Repair")
                        b.SetNamedValue(L"repair", JsonValue::CreateBooleanValue(true));
                    if (configureRun)
                    {
                        b.SetNamedValue(L"options", requestOptions(options));
                        if (fullAccess)
                            b.SetNamedValue(L"confirmFullAccess", JsonValue::CreateBooleanValue(true));
                    }
                    if (name == L"Send")
                        field(b, L"message", value);
                }
                else
                    return;
                if (url.ends_with(L"/runs") && !get(t, L"provider").empty())
                    submitRun(*api, t, b, expectedTarget);
                else
                    api->call(url, b);
                q.TryEnqueue([=, this] {
                    if (api != service || !ready)
                        return;
                    if (!approvalId.empty())
                    {
                        if (submittingApproval == approvalId)
                            submittingApproval.clear();
                        refresh();
                        return;
                    }
                    if (name == L"Start" || name == L"Send")
                    {
                        submittingMessage = false;
                        updateDraft();
                        if (name == L"Start" && !channelId.empty() && pick(L"ComposerChannel") == idx &&
                            get(channels.GetAt(idx - 1).GetObject(), L"id") == channelId)
                        {
                            auto models = control<C::ComboBox>(L"ComposerModel").Items();
                            bool found = false;
                            for (auto entry : models)
                                if (unbox_value<hstring>(entry) == chosenModel)
                                    found = true;
                            if (!found)
                                models.Append(box_value(hstring(chosenModel)));
                        }
                        auto source = name == L"Start" ? L"new/" + get(t, L"projectId") : id;
                        if (configureRun)
                        {
                            auto next = options;
                            if (fullAccess)
                                next.permission = 1;
                            settingsByDraft[id] = next;
                            if (name == L"Start")
                                settingsByDraft.erase(source);
                        }
                        if (draftKey() == source && wstring(goal().Text()) == value)
                            goal().Text(L"");
                        if (auto it = drafts.find(source); it != drafts.end() && it->second == value)
                            drafts.erase(it);
                        if (draftKey() != source || page != L"Workspace")
                        {
                            refresh();
                            return;
                        }
                        followTail = true;
                    }
                    if (name == L"Archive" || name == L"Budget" || name == L"Rename")
                    {
                        if (sessionId() == id && page == L"Options" && name == L"Budget" &&
                            control<C::TextBox>(L"Cap").Text() == cap &&
                            control<C::TextBox>(L"Seconds").Text() == seconds &&
                            control<C::TextBox>(L"Rates").Text() == rates)
                        {
                            for (auto key : {L"Cap", L"Seconds", L"Rates"})
                                control<C::TextBox>(key).Text(L"");
                            limitsSaved = true;
                            checkLimits();
                        }
                        refresh();
                        return;
                    }
                    pane = true;
                    newTask = false;
                    tab = L"Checks";
                    for (auto item : tasks)
                        if (get(item.GetObject(), L"id") == id)
                            selected = item.GetObject();
                    selected = t;
                    refresh(id);
                });
            }
            catch (hresult_error const &e)
            {
                q.TryEnqueue([this, api, approvalId, name, m = e.message()] {
                    if (api != service || !ready)
                        return;
                    if (name == L"Start" || name == L"Send")
                    {
                        submittingMessage = false;
                        updateDraft();
                    }
                    if (!approvalId.empty() && submittingApproval == approvalId)
                    {
                        submittingApproval.clear();
                        renderApproval();
                        refresh();
                    }
                    actionError(wstring(m));
                });
            }
        }).detach();
    }
    void OnLaunched(X::LaunchActivatedEventArgs const &)
    {
        try
        {
            UnhandledException([](auto &&, X::UnhandledExceptionEventArgs const &e) {
                diagnostic("unhandled XAML exception", e.Exception());
            });
            Resources().MergedDictionaries().Append(C::XamlControlsResources());
            window = X::Window();
            window.as<IWindowNative>()->get_WindowHandle(&hwnd);
            std::ifstream f(::base() / L"Workspace.xaml");
            std::string x((std::istreambuf_iterator<char>(f)), {});
            root = X::Markup::XamlReader::Load(to_hstring(x)).as<C::Grid>();
            auto mark = brandImage(IDB_OUTMAN);
            for (auto name : {L"TitleMark", L"WelcomeMark", L"LightMark", L"DarkMark", L"SystemMark"})
                control<C::Image>(name).Source(mark);
            control<C::Image>(L"ChannelLogo").Source(brandImage(IDB_CODEPROXY));
            loadPreferences();
            loadLocalLists();
            window.ExtendsContentIntoTitleBar(true);
            window.Content(root);
            window.SetTitleBar(control<C::Grid>(L"DragRegion"));
            queue = DispatcherQueue::GetForCurrentThread();
            connectFlow();
            connectUpdates();
            window.Title(demo ? L"Outman · 离线演示" : L"Outman");
            text(L"Mode", demo ? L"离线演示" : L"本机");
            text(L"Hint", demo ? L"模拟 Agent · 真实 Git 与 node --test · 首次检查将失败"
                               : L"必要上下文会发往所选模型提供方。未配置自动检查。");
            if (demo)
            {
                goal().Text(L"实现计费逻辑");
                button(L"Open").Visibility(X::Visibility::Collapsed);
            }
            if (demo)
            {
                for (auto n : {L"ProjectSettings", L"BaseRef", L"TestNode", L"GitStatus", L"CLI",
                               L"NewChannel", L"Rates"})
                    control<X::FrameworkElement>(n).Visibility(X::Visibility::Collapsed);
            }
            using Key = winrt::Windows::System::VirtualKey;
            using Mods = winrt::Windows::System::VirtualKeyModifiers;
            shortcut(Key::F6, L"Stop", Mods::Control | Mods::Shift);
            shortcut(Key::B, L"Sidebar");
            shortcut(Key::Left, L"GoBack", Mods::Menu);
            shortcut(Key::Right, L"GoForward", Mods::Menu);
            shortcut(Key::Escape, L"Dismiss", Mods::None);
            shortcut(Key::S, L"SavePlan", Mods::Control);
            shortcut(Key::N, L"New");
            shortcut(Key::K, L"Search");
            shortcut(static_cast<Key>(188), L"Options");
            localize();
            root.ActualThemeChanged([this](auto &&, auto &&) {
                updateChrome();
                render();
            });
            root.SizeChanged([this](auto &&, auto &&) { layout(); });
            control<C::Grid>(L"MainPanel").SizeChanged([this](auto &&, auto &&) { fitComposer(); });
            stack(L"CatalogCards").SizeChanged([this](auto &&, auto &&) {
                if (pref == L"Pref4" && providerColumns() != catalogColumns)
                    drawProviders();
            });
            render();
            control<C::TextBox>(L"MarketSearch").TextChanged([this](auto &&, auto &&) {
                detail = -1;
                drawCatalog();
            });
            control<C::ComboBox>(L"Scope").SelectionChanged([this](auto &&, auto &&) { drawUsage(); });
            for (auto name :
                 {L"WrapOn",        L"WrapOff",       L"MotionSystem", L"MotionOff",    L"NewChannel",
                  L"CancelChannel", L"ReloadProviders", L"EmptyAction",   L"FilesAll",     L"FilesLocal",   L"FilesChanges",
                  L"EmptyPlan",     L"WeekReset",     L"WeekDay0",     L"WeekDay1",     L"WeekDay2",
                  L"WeekDay3",      L"WeekDay4",      L"WeekDay5",     L"WeekDay6",     L"ResetMarket",
                  L"Pref0",         L"Pref1",         L"Pref2", L"Pref4", L"Pref3",        L"Earlier",
                  L"ToggleHistory", L"Latest",        L"New",          L"Overview",     L"Inbox",
                  L"Artifacts",     L"Schedule",      L"Market",       L"Usage",        L"Open",
                  L"Options",       L"Refresh",       L"Sidebar",      L"GoBack",       L"GoForward",
                  L"Split",         L"Console",       L"More",         L"Inspector",    L"Language",
                  L"Theme",         L"Allow",         L"Deny",         L"Stop",         L"Start",
                  L"Send",          L"Choose",        L"IdeaExplain",  L"IdeaTest",     L"IdeaDoc",
                  L"CreateTask",    L"AllTasks",      L"Pending",      L"ActiveFilter", L"Finished",
                  L"Archived",      L"Rows",          L"Board",        L"ImportFile",   L"ArtDocument",
                  L"ArtSlides",     L"ArtSheet",      L"ArtSite",      L"ArtCanvas",    L"ArtCode",
                  L"AddPlan",       L"SavePlan",      L"CancelPlan",   L"Preset0",      L"Preset1",
                  L"Preset2",       L"Preset3",       L"Preset4",      L"Preset5",      L"Discover",
                  L"Dev",           L"Design",        L"Writing",      L"Saved",        L"ApplyTemplate",
                  L"Favorite",      L"CloseTemplate", L"ExportUsage",  L"Day",          L"Week",
                  L"Month",         L"Quarter",       L"Year",         L"AnyTime",      L"ByAgent",
                  L"ByModel",       L"ByProject",     L"Done",         L"SetLight",     L"SetDark",
                  L"SetSystem",     L"SetLang",       L"SetZh",        L"CLI",          L"CodexLogin",
                  L"CodexApiKeyLogin", L"CodexAuthRefresh", L"AddChannel",
                  L"Rename",        L"Budget",        L"Checks",       L"Diff",         L"ShellTab",
                  L"HidePane",      L"Enter",         L"Break",        L"EndShell",     L"Auto",
                  L"Retry",         L"Export",        L"Repair",       L"Accept",       L"ReviewLimit",
                  L"Reconnect",     L"LogLatest",     L"DismissError", L"DiffMode",     L"Stat0",
                  L"Stat1",         L"Stat2",         L"Stat3"})

            {
                auto b = button(name);
                X::Automation::AutomationProperties::SetAutomationId(b, name);
                b.Click([this, name](auto &&, auto &&) {
                    try
                    {
                        action(name);
                    }
                    catch (hresult_error const &e)
                    {
                        actionError(wstring(e.message()));
                    }
                });
            }
            for (auto n : {L"Export", L"Accept", L"Repair", L"Stop"})
                button(n).IsEnabled(false);
            connectNavigationHover();
            connectInput();
            connectProviderEditor();
            connectProjects();
            connectPane();
            control<C::ComboBox>(L"ComposerChannel").SelectionChanged([this](auto &&, auto &&) {
                auto picker = control<C::ComboBox>(L"ComposerChannel");
                auto index = picker.SelectedIndex();
                if (index >= 0)
                    C::ToolTipService::SetToolTip(picker, picker.SelectedItem());
                show(L"ChannelFeedback", false);
                text(L"ModelFeedback", L"");
                loadModels(index);
                fitComposer();
                if (!demo && index>0 && index<=(int)channels.Size())
                {
                    auto protocol = get(channels.GetAt(index-1).GetObject(), L"protocol");
                    auto target = protocol==L"responses" ? L"codex" : L"claude";
                    for(uint32_t i=0; i<agent().Items().Size(); ++i)
                        if(unbox_value<hstring>(agent().Items().GetAt(i))==target)
                            agent().SelectedIndex(i);
                }
                channelControls();
                updateDraft();
            });
            for (auto id : {L"Cap", L"Seconds", L"Rates"})
                control<C::TextBox>(id).TextChanged([this](auto &&, auto &&) {
                    if (page == L"Options")
                    {
                        if (!control<C::TextBox>(L"Cap").Text().empty() ||
                            !control<C::TextBox>(L"Seconds").Text().empty() ||
                            !control<C::TextBox>(L"Rates").Text().empty())
                            limitsSaved = false;
                        checkLimits();
                    }
                });
            setupLogView();
            list().SelectionChanged([this](auto &&, auto &&) {
                auto i = list().SelectedIndex();
                if (!rendering && i >= 0 && i < (int)visible.size())
                {
                    auto t = visible[i];
                    selectTask(t);
                }
            });
            tray.saveWindow = [this] { savePreferences(); };
            tray.attach(hwnd, [this] { shutdown(); });
            MONITORINFO monitor{sizeof(MONITORINFO)};
            GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor);
            auto work = monitor.rcWork;
            auto dpi = (int)GetDpiForWindow(hwnd);
            auto width = std::min<int>(work.right - work.left, MulDiv(restoreWidth, dpi, 96));
            auto height = std::min<int>(work.bottom - work.top, MulDiv(restoreHeight, dpi, 96));
            SetWindowPos(hwnd, nullptr, work.left + (work.right - work.left - width) / 2,
                         work.top + (work.bottom - work.top - height) / 2, width, height, SWP_NOZORDER);
            updateChrome();
            window.Activate();
            goal().Focus(X::FocusState::Programmatic);
            if (restoreMaximized)
                ShowWindow(hwnd, SW_MAXIMIZE);
            connect();
        }
        catch (hresult_error const &e)
        {
            diagnostic("launch", e.code());
            Exit();
        }
    }
};
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR command, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    demo = wcsstr(command, L"--demo") != nullptr;
    wchar_t local[32768];
    GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768);
    dataDir = demo ? fs::temp_directory_path() / L"AgentWorkspace-Demo" : fs::path(local) / L"AgentWorkspace";
    if (auto test = wcsstr(command, L"--ui-test"))
    {
        isolatedProfile = true;
        wstring id(test + 9);
        if (id.size() != 33 || id[0] != L'=' || id.find_first_not_of(L"0123456789abcdef", 1) != wstring::npos)
            id = L"=" + randomHex();
        dataDir = fs::temp_directory_path() / (L"AW-UI-" + id.substr(1));
    }
    fs::create_directories(dataDir);
    Handle mutex;
    auto key = L"Local\\AgentWorkspace-" + std::to_wstring(std::hash<wstring>{}(dataDir.wstring()));
    mutex.h = CreateMutexW(nullptr, FALSE, key.c_str());
    if (GetLastError() == ERROR_ALREADY_EXISTS)
        return 0;
    try
    {
#ifdef AW_PORTABLE
        if (!LoadLibraryExW((::base() / L"Microsoft.WindowsAppRuntime.dll").c_str(), nullptr,
                            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32))
            throw_last_error();
#else
        check_hresult(MddBootstrapInitialize(0x00010007, L"", {}));
#endif
        init_apartment(apartment_type::single_threaded);
        X::Application::Start([](auto &&) { make<App>(); });
#ifndef AW_PORTABLE
        MddBootstrapShutdown();
#endif
    }
    catch (hresult_error const &e)
    {
        diagnostic("startup", e.code());
        return 1;
    }
    return 0;
}
