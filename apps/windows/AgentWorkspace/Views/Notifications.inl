std::map<wstring, wstring> observedStatuses;
std::map<wstring, wstring> observedBudgets;
winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer notificationTimer{nullptr};
wstring bannerTask;
void openNotificationTask(wstring const &id)
{
    if (!ready || dialogOpen || id.empty()) return;
    if (id.starts_with(L"plan/"))
    {
        show(L"NotificationBanner",false);
        navigate(L"Schedule");
        if (editingPlan && planDirty)
        {
            planProblem(english ? L"Save or cancel your changes before opening the other schedule."
                                : L"请先保存或取消当前编辑，再查看其他计划。");
            return;
        }
        for (int i=0; i<(int)plans.size(); ++i)
            if (plans[i].id == id.substr(5)) { editPlan(i,plans[i]); break; }
        return;
    }
    for (auto value : tasks)
    {
        auto task = value.GetObject();
        if (get(task,L"id") != id) continue;
        show(L"NotificationBanner",false);
        selectTask(task);
        auto approval = pendingApproval(task);
        if (approval && stillPending(approval)) button(L"Deny").Focus(X::FocusState::Programmatic);
        return;
    }
}
void notify(wstring title, wstring body, bool test = false, wstring taskId = {})
{
    bannerTask = taskId;
    show(L"NotificationOpen",!taskId.empty());
    button(L"NotificationOpen").Content(box_value(hstring(taskId.starts_with(L"plan/") ?
        (english ? L"View schedule" : L"查看计划") : (english ? L"View task" : L"查看任务"))));
    auto banner = control<C::Border>(L"NotificationBanner");
    text(L"BannerTitle", title);
    text(L"BannerBody", body);
    show(L"NotificationBanner", true);
    C::Canvas::SetZIndex(banner, 20);
    if (notificationTimer)
        notificationTimer.Stop();
    notificationTimer = queue.CreateTimer();
    notificationTimer.Interval(std::chrono::seconds(7));
    notificationTimer.IsRepeating(false);
    notificationTimer.Tick([this](auto &&, auto &&) { show(L"NotificationBanner", false); });
    notificationTimer.Start();
    if (test || !IsWindowVisible(hwnd) || GetAncestor(GetForegroundWindow(), GA_ROOT) != hwnd)
        tray.notify(title, body, [this,taskId] {
            if (!taskId.empty()) queue.TryEnqueue([this,taskId]{openNotificationTask(taskId);});
        });
    else if (notifySound)
        MessageBeep(MB_ICONASTERISK);
}
void observeTaskChanges()
{
    if (firstSnapshot)
        return;
    JsonObject approvalTask{nullptr};
    for (auto value : tasks)
    {
        auto t = value.GetObject();
        auto id = get(t, L"id"), status = get(t, L"status");
        auto previous = observedStatuses.find(id);
        if ((previous != observedStatuses.end() && previous->second != status) ||
            (previous == observedStatuses.end() && notificationsInitialized &&
             (status == L"waiting_approval" || !scheduledId(t).empty())))
        {
            if (status == L"waiting_approval" && notifyApproval)
                approvalTask = t;
            else if ((previous == observedStatuses.end() || busy(previous->second) ||
                      (previous->second == L"draft" && !scheduledId(t).empty())) && !busy(status))
            {
                auto runs = t.GetNamedArray(L"runs");
                bool timeout = runs.Size() && get(runs.GetAt(runs.Size()-1).GetObject(),L"error") == L"TIMEOUT";
                if (timeout || status == L"failed" || status == L"check_failed" || status == L"interrupted")
                {
                    if (notifyError) notify(english ? L"Task needs attention" : L"任务需要处理", get(t, L"title") +
                           (status == L"failed" && !scheduledId(t).empty() ? L" · " + planTaskResult(t) :
                           (timeout ? (english ? L" · Timed out" : L" · 已超时") :
                            status == L"interrupted" ? (english ? L" · Interrupted" : L" · 已中断")
                                                       : (english ? L" · Review the result" : L" · 请查看结果"))),false,id);
                }
                else if (notifyComplete && (status == L"needs_review" || status == L"answered" || status == L"accepted"))
                    notify(english ? L"Turn completed" : L"本轮已完成", get(t, L"title"),false,id);
            }
        }
        observedStatuses[id] = status;
        for (auto entry : mailbox ? mailbox.GetNamedArray(L"cards") : JsonArray())
        {
            auto card = entry.GetObject();
            if (get(card, L"id") != id)
                continue;
            for (auto alert : card.GetNamedArray(L"budgets"))
            {
                auto budget = alert.GetObject();
                auto key = id + L"/" + get(budget, L"scope") + L"/" + std::to_wstring((int)budget.GetNamedNumber(L"pct"));
                if (!observedBudgets.contains(key) && notifyBudget)
                    notify(english ? L"Budget alert" : L"预算提醒",
                           get(t, L"title") + L" · " + std::to_wstring((int)budget.GetNamedNumber(L"pct")) + L"%",false,id);
                observedBudgets[key] = L"seen";
            }
            break;
        }
    }
    notificationsInitialized = true;
    if (approvalTask)
        notify(english ? L"Approval required" : L"需要审批", get(approvalTask,L"title"),false,get(approvalTask,L"id"));
}
bool notificationsInitialized{};
void drawNotifications()
{
    using A = X::Automation::AutomationProperties;
    auto title = english ? L"Claude Code · Approval required" : L"任务 · 等待处理";
    text(L"NotificationTitle", english ? L"Notifications" : L"通知");
    text(L"NotificationDescription", english ? L"When Outman is in the background, choose what should bring you back."
                                              : L"Outman 在后台运行时，选择需要提醒你的事项。");
    text(L"NotificationPreviewTitle", title);
    text(L"NotificationPreviewBody", english ? L"Outman · Waiting for your attention"
                                              : L"Outman · 智能体正在等待你处理");
    text(L"NotificationPrivacy", english ? L"System notifications appear only when Outman is in the background. Task titles may be visible on your screen."
                                          : L"Outman 在后台时显示 Windows 通知。通知可能包含会话标题，请注意屏幕隐私。");
    text(L"RemindersHeading", english ? L"Remind me about" : L"提醒我");
    text(L"SoundHeading", english ? L"Sound" : L"提醒方式");
    auto set = [this](hstring id, hstring title, hstring help) {
        text(id + L"Label", title);
        text(id + L"Help", help);
        auto sw = control<C::ToggleSwitch>(id);
        A::SetName(sw, title);
        A::SetHelpText(sw, help);
    };
    set(L"NotifyApproval", english ? L"Approval required" : L"需要审批",
        english ? L"The agent is waiting for your approval." : L"智能体正在等待你允许某项操作。");
    set(L"NotifyComplete", english ? L"Turn completed" : L"本轮对话已完成",
        english ? L"The agent has finished and is waiting for your next message." : L"智能体已完成，正在等你的下一条消息。");
    set(L"NotifyError", english ? L"Errors" : L"错误",
        english ? L"A session failed or was interrupted." : L"会话出错或智能体停止。");
    set(L"NotifyBudget", english ? L"Budget alerts" : L"预算提醒",
        english ? L"A task or shared budget is nearing or has reached its limit." : L"任务或共享预算接近上限或已达到上限。");
    set(L"NotificationSound", english ? L"Play a sound" : L"播放提示音",
        english ? L"Use the Windows notification sound for supported events." : L"有新提醒时播放 Windows 系统提示音。");
    auto testLabel = english ? L"Send a test notification" : L"发送测试通知";
    auto test = button(L"TestNotification");
    test.Content(box_value(hstring(testLabel)));
    A::SetName(test, testLabel);
}
void connectNotifications()
{
    auto bind = [this](hstring id, bool &preference) {
        auto sw = control<C::ToggleSwitch>(id);
        X::Automation::AutomationProperties::SetAutomationId(sw, id);
        sw.IsOn(preference);
        sw.Toggled([this, &preference](auto const &sender, auto &&) {
            auto changed = sender.template as<C::ToggleSwitch>();
            bool on = changed.IsOn();
            if (on == preference)
                return;
            bool previous = std::exchange(preference, on);
            if (!savePreferences())
            {
                preference = previous;
                changed.IsOn(previous);
                actionError(L"NOTIFICATION_PREFERENCES_SAVE_FAILED");
                return;
            }
            if (lastError == L"NOTIFICATION_PREFERENCES_SAVE_FAILED")
                actionError(L"");
        });
    };
    bind(L"NotifyApproval", notifyApproval);
    bind(L"NotifyComplete", notifyComplete);
    bind(L"NotifyError", notifyError);
    bind(L"NotifyBudget", notifyBudget);
    bind(L"NotificationSound", notifySound);
    auto test = button(L"TestNotification");
    auto dismiss = button(L"NotificationDismiss");
    button(L"NotificationOpen").Click([this](auto&&,auto&&){openNotificationTask(bannerTask);});
    X::Automation::AutomationProperties::SetAutomationId(test, L"TestNotification");
    X::Automation::AutomationProperties::SetAutomationId(dismiss, L"NotificationDismiss");
    test.Click([this](auto &&, auto &&) {
        notify(english ? L"Test notification" : L"测试通知",
               english ? L"Outman notifications are working." : L"Outman 通知已正常工作。", true);
    });
    dismiss.Click([this](auto &&, auto &&) {
        if (notificationTimer)
            notificationTimer.Stop();
        show(L"NotificationBanner", false);
    });
}
