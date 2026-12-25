// A directory operation can outlive its originating menu or even a connection.
wstring treeOperation;
std::map<wstring, uint64_t> treeEpoch;
wstring taskLabel(JsonObject const &task)
{
    return label(filterValue(task, L"status"));
}
bool historyOnly() const
{
    return selected && selected.HasKey(L"cleanedAt");
}
wstring treeWarning(wstring const &risk)
{
    static const std::map<wstring, std::pair<wstring, wstring>> reasons{
        {L"ARCHIVE_REQUIRED",
         {L"请先归档任务。归档会保留所有代码。", L"Archive the task first. Archiving keeps all code."}},
        {L"TASK_BUSY", {L"任务仍在运行，请等任务结束。", L"Wait for this task to finish."}},
        {L"TERMINAL_OPEN",
         {L"此任务的终端仍在运行。请在终端页点击“结束终端”，仅收起面板不会退出进程。",
          L"Choose End terminal on this task first. Hiding the pane leaves the process running."}},
        {L"WORKTREE_IN_USE",
         {L"有程序正在占用目录或文件。请先关闭相关终端或编辑器。",
          L"Close the process using this folder or one of its files."}},
        {L"WORKTREE_DIRTY",
         {L"有未提交的修改或未跟踪的文件。请先检查变更，保存需要的成果。",
          L"Review uncommitted changes and untracked files first."}},
        {L"WORKTREE_IGNORED",
         {L"目录里还有 Git 忽略的本地文件，请先检查并保留需要的内容。",
          L"Check for local files ignored by Git and keep anything you need."}},
        {L"WORKTREE_UNMERGED",
         {L"任务提交尚未确认合入基准分支。请先在 Git 中核对提交。",
          L"Verify that the task commits have reached the base branch in Git."}},
        {L"WORKTREE_INDEX",
         {L"Git 索引可能隐藏了本地修改，请先核对工作目录。",
          L"Index flags may hide local edits. Review the folder first."}},
        {L"WORKTREE_LOCKED",
         {L"工作目录已锁定或有 Git 操作尚未完成。", L"The worktree is locked or a Git operation is in progress."}},
        {L"STALE_VERSION", {L"检查期间任务或分支已变化，请重新检查。", L"The task or branch changed. Check again."}},
        {L"UNSAFE_PATH",
         {L"目录路径异常或包含链接，无法安全清理。", L"Unexpected path or linked content. Removal is blocked."}},
        {L"WORKTREE_REPLACED", {L"目录身份与创建时不一致。", L"The folder identity has changed since creation."}},
        {L"REPO_CHANGED",
         {L"项目、任务分支或 Git 工作目录登记不匹配。", L"Repository, task branch or worktree registration mismatch."}},
    };
    auto found = reasons.find(risk);
    if (found != reasons.end())
        return english ? found->second.second : found->second.first;
    return english ? L"Unable to verify this folder. Check Git, permissions and open files before trying again."
                   : L"无法确认目录安全，请检查 Git、文件占用及访问权限后重试。";
}

winrt::fire_and_forget worktreeAction(JsonObject task, bool cleanup)
{
    if (!ready || dialogOpen || !treeOperation.empty() || task.HasKey(L"cleanedAt") || get(task, L"mode") == L"chat")
        co_return;
    auto key = get(task, L"id"), path = get(task, L"worktree");
    auto api = service;
    auto generation = connectionGeneration;
    auto revision = task.GetNamedNumber(L"version");
    auto current = [&] {
        return ready && service == api && generation == connectionGeneration && selected && sessionId() == key &&
               page == L"Workspace" && !historyOnly();
    };
    auto url = L"tasks/" + key + (cleanup ? L"/cleanup" : L"/worktree");
    treeOperation = key;
    ++treeEpoch[key];
    text(L"Status", english ? L"Checking worktree…" : L"正在核对工作目录…");
    bool ownsDialog = false;
    try
    {
        winrt::apartment_context ui;
        JsonObject info{nullptr};
        wstring error;
        if (cleanup && terminals.contains(key))
            error = L"TERMINAL_OPEN";
        else
        {
            co_await winrt::resume_background();
            try
            {
                info = api->call(url);
            }
            catch (hresult_error const &e)
            {
                error = e.message();
            }
            catch (...)
            {
                error = L"OPERATION_FAILED";
            }
            co_await ui;
        }
        if (current() && !dialogOpen)
        {
            text(L"Status", english ? L"Ready" : L"就绪");
            if (info && (get(info, L"worktree") != path || (cleanup && info.GetNamedNumber(L"version") != revision)))
                error = L"STALE_VERSION";
            if (!cleanup)
            {
                if (!info || !error.empty() || !fs::is_directory(path) ||
                    reinterpret_cast<INT_PTR>(
                        ShellExecuteW(hwnd, L"explore", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                    actionError(L"WORKTREE_OPEN_FAILED");
            }
            else
            {
                wstring warning;
                if (!error.empty())
                    warning = treeWarning(error);
                else
                    for (auto risk : info.GetNamedArray(L"risks"))
                        warning += (warning.empty() ? L""s : L"\n"s) + treeWarning(wstring(risk.GetString()));
                bool safe = warning.empty() && info && !get(info, L"stamp").empty() && !terminals.contains(key);
                auto dialog = prompt(safe ? (english ? L"Remove worktree?" : L"清理工作目录？")
                                          : (english ? L"Worktree kept" : L"已保留工作目录"),
                                     L"\uE8B7", safe ? (english ? L"Remove folder" : L"确认清理") : L"", true);
                C::StackPanel content;
                content.Spacing(10);
                auto taskName = note(get(task, L"title"), 15);
                content.Children().Append(taskName);
                auto detail = note(
                    safe ? (english
                                ? L"No pending files or unmerged commits found. Removing this folder cannot be undone. "
                                  L"The task becomes read-only. The branch, conversation and reports are kept."
                                : L"未发现待保存的文件或未合并提交。清理将移除下方目录，无法撤销。任务转为只读，保留分"
                                  L"支、对话和验收记录。")
                         : warning,
                    14);
                X::Automation::AutomationProperties::SetAutomationId(detail, L"CleanupSummary");
                content.Children().Append(detail);
                auto branch = info ? get(info, L"branch") : get(task, L"baseBranch");
                wstring refs = (english ? L"Task branch   "s : L"任务分支   "s) + get(task, L"branch");
                if (!branch.empty())
                    refs += (english ? L"\nBase branch   "s : L"\n基准分支   "s) + branch;
                auto names = prose(refs, true);
                content.Children().Append(names);
                auto folder = prose(path, true);
                X::Automation::AutomationProperties::SetAutomationId(folder, L"CleanupPath");
                content.Children().Append(folder);
                C::ScrollViewer scroll;
                scroll.MaxHeight(std::clamp(root.ActualHeight() - 225., 130., 460.));
                scroll.Content(content);
                dialog.Content(scroll);
                ownsDialog = dialogOpen = true;
                auto choice = co_await dialog.ShowAsync();
                ownsDialog = dialogOpen = false;
                if (choice == C::ContentDialogResult::Primary && safe && current())
                {
                    if (terminals.contains(key) || selected.GetNamedNumber(L"version") != revision ||
                        !selected.GetNamedBoolean(L"archived"))
                        actionError(L"STALE_VERSION");
                    else
                    {
                        text(L"Status", english ? L"Rechecking worktree…" : L"正在复查工作目录…");
                        JsonObject b;
                        version(b, revision);
                        field(b, L"stamp", get(info, L"stamp"));
                        b.SetNamedValue(L"confirmed", JsonValue::CreateBooleanValue(true));
                        co_await winrt::resume_background();
                        try
                        {
                            api->call(url, b);
                        }
                        catch (hresult_error const &e)
                        {
                            error = e.message();
                        }
                        catch (...)
                        {
                            error = L"OPERATION_FAILED";
                        }
                        co_await ui;
                        if (api == service && ready)
                        {
                            if (!error.empty() && current())
                            {
                                actionError(L"WORKTREE_CHECK_FAILED");
                                text(L"ErrorText", treeWarning(error) + L"\n" + path);
                            }
                            else if (current())
                            {
                                actionError(L"");
                                tab = L"Checks";
                                shellDrafts.erase(key);
                                shellChoice.erase(key);
                                output.erase(key);
                            }
                            lastSnapshot = -1;
                            refresh();
                        }
                    }
                }
            }
        }
    }
    catch (...)
    {
        if (ownsDialog)
            dialogOpen = false;
        actionError(L"OPERATION_FAILED");
    }
    ++treeEpoch[key];
    treeOperation.clear();
}
