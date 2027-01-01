// Service lifetime is independent of the event stream. Only replace a dead process.
bool recovering = false, mismatch = false, streamOnly = false;
wstring lastError;
wstring actionErrorMessage(wstring const &code)
{
    static const std::map<wstring, std::pair<wstring, wstring>> messages{
        {L"WORKTREE_OPEN_FAILED", {L"无法打开工作目录，请核对目录路径和 Git 登记。",L"Check the worktree path and Git registration."}},
        {L"WORKTREE_CLEANED", {L"工作目录已清理，当前任务只读。",L"Worktree removed. This task is read-only."}},
        {L"CONFIRM_PREPARATION", {L"准备命令已变化，请重新核对后确认。", L"Review the preparation commands and confirm again."}},
        {L"CHECK_CAPACITY", {L"并发任务已满，请等任务结束后重试。", L"All slots are busy. Retry after a task finishes."}},
        {L"INVALID_CHECK", {L"请检查程序路径、参数、超时和重复命令。", L"Check the executable, arguments, timeout and duplicates."}},
        {L"INVALID_CRITERIA", {L"最多 20 条不同的验收条件，每条不超过 300 字。", L"Enter up to 20 distinct criteria of at most 300 characters each."}},
        {L"CHECK_SECRET", {L"请勿在命令中填写凭据。", L"Do not include credentials in commands."}},
        {L"INVALID_WAIVER", {L"请核对豁免项并填写理由。", L"Check the selected exceptions and provide a reason."}},
        {L"INCOMPLETE_REVIEW", {L"请逐条核验后再通过。", L"Verify each criterion before accepting."}},
        {L"GIT_MISSING", {L"请安装 Git for Windows 后重启工作台。", L"Install Git for Windows and restart the app."}},
        {L"NOT_GIT", {L"该目录不是 Git 仓库，请选择已有仓库。", L"Select an existing Git repository."}},
        {L"SELECT_ROOT", {L"请选择 Git 仓库的根目录。", L"Select the root folder of the Git repository."}},
        {L"EMPTY_REPO", {L"仓库暂无提交，请先在 Git 中创建首次提交。", L"Create the first Git commit before opening this repository."}},
        {L"INVALID_ROOT", {L"项目目录不可用，请检查路径后重新打开。", L"Check the folder path and reopen the project."}},
        {L"REPO_CHANGED", {L"仓库位置或分支已变化，请核对后重新打开。", L"The repository or branch changed. Verify and reopen it."}},
        {L"INVALID_BASE", {L"基准分支或提交不可用，请在设置的项目页重新选择。", L"Choose a valid base branch or commit in Project settings."}},
        {L"WORKTREE_FAILED", {L"无法创建任务目录，请检查 Git 状态和写入权限。", L"Check Git status and write access to the task directory."}},
        {L"STALE_APPROVAL",
         {L"审批请求已变更或过期，请重新查看当前任务。",
          L"This request changed or expired. Review the current task."}},
        {L"REPORT_STALE", {L"文件或检查条件已变化，请重新检查后再验收。", L"Files or checks changed. Run checks again before reviewing."}},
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
         {L"请在智能体设置中选择可用的 Agent。", L"Choose an available agent in Settings → Agents."}},
        {L"INVALID_MODEL", {L"请选择模型或输入有效的模型 ID，最多 100 个字符。", L"Choose or type a valid model ID (up to 100 characters)."}},
        {L"CHANNEL_UNAVAILABLE",
         {L"所选 Agent 与渠道不匹配。请在模型服务商中切换渠道或使用 CLI 默认认证。", L"Choose a matching channel or default CLI login in Providers."}},
        {L"TOO_LONG",
         {L"消息超过 16,000 个字符，请分段发送。草稿已保留。",
          L"Split this message into parts of up to 16,000 characters. Your draft is intact."}},
        {L"请输入正整数", {L"请输入正整数。", L"Enter a positive whole number."}},
        {L"需要四个价格",
         {L"请按输入、缓存读取、缓存写入、输出的顺序填写四个单价。",
          L"Enter four rates for input, cache reads, cache writes and output."}},
        {L"保存失败", {L"无法保存文件，请检查保存位置。", L"Could not save the file. Check the destination."}},
        {L"NOTIFICATION_PREFERENCES_SAVE_FAILED",
         {L"无法保存通知设置。已恢复上次的状态，请重试。", L"Could not save notification settings. The previous value was restored."}},
        {L"NO_PROJECT",
         {L"请选择项目、Agent 并填写目标。", L"Choose a project and agent, then enter a task."}}};
    auto i = messages.find(code);
    if (i != messages.end())
        return english ? i->second.second : i->second.first;
    return english ? L"Could not complete the action. Refresh and try again."
                   : L"操作未完成，请刷新后再试。";
}
void actionError(wstring code)
{
    lastError = code;
    bool visible = !code.empty() && (ready || code == L"NOTIFICATION_PREFERENCES_SAVE_FAILED");
    show(L"ActionError", visible);
    if (!visible)
        return;
    text(L"ErrorText", actionErrorMessage(code));
    if (ready)
        text(L"Status", english ? L"Ready" : L"就绪");
}

bool serviceAlive() const
{
    return service->process.h && WaitForSingleObject(service->process.h, 0) == WAIT_TIMEOUT;
}
void showConnection()
{
    tray.offline = !ready;
    show(L"ConnectionBar", !ready && recovering);
    show(L"ConnectionIcon", !connecting);
    show(L"Reconnecting", connecting);
    control<C::ProgressRing>(L"Reconnecting").IsActive(connecting && recovering);
    button(L"Reconnect").IsEnabled(!connecting);
    button(L"Refresh").IsEnabled(!connecting);
    for (auto name : {L"Allow", L"Deny", L"Retry", L"Budget", L"Rename", L"Open", L"Choose", L"CLI", L"Console",
                      L"ShellTab", L"Diff", L"BranchMenu"})
        button(name).IsEnabled(ready);
    if (historyOnly()) for(auto name:{L"Console",L"ShellTab",L"Diff",L"Retry"})button(name).IsEnabled(false);
    control<C::ComboBox>(L"ProjectPicker").IsEnabled(ready);
    if (!ready) button(L"PlanRunNow").IsEnabled(false);
    updateDraft();
    if (!ready)
        for (auto name : {L"Auto", L"Repair", L"Accept", L"Waive", L"Stop", L"OtherAllow", L"OtherDeny", L"OtherStop", L"Export", L"AddChannel", L"Earlier"})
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
    refreshingModels.clear();
    text(L"ModelFeedback", L"");
    if (!demo && channelEditing)
    {
        invalidateInspection();
        clearHeaderSecrets();
        channelBusy(false);
        control<C::PasswordBox>(L"Secret").Password(L"");
        channelIssue(L"interrupted");
    }
    pendingActions.clear();
    pendingSends.clear();
    recovering = true;
    mismatch = incompatible;
    streamOnly = !incompatible && api->port && serviceAlive();
    ++request;
    lastSnapshot = -1;
    loadingHistory = false;
    paintedThread.clear();
    updateWait();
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
winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer scheduleTimer{nullptr};
bool refreshing = false;
bool checkOnSnapshot = true;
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
    scheduleTimer = queue.CreateTimer();
    scheduleTimer.Interval(std::chrono::seconds(15));
    scheduleTimer.IsRepeating(true);
    scheduleTimer.Tick([this](auto &&, auto &&) { checkSchedules(); });
    scheduleTimer.Start();
}
