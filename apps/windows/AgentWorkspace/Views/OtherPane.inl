JsonObject pinnedTask()
{
    if (selected && !pinned.empty() && pinned != sessionId())
        for (auto item : tasks)
            if (get(item.GetObject(), L"id") == pinned)
                return item.GetObject();
    return nullptr;
}

bool canStopTask(JsonObject const &task)
{
    auto state = get(task, L"status");
    return busy(state) && state != L"stopping";
}

void drawOther(JsonObject const &other)
{
    auto title = get(other, L"title");
    auto state = taskLabel(other);
    text(L"OtherTitle", title);
    text(L"SwitchLabel", english ? L"Switch" : L"切换");
    auto id = get(other, L"id");
    auto route = get(other, L"model");
    auto provider = get(other, L"provider");
    auto version = other.GetNamedNumber(L"providerVersion", 0);
    auto pending = draftRoutes.find(id);
    bool next = pending != draftRoutes.end() && usableRoute(pending->second, provider, version) &&
                (pending->second.model != route || pending->second.provider != provider || pending->second.version != version);
    if (next)
    {
        route = pending->second.model;
        provider = pending->second.provider;
        version = pending->second.version;
    }
    for (auto item : channels)
    {
        auto channel = item.GetObject();
        if (get(channel, L"id") == provider && channel.GetNamedNumber(L"version") == version)
            route = get(channel, L"name") + L" · " + (route.empty() ? (english ? L"Choose model" : L"待选模型") : route);
    }
    if (next)
        route = (english ? L"Next turn · "s : L"下轮 · "s) + route;
    show(L"OtherRoute", !route.empty());
    text(L"OtherRoute", route);
    auto it = drafts.find(id);
    bool unsent = it != drafts.end() && it->second.find_first_not_of(L" \r\n\t") != wstring::npos;
    auto status = state;
    if (unsent)
        status = get(other, L"status") == L"draft" ? (english ? L"Unsent draft" : L"有草稿")
                                                    : state + (english ? L" · Draft" : L" · 有草稿");
    text(L"OtherState", status);
    auto destination = (english ? L"Switch to "s : L"切换到 "s) + title + L" · " + status;
    if (!route.empty())
        destination += L" · " + route;
    for (auto key : {L"SwitchPane", L"CompactSwitch"})
    {
        auto b = button(key);
        if (X::Automation::AutomationProperties::GetName(b) != destination)
        {
            X::Automation::AutomationProperties::SetName(b, destination);
            C::ToolTipService::SetToolTip(b, box_value(hstring(destination)));
        }
    }
    auto hint = get(other, L"status") == L"waiting_approval" ? (english ? L"Approval · "s : L"待审批 · "s)
                                                             : (english ? L"Switch · "s : L"切换 · "s);
    text(L"CompactPeer", hint + title);

    auto approval = pendingApproval(other);
    bool active = ready && !pendingActions.contains(pinned);
    bool waiting = active && approval && stillPending(approval, true);
    bool stoppable = canStopTask(other);
    show(L"OtherActions", stoppable || approval);
    show(L"OtherApprovalLabel", !!approval);
    drawApprovalInfo(approval, true);
    show(L"OtherInfoScroll", approval && stack(L"OtherApprovalInfo").Children().Size());

    auto command = [this](hstring key, hstring label, hstring accessible, bool visible, bool enabled) {
        auto b = button(key);
        show(key, visible);
        b.IsEnabled(enabled);
        b.Content(box_value(label));
        X::Automation::AutomationProperties::SetName(b, accessible);
    };
    command(L"OtherAllow", english ? L"Allow once" : L"允许一次",
            english ? L"Allow side task once" : L"允许副栏任务本次操作", !!approval, waiting);
    command(L"OtherDeny", english ? L"Deny" : L"拒绝", english ? L"Deny side request" : L"拒绝副栏任务操作", !!approval,
            waiting);
    command(L"OtherStop", english ? L"Stop" : L"停止", english ? L"Stop side task" : L"停止副栏任务", stoppable,
            active && stoppable);
    drawPreview(other);
}
