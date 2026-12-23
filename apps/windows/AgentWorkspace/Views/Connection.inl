// Service lifetime is independent of the event stream. Only replace a dead process.
bool recovering = false, mismatch = false, streamOnly = false;
wstring lastError;
void actionError(wstring code)
{
    lastError = code;
    show(L"ActionError", ready && !code.empty());
    if (!ready || code.empty())
        return;
    static const std::map<wstring, std::pair<wstring, wstring>> messages{
        {L"STALE_APPROVAL",
         {L"审批请求已变更或过期，请重新查看当前任务。",
          L"This request changed or expired. Review the current task."}},
        {L"STALE_VERSION",
         {L"任务状态已变化，请刷新后再试。", L"The task changed. Refresh before trying again."}},
        {L"TASK_BUSY", {L"任务正在运行，请等当前操作结束。", L"Wait for the current run to finish."}},
        {L"ARCHIVED",
         {L"请先从会话菜单恢复任务，再继续发送消息。",
          L"Restore the task from the task menu before sending a message."}},
        {L"PRICE_REQUIRED",
         {L"请先在任务设置中填写单价，再设置金额预算。",
          L"Enter rates in task settings before setting a budget."}},
        {L"BUDGET_BLOCKED",
         {L"预算已达上限，请在任务设置中检查限额。", L"Budget reached. Check your limits in task settings."}},
        {L"INVALID_CLI", {L"无法使用所选程序，请检查安装位置。", L"Check the location of the selected CLI."}},
        {L"AGENT_UNAVAILABLE",
         {L"请在模型与渠道中选择可用的 Agent。", L"Choose an available agent in Models."}},
        {L"CHANNEL_UNAVAILABLE",
         {L"当前渠道不可用，请重新选择渠道。", L"Choose an available channel in Models."}},
        {L"TOO_LONG",
         {L"消息超过 16,000 个字符，请分段发送。草稿已保留。",
          L"Split this message into parts of up to 16,000 characters. Your draft is intact."}},
        {L"请输入正整数", {L"请输入正整数。", L"Enter a positive whole number."}},
        {L"需要四个价格",
         {L"请按输入、缓存读取、缓存写入、输出的顺序填写四个单价。",
          L"Enter four rates for input, cache reads, cache writes and output."}},
        {L"保存失败", {L"无法保存文件，请检查保存位置。", L"Could not save the file. Check the destination."}},
        {L"NO_PROJECT",
         {L"请选择项目、Agent 并填写目标。", L"Choose a project and agent, then enter a task."}}};
    auto i = messages.find(code);
    text(L"ErrorText", i == messages.end() ? (english ? L"Could not complete the action. Refresh and try again."
                                                      : L"操作未完成，请刷新后再试。")
                                           : (english ? i->second.second : i->second.first));
    text(L"Status", english ? L"Ready" : L"就绪");
}

bool serviceAlive() const
{
    return service->process.h && WaitForSingleObject(service->process.h, 0) == WAIT_TIMEOUT;
}
void showConnection()
{
    show(L"ConnectionBar", !ready && recovering);
    show(L"ConnectionIcon", !connecting);
    show(L"Reconnecting", connecting);
    control<C::ProgressRing>(L"Reconnecting").IsActive(connecting && recovering);
    button(L"Reconnect").IsEnabled(!connecting);
    button(L"Refresh").IsEnabled(!connecting);
    for (auto name : {L"Allow", L"Deny", L"Retry", L"Budget", L"Rename", L"Open", L"Choose", L"CLI", L"Console",
                      L"ShellTab", L"Diff"})
        button(name).IsEnabled(ready);
    updateDraft();
    if (!ready)
        for (auto name : {L"Auto", L"Repair", L"Accept", L"Stop", L"Export", L"AddChannel", L"Earlier"})
            button(name).IsEnabled(false);
    control<C::Border>(L"Dot").Background(tone(ready ? L"PassColor" : connecting ? L"History" : L"FailColor"));
    if (ready)
        return;
    text(L"Status", connecting ? (english ? L"Connecting…" : L"连接中…")
                               : (english ? L"Offline · Refresh to reconnect" : L"服务断开 · 刷新重连"));
    text(L"ConnectionHeading", connecting ? (english ? L"Restoring connection…" : L"正在重新连接…")
                               : mismatch ? (english ? L"Incompatible service version" : L"本机服务版本不兼容")
                               : streamOnly ? (english ? L"Live updates paused" : L"会话同步已暂停")
                                            : (english ? L"Local service disconnected" : L"本机服务已断开"));
    text(L"ConnectionHint", mismatch
                                ? (english ? L"Install the matching client and service from the same package."
                                           : L"请使用同一安装包中的客户端和服务端。")
                                : (english ? L"Drafts stay in this window. Reconnecting won't resend messages."
                                           : L"当前窗口会保留草稿。重新连接后不会自动重发消息。"));
}
void offline(std::shared_ptr<ServiceHost> const &api, bool incompatible)
{
    if (service != api)
        return;
    connecting = ready = false;
    ++connectionGeneration;
    if (!demo && channelEditing)
    {
        channelBusy(false);
        control<C::PasswordBox>(L"Secret").Password(L"");
        channelIssue(L"interrupted");
    }
    submittingApproval.clear();
    recovering = true;
    mismatch = incompatible;
    streamOnly = !incompatible && api->port && serviceAlive();
    ++request;
    lastSnapshot = -1;
    loadingHistory = false;
    paintedThread.clear();
    if (!streamOnly)
    {
        if (api->job.h)
            TerminateJobObject(api->job.h, 0);
        tray.update(L"");
    }
    actionError(L"");
    showConnection();
    reveal(control<C::Grid>(L"ConnectionBar"));
}
void reconnect()
{
    if (ready || connecting)
        return;
    bool resume = streamOnly && serviceAlive();
    if (!resume)
        service = std::make_shared<ServiceHost>();
    connect(resume);
}
// A full snapshot includes every event before its cursor. Coalesce bursts instead of
// creating one worker and redrawing the entire transcript for each output fragment.
winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer updates{nullptr};
bool refreshing = false;
void scheduleRefresh()
{
    if (!ready || updates.IsRunning())
        return;
    updates.Start();
}
void connectUpdates()
{
    updates = queue.CreateTimer();
    updates.Interval(std::chrono::milliseconds(90));
    updates.IsRepeating(false);
    updates.Tick([this](auto &&, auto &&) {
        if (ready && refreshing)
            updates.Start();
        else if (ready)
            refresh();
    });
}
