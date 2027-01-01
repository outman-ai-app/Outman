// The service owns repository state. Only unsent text and form choices live in this window.
struct ProjectForm
{
    wstring base = L"HEAD";
    bool node = false, status = false;
};
std::map<wstring, ProjectForm> projectForms;
bool changingPicker = false, gitReady = true;
bool refsLoaded = false;
uint64_t refRequest = 0;
JsonArray localBranches;
bool isChat()
{
    return !demo && (selected ? get(selected, L"mode") == L"chat" : !project);
}
wstring activeProjectId()
{
    return project ? get(project, L"id") : demo ? L""s : L"chat"s;
}
wstring draftKey()
{
    return selected ? sessionId() : L"new/" + activeProjectId();
}
void rememberProject(JsonObject const &info)
{
    for (uint32_t i = 0; i < projects.Size(); ++i)
        if (get(projects.GetAt(i).GetObject(), L"id") == get(info, L"id"))
        {
            projects.SetAt(i, info);
            return;
        }
    projects.Append(info);
}
void syncProjectPicker(bool rebuild = false)
{
    if (rebuild && editingPlan)
        fillPlanProjects(planProjectId);
    auto picker = control<C::ComboBox>(L"ProjectPicker");
    bool multiple = !demo && projects.Size() > 0;
    show(L"ProjectPicker", multiple);
    show(L"SingleProject", !multiple);
    if (!multiple)
        return;
    changingPicker = true;
    if (rebuild)
        picker.Items().Clear();
    int current = -1;
    for (uint32_t i = 0; i < projects.Size(); ++i)
    {
        auto p = projects.GetAt(i).GetObject();
        if (get(p, L"id") == activeProjectId())
            current = (int)i;
        if (i < picker.Items().Size())
            continue;
        C::ComboBoxItem item;
        auto name = get(p, L"name"), path = get(p, L"root");
        for (auto v : projects)
            if (get(v.GetObject(), L"name") == name && get(v.GetObject(), L"id") != get(p, L"id"))
            {
                name = fs::path(path).parent_path().filename().wstring() + L" / " + name;
                break;
            }
        item.Content(box_value(hstring(name)));
        X::Automation::AutomationProperties::SetName(item, name + L" · " + path);
        C::ToolTipService::SetToolTip(item, box_value(hstring(path)));
        picker.Items().Append(item);
    }
    if (picker.Items().Size() == projects.Size())
    {
        C::ComboBoxItem chat;
        chat.Content(box_value(english ? L"Chat" : L"普通对话"));
        X::Automation::AutomationProperties::SetName(chat, english ? L"Chat" : L"普通对话");
        picker.Items().Append(chat);
    }
    picker.SelectedIndex(project ? current : (int)projects.Size());
    changingPicker = false;
}
void readBranches()
{
    if (demo || !ready || !project)
        return;
    const auto serial = ++refRequest;
    auto id = activeProjectId();
    auto api = service;
    auto q = queue;
    button(L"BranchMenu").IsEnabled(false);
    refsLoaded = false;
    if (!gitReady)
    {
        text(L"BranchInfo", english ? L"Git is unavailable." : L"未找到 Git。");
        return;
    }
    text(L"BranchInfo", english ? L"Reading local branches…" : L"正在读取本地分支…");
    std::thread([=, this] {
        init_apartment();
        try
        {
            auto result = api->call(L"projects/" + id + L"/refs");
            auto info = result.GetNamedObject(L"project");
            auto branches = result.GetNamedArray(L"branches");
            q.TryEnqueue([=, this] {
                if (!ready || api != service || serial != refRequest || id != activeProjectId())
                    return;
                project = info;
                rememberProject(info);
                localBranches = branches;
                refsLoaded = true;
                button(L"BranchMenu").IsEnabled(true);
                render();
            });
        }
        catch (hresult_error const &e)
        {
            q.TryEnqueue([=, this, message = e.message()] {
                if (!ready || api != service || serial != refRequest || id != activeProjectId())
                    return;
                localBranches.Clear();
                text(L"BranchInfo", english ? L"Refresh to retry." : L"请点击刷新重试。");
                actionError(wstring(message));
            });
        }
    }).detach();
}
void chooseBase()
{
    C::MenuFlyout menu;
    auto add = [&](wstring label, wstring ref) {
        C::MenuFlyoutItem item;
        item.Text(label);
        item.Click([this, id = activeProjectId(), ref](auto &&, auto &&) {
            if (id == activeProjectId())
                control<C::TextBox>(L"BaseRef").Text(ref);
        });
        menu.Items().Append(item);
    };
    add(english ? L"Current commit (HEAD)" : L"当前提交 (HEAD)", L"HEAD");
    for (auto v : localBranches)
    {
        wstring branch(v.GetString());
        add(branch, L"refs/heads/" + branch);
    }
    menu.ShowAt(button(L"BranchMenu"));
}
void changeProject(wstring const &id)
{
    if (id == activeProjectId())
        return;
    auto base = control<C::TextBox>(L"BaseRef");
    auto node = control<C::CheckBox>(L"TestNode"), status = control<C::CheckBox>(L"GitStatus");
    auto check = [](C::CheckBox const &box) { auto v = box.IsChecked(); return v && v.Value(); };
    projectForms[activeProjectId()] = {wstring(base.Text()), check(node), check(status)};
    actionError(L"");
    project = nullptr;
    for (auto v : projects)
        if (get(v.GetObject(), L"id") == id)
            project = v.GetObject();
    bool savedForm = projectForms.contains(activeProjectId());
    auto &form = projectForms[activeProjectId()];
    base.Text(form.base);
    node.IsChecked(form.node);
    status.IsChecked(form.status);
    if (project && !demo && project.GetNamedArray(L"defaults", JsonArray()).Size() && !savedForm)
        loadCheckDefaults();
    text(L"ProfileResult", L"");
    localBranches.Clear();
    pinned.clear();
    syncProjectPicker();
    readBranches();
}
void switchProject(wstring const &id, bool carryDraft = false)
{
    recordPage();
    auto source = draftKey();
    rememberRoute();
    setSession(nullptr, id);
    if (carryDraft && source == L"new/chat" && drafts[draftKey()].empty())
    {
        drafts[draftKey()] = std::move(drafts[source]);
        if (draftRoutes.contains(source) && !draftRoutes.contains(draftKey()))
            draftRoutes[draftKey()] = draftRoutes[source];
        goal().Text(drafts[draftKey()]);
    }
    syncRoute();
    if (isChat() && pick(L"ComposerChannel") <= 0 && channels.Size() == 1)
        control<C::ComboBox>(L"ComposerChannel").SelectedIndex(1);
    control<C::TextBox>(L"Search").Text(L"");
    navigate(L"Workspace", false);
    focusEditor();
}
void connectProjects()
{
    button(L"EditPreparation").Click([this](auto &&, auto &&) { editProjectChecks(false, true); });
    button(L"EditChecks").Click([this](auto &&, auto &&) { editProjectChecks(false); });
    button(L"ApplyChecks").Click([this](auto &&, auto &&) { editProjectChecks(true); });
    control<C::ComboBox>(L"ProjectPicker").SelectionChanged([this](auto &&, auto &&) {
        auto i = control<C::ComboBox>(L"ProjectPicker").SelectedIndex();
        if (changingPicker || !ready || i < 0 || i > (int)projects.Size())
            return;
        auto id = i == (int)projects.Size() ? L"chat"s : get(projects.GetAt(i).GetObject(), L"id");
        if (id != activeProjectId())
            switchProject(id);
    });
    button(L"BranchMenu").Click([this](auto &&, auto &&) { chooseBase(); });
}
