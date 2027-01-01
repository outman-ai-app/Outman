// Editor state is independent of the conversation composer.
bool loadingPlan{},planDirty{};
int planType{};
unsigned planMask{};
std::vector<wstring> planRoots;
std::map<wstring,double> planChannelVersions;
wstring planTag(hstring id)
{
    auto item=control<C::ComboBox>(id).SelectedItem();
    return item?wstring(unbox_value<hstring>(item.as<C::ComboBoxItem>().Tag())):L""s;
}
void planStatus()
{
    text(L"EditorTitle",planDirty?(english?L"Unsaved":L"尚未保存"):(english?L"Saved":L"已保存"));
}
void planChanged()
{
    if (!editingPlan || loadingPlan) return;
    planDirty=true;
    button(L"PlanRunNow").IsEnabled(false);
    planStatus();
    show(L"PlanError",false);
}
wstring planProjectId;
struct PlanProjectChoice
{
    wstring id, name, path;
    C::Button row;
    C::TextBlock title;
};
std::vector<PlanProjectChoice> planProjects;
bool planProjectsOpen()
{
    return control<C::ScrollViewer>(L"PlanProjectChoices").Visibility() == X::Visibility::Visible;
}
void expandPlanProjects(bool open, bool restoreFocus = false)
{
    auto picker = button(L"PlanProject");
    if (restoreFocus) picker.Focus(X::FocusState::Keyboard);
    show(L"PlanProjectChoices", open);
    control<C::FontIcon>(L"PlanProjectChevron").Glyph(open ? L"\uE70E" : L"\uE70D");
    X::Automation::AutomationProperties::SetItemStatus(picker, open ? (english ? L"Expanded" : L"已展开")
                                                                  : (english ? L"Collapsed" : L"已收起"));
}
void syncPlanProject()
{
    using Names = X::Automation::AutomationProperties;
    auto picker = button(L"PlanProject");
    wstring label = planProjects.empty() ? (english ? L"No projects" : L"暂无项目")
                                         : (english ? L"Select a project" : L"选择项目");
    if (!planProjectId.empty())
        label = (english ? L"Unavailable project · "s : L"不可用项目 · "s) + planProjectId;
    wstring path;
    for (auto const &choice : planProjects)
    {
        bool selected = choice.id == planProjectId;
        choice.title.Text((selected ? L"✓  "s : L""s) + choice.name);
        choice.row.Background(control<C::Border>(selected ? L"ActiveBrush" : L"Composer").Background());
        Names::SetItemStatus(choice.row, selected ? (english ? L"Selected" : L"已选中") : L"");
        if (selected)
        {
            label = choice.name;
            path = choice.path;
        }
    }
    picker.IsEnabled(!planProjects.empty());
    text(L"PlanProjectLabel", label);
    Names::SetName(picker, (english ? L"Project · "s : L"项目 · "s) + label);
    Names::SetHelpText(picker, path);
    C::ToolTipService::SetToolTip(picker, box_value(hstring(path.empty() ? label : path)));
}
void fillPlanProjects(wstring id)
{
    expandPlanProjects(false);
    planProjectId = std::move(id);
    auto rows = stack(L"PlanProjectList").Children();
    rows.Clear();
    planProjects.clear();
    for (auto value : projects)
    {
        auto info = value.GetObject();
        auto key = get(info, L"id"), name = get(info, L"name"), path = get(info, L"root");
        auto row = tile(L"PlanProjectOption" + std::to_wstring(rows.Size()), name, path, [this, key] {
            expandPlanProjects(false, true);
            if (planProjectId == key) return;
            planProjectId = key;
            syncPlanProject();
            planChanged();
        });
        row.Padding({12, 8, 12, 8});
        auto copy = row.Content().as<C::StackPanel>();
        copy.Spacing(2);
        for (auto child : copy.Children())
        {
            auto line = child.as<C::TextBlock>();
            line.TextWrapping(X::TextWrapping::NoWrap);
            line.TextTrimming(X::TextTrimming::CharacterEllipsis);
        }
        X::Automation::AutomationProperties::SetName(row, name + L" · " + path);
        C::ToolTipService::SetToolTip(row, box_value(hstring(path)));
        planProjects.push_back({key, name, path, row, copy.Children().GetAt(0).as<C::TextBlock>()});
        rows.Append(row);
    }
    syncPlanProject();
}
bool planProblem(hstring message)
{
    text(L"PlanError",message);
    show(L"PlanError",true);
    control<C::ScrollViewer>(L"ScheduleView").ChangeView(nullptr,0.,nullptr,true);
    return false;
}
void fillPlanLimit(hstring id,int current,std::vector<int> values)
{
    auto box=control<C::ComboBox>(id);
    box.Items().Clear();
    if (std::find(values.begin(),values.end(),current)==values.end()) values.push_back(current);
    for (auto n:values)
    {
        C::ComboBoxItem item;
        auto number=std::to_wstring(n);
        wstring caption=!n?(english?L"Unlimited":L"不限制"):
            id==L"PlanKeep"?(english?L"Last "s+number:L"最近 "+number+L" 次"):
            !(n%3600)?std::to_wstring(n/3600)+(english?(n==3600?L" hour":L" hours"):L" 小时"):
            !(n%60)?std::to_wstring(n/60)+(english?L" minutes":L" 分钟"):number+(english?L" seconds":L" 秒");
        item.Content(box_value(hstring(caption)));
        item.Tag(box_value(hstring(number)));
        box.Items().Append(item);
        if (n==current) box.SelectedIndex((int)box.Items().Size()-1);
    }
}
void fillPlanModels(wstring model={})
{
    auto id=planTag(L"PlanChannel");
    show(L"PlanModel",!id.empty() && !planTag(L"PlanAgent").empty());
    control<C::ComboBox>(L"PlanModel").IsEnabled(!id.empty() && !planTag(L"PlanAgent").empty());
    int index=0;
    for (unsigned i=0;i<channels.Size();++i)
        if (get(channels.GetAt(i).GetObject(),L"id")==id) index=i+1;
    loadModels(index,L"PlanModel");
    if (!model.empty()) restoreModel(hstring(model),L"PlanModel");
}
void fillPlanChannels(wstring provider={},double version=0,wstring model={})
{
    auto agentId=planTag(L"PlanAgent");
    auto box=control<C::ComboBox>(L"PlanChannel");
    planChannelVersions.clear();
    box.Items().Clear();
    int chosen=-1;
    auto add=[&](wstring id,wstring caption,bool match) {
        C::ComboBoxItem option;
        option.Content(box_value(hstring(caption)));
        option.Tag(box_value(hstring(id)));
        box.Items().Append(option);
        if(match) chosen=(int)box.Items().Size()-1;
    };
    add(L"",english?L"CLI default":L"CLI 默认渠道",provider.empty());
    for(auto value:channels)
    {
        auto channel=value.GetObject();
        if(!supportsProviderProtocol(channel,agentId==L"claude"?L"anthropic":L"responses")) continue;
        auto id=get(channel,L"id");
        planChannelVersions.emplace(id,channel.GetNamedNumber(L"version"));
        add(id,get(channel,L"name"),id==provider && channel.GetNamedNumber(L"version")==version);
    }
    if(chosen<0) add(L"!"+provider,english?L"Channel changed · reselect":L"渠道已变更，请重选",true);
    box.SelectedIndex(chosen);
    box.IsEnabled(!agentId.empty());
    fillPlanModels(model);
    text(L"PlanContext",agentId.empty()?
        (english?L"Choose an installed agent to enable automatic runs.":L"选择已安装的智能体后才能启用定时运行。"):
        agentId==L"claude"?
        (english?L"Claude Code limits built-in tools. Shell commands can still use the network. External folders are added only for read-only runs.":
                 L"Claude Code 按工具限制权限。命令仍可能联网。仅只读运行会直接添加额外目录，其他模式只提供参考路径。"):
        (english?L"Codex can run sandboxed commands in edit mode. Reference paths do not change sandbox permissions.":
                 L"Codex 在编辑项目时也可以执行沙箱内命令。额外目录作为参考路径提供，不会扩大沙箱权限。"));
}
void drawPlanRoots()
{
    auto list=stack(L"PlanFolders").Children();
    list.Clear();
    show(L"PlanFolders",!planRoots.empty());
    button(L"PlanAddFolder").IsEnabled(planRoots.size()<8);
    for(auto const &path:planRoots)
    {
        auto b=tile(L"PlanRoot"+std::to_wstring(list.Size()),path,english?L"Remove folder":L"移除文件夹",
                    [this,path] {std::erase(planRoots,path);drawPlanRoots();planChanged();});
        list.Append(b);
    }
}
static bool planNeedsKey(JsonObject const &channel)
{
    auto options = channel.GetNamedObject(L"options",JsonObject());
    return get(options,L"auth") != L"none" || !get(options,L"headerNames").empty();
}
void syncPlanPermission(bool allowed = false)
{
    auto id = planTag(L"PlanChannel");
    bool requiresKey = false;
    for (auto value : channels)
        if (get(value.GetObject(),L"id") == id) requiresKey = planNeedsKey(value.GetObject());
    auto check = control<C::CheckBox>(L"PlanAllowChannel");
    show(L"PlanAllowChannel",requiresKey);
    check.IsChecked(requiresKey && allowed);
    auto caption = english ? L"Allow this plan to use the selected channel’s saved credentials. Model fees may apply."
                           : L"允许此计划使用所选渠道已保存的凭据，每次运行可能产生费用。";
    text(L"PlanAllowLabel",caption);
    X::Automation::AutomationProperties::SetName(check,caption);
}
wstring planTaskResult(JsonObject const &task)
{
    auto result = taskLabel(task);
    auto runs = task.GetNamedArray(L"runs");
    if (runs.Size())
    {
        auto code = get(runs.GetAt(runs.Size()-1).GetObject(),L"error");
        if (code == L"TIMEOUT") return runIssue(code);
        if (get(task,L"status") == L"failed" && !code.empty()) result += L" · " + runIssue(code);
    }
    return result;
}
wstring planResult(Plan const &p)
{
    auto const &code = p.dispatch;
    if (code.empty())
    {
        for (unsigned i=tasks.Size(); i>0; --i)
        {
            auto task = tasks.GetAt(i-1).GetObject();
            if (scheduledId(task) == p.id)
                return localClock(get(task.GetNamedArray(L"runs").GetAt(0).GetObject(),L"at")) + L" · " + planTaskResult(task);
        }
        return {};
    }
    auto prefix = p.attemptedAt + L" · ";
    if (code == L"SUBMITTED")
    {
        for (auto item : tasks)
        {
            auto task = item.GetObject();
            if (get(task,L"id") == p.submittedTask && scheduledId(task) == p.id)
                return prefix + planTaskResult(task);
        }
        return prefix + (english ? L"Submitted" : L"已提交");
    }
    if (code == L"PENDING" && submittingPlans.contains(p.id))
        return prefix + (english ? L"Starting…" : L"正在提交…");
    if (code == L"UNKNOWN" || code == L"PENDING")
        return prefix + (english ? L"Submission unconfirmed. Check history before retrying." : L"提交结果未知，请先检查历史再决定是否重试。");
    if (code == L"MISSED")
        return prefix + (english ? L"Missed. Run once or reschedule." : L"已错过，未补跑。可运行一次或重新设置时间。");
    prefix += english ? L"Not started · " : L"未启动 · ";
    if (code == L"CHANNEL_PERMISSION")
        return prefix + (english ? L"Review and allow channel access in this plan." : L"请核对计划并允许使用渠道凭据。");
    if (code == L"STALE_VERSION" || code == L"CHANNEL_UNAVAILABLE" || code == L"CHANNEL_CHANGED")
        return prefix + (english ? L"Review the project and reselect the channel." : L"请核对项目并重新选择渠道。");
    if (code == L"PROJECT_NOT_FOUND" || code == L"INVALID_ROOT")
        return prefix + (english ? L"Check the project and reference folders." : L"请检查项目和参考目录是否可用。");
    return prefix + actionErrorMessage(code);
}
winrt::fire_and_forget runPlanOnce()
{
    if (!ready || demo || dialogOpen || planDirty || editing < 0 || editing >= (int)plans.size()) co_return;
    auto p = plans[editing];
    if (planActive(p.id)) co_return;
    if (p.projectId.empty() || p.agent.empty() || planTag(L"PlanChannel").starts_with(L"!") ||
        (control<C::CheckBox>(L"PlanAllowChannel").Visibility() == X::Visibility::Visible && !p.allowChannel))
    {
        planProblem(english ? L"Verify the project, agent and channel permissions, then save." : L"请先核对项目、智能体和渠道授权并保存。");
        co_return;
    }
    dialogOpen = true;
    try
    {
        auto dialog = prompt(english ? L"Run this plan once?" : L"立即运行一次？", L"\uE768",english ? L"Run once" : L"运行一次");
        auto channel = english ? L"CLI default"s : L"CLI 默认渠道"s;
        for (auto value : channels)
            if (get(value.GetObject(),L"id") == p.provider) channel = get(value.GetObject(),L"name");
        C::StackPanel body;
        body.Spacing(10);
        body.Children().Append(note(p.title,16));
        body.Children().Append(note(projectName(p.projectId) + L" · " + p.agent + L" · " + channel +
                                    (p.model.empty() ? L""s : L" · " + p.model)));
        body.Children().Append(note(english ? L"Creates a separate task using the saved settings. The schedule stays unchanged. Model fees may apply."
            : L"使用已保存的设置创建独立任务，不改变原计划。运行可能产生模型费用。",14,true));
        dialog.Content(body);
        if (co_await dialog.ShowAsync() == C::ContentDialogResult::Primary && ready && editingPlan &&
            !planDirty && editing >= 0 && editing < (int)plans.size() && plans[editing].id == p.id &&
            plans[editing].attempt == p.attempt && !planActive(p.id))
            checkSchedules(p.id);
    }
    catch (...) { diagnostic("manual schedule"); }
    dialogOpen = false;
}
wstring planHistoryKey;
void drawPlanHistory()
{
    auto list=stack(L"PlanHistory").Children();
    bool saved = editing >= 0 && editing < (int)plans.size();
    show(L"PlanLast",saved && !demo);
    if(!saved){list.Clear();return;}
    auto const &p = plans[editing];
    auto now = button(L"PlanRunNow");
    now.Content(box_value(hstring(english ? L"Run once" : L"运行一次")));
    now.IsEnabled(ready && !demo && !planDirty && !planActive(p.id));
    auto result = planResult(p);
    if (result.empty()) result = english ? L"Run with the saved settings" : L"按已保存的设置运行";
    if (control<C::TextBlock>(L"PlanResult").Text() != result) text(L"PlanResult",result);
    std::vector<JsonObject> history;
    wstring key = p.id + (english ? L"/en" : L"/zh");
    for(unsigned i=tasks.Size();i>0;--i)
    {
        auto task=tasks.GetAt(i-1).GetObject();
        if(scheduledId(task) != p.id) continue;
        history.push_back(task);
        key += L"/" + get(task,L"id") + L"/" + std::to_wstring(task.GetNamedNumber(L"version"));
        if(history.size()==10) break;
    }
    if (planHistoryKey == key) return;
    planHistoryKey = std::move(key);
    list.Clear();
    for (auto const &task : history)
    {
        auto run=task.GetNamedArray(L"runs").GetAt(0).GetObject();
        if(!list.Size()) list.Append(note(english?L"Recent runs":L"最近运行",16));
        auto id=get(task,L"id");
        auto details = localClock(get(run,L"at"))+L" · "+planTaskResult(task);
        auto row = tile(L"ScheduledRun"+std::to_wstring(list.Size()),get(task,L"title"),
            details,[this,id]{openNotificationTask(id);});
        X::Automation::AutomationProperties::SetName(row,get(task,L"title")+L" · "+details);
        list.Append(row);
    }
}
void syncPlanScheduleFields()
{
    show(L"PlanDateRow",planType==0);
    show(L"PlanIntervalRow",planType==1);
    show(L"PlanWeekdaysRow",planType==3);
    show(L"PlanCronRow",planType==4);
    show(L"PlanTimeRow",planType!=1 && planType!=4);
    for(int i=0;i<5;++i) mark(hstring(L"Freq"+std::to_wstring(i)),planType==i);
    for(int i=0;i<7;++i) mark(hstring(L"PlanWeek"+std::to_wstring(i)),(planMask&(1u<<i))!=0);
}
winrt::fire_and_forget pickPlanTime()
{
    try
    {
        auto box=control<C::TextBox>(L"PlanTime");
        auto value=wstring(box.Text());
        C::TimePickerFlyout picker;
        picker.ClockIdentifier(L"24HourClock");
        if(validPlanTime(value)) picker.Time(std::chrono::minutes(std::stoi(value)*60+std::stoi(value.substr(3))));
        auto chosen=co_await picker.ShowAtAsync(button(L"PickTime"));
        if(chosen)
        {
            int minutes=(int)std::chrono::duration_cast<std::chrono::minutes>(chosen.Value()).count();
            wchar_t clock[6]{};
            swprintf_s(clock,L"%02d:%02d",minutes/60,minutes%60);
            box.Text(clock);
        }
    }
    catch (...) { diagnostic("schedule time picker"); }
}
void connectPlanEditor()
{
    stack(L"PlanEditor").SizeChanged([this](auto &&,auto const &args){
        auto width=args.NewSize().Width;
        if(width<=0) return;
        for(auto id:{L"PlanWhenRow",L"PlanWeekdaysRow",L"PlanAgentRow",L"PlanProjectRow",L"PlanRootsRow",
                     L"PlanDateRow",L"PlanCronRow",L"PlanTimeoutRow",L"PlanKeepRow",L"PlanPermissionRow"})
        {
            auto grid=control<C::Grid>(id);
            auto field=grid.Children().GetAt(1).as<C::Grid>();
            bool compact=width<490;
            C::Grid::SetColumn(field,compact?0:1);
            C::Grid::SetRow(field,compact?1:0);
            grid.RowSpacing(compact?8:0);
            field.HorizontalAlignment(compact?X::HorizontalAlignment::Left:X::HorizontalAlignment::Right);
        }
        show(L"EditorTitle",width>=460);
        show(L"RenamePlan",width>=400);
    });
    button(L"PlanProject").Click([this](auto&&,auto&&){expandPlanProjects(!planProjectsOpen());});
    button(L"PlanRunNow").Click([this](auto&&,auto&&){runPlanOnce();});
    button(L"PickTime").Click([this](auto&&,auto&&){pickPlanTime();});
    button(L"RenamePlan").Click([this](auto&&,auto&&){
        auto box=control<C::TextBox>(L"PlanName");
        box.Focus(X::FocusState::Keyboard);
        box.SelectAll();
    });
    button(L"PlanAddFolder").Click([this](auto&&,auto&&){
        try {
            auto path=folder();
            if(path.empty()) return;
            for(auto const &r:planRoots) if(!_wcsicmp(r.c_str(),path.c_str())) return;
            if(path.starts_with(L"\\\\") || fs::path(path)==fs::path(path).root_path()){
                planProblem(english?L"Choose a local subfolder.":L"请选择本机的子文件夹。");return;
            }
            planRoots.push_back(path);drawPlanRoots();planChanged();
        } catch (...) {diagnostic("schedule folder");}
    });
    for(int i=0;i<5;++i) button(hstring(L"Freq"+std::to_wstring(i))).Click([this,i](auto&&,auto&&){
        if(planType==i) return;
        planType=i;syncPlanScheduleFields();planChanged();
    });
    for(int i=0;i<7;++i) button(hstring(L"PlanWeek"+std::to_wstring(i))).Click([this,i](auto&&,auto&&){
        planMask^=1u<<i;syncPlanScheduleFields();planChanged();
    });
    auto changed=[this](auto&&,auto&&){planChanged();};
    for(auto id:{L"PlanGoal",L"PlanName",L"PlanTime",L"PlanInterval",L"PlanCron"})
        control<C::TextBox>(id).TextChanging(changed);
    control<C::CalendarDatePicker>(L"PlanDate").DateChanged(changed);
    control<C::CheckBox>(L"PlanEnabled").Click(changed);
    control<C::CheckBox>(L"PlanAllowChannel").Click(changed);
    for(auto id:{L"PlanScope0",L"PlanScope1",L"PlanScope2"}) control<C::RadioButton>(id).Click(changed);
    for(auto id:{L"PlanNetwork",L"PlanChildren"}) control<C::ToggleSwitch>(id).Toggled(changed);
    for(auto id:{L"PlanModel",L"PlanPermission",L"PlanTimeout",L"PlanKeep"})
        control<C::ComboBox>(id).SelectionChanged(changed);
    control<C::ComboBox>(L"PlanModel").RegisterPropertyChangedCallback(C::ComboBox::TextProperty(),changed);
    control<C::ComboBox>(L"PlanAgent").SelectionChanged([this](auto&&,auto&&){
        if(loadingPlan || !editingPlan) return;
        auto channel=planTag(L"PlanChannel");
        auto it=planChannelVersions.find(channel);
        auto version=it==planChannelVersions.end()?0:it->second;
        auto model=wstring(control<C::ComboBox>(L"PlanModel").Text());
        fillPlanChannels(channel,version,model);syncPlanPermission();planChanged();
    });
    control<C::ComboBox>(L"PlanChannel").SelectionChanged([this](auto&&,auto&&){
        if(loadingPlan || !editingPlan) return;
        fillPlanModels();syncPlanPermission();planChanged();
    });
}
bool readPlan(Plan &p)
{
    auto val=[this](hstring key){return wstring(control<C::TextBox>(key).Text());};
    p.title=trimmed(L"PlanName");
    p.goal=val(L"PlanGoal");
    if(p.title.empty() || trimmed(L"PlanGoal").empty())
        return planProblem(english?L"Enter a name and prompt.":L"请填写名称和提示词。");
    if(p.goal.size()>16000) return planProblem(english?L"Use up to 16,000 characters.":L"提示词最多 16000 个字符。");
    bool enable=control<C::CheckBox>(L"PlanEnabled").IsChecked().Value();
    p.projectId=planProjectId;
    if (enable && !p.projectId.empty() && std::none_of(planProjects.begin(), planProjects.end(), [&](auto const &choice) {
        return choice.id == p.projectId;
    }))
        return planProblem(english ? L"Project unavailable. Choose another project." : L"项目不可用，请重新选择项目。");
    p.agent=planTag(L"PlanAgent");
    if(enable && (demo || p.projectId.empty() || p.agent.empty()))
        return planProblem(english?L"Select a trusted project and agent in local mode.":L"请在本机模式选择已信任的项目和智能体。");
    p.provider=planTag(L"PlanChannel");
    p.allowChannel=control<C::CheckBox>(L"PlanAllowChannel").IsChecked().Value();
    if (enable && control<C::CheckBox>(L"PlanAllowChannel").Visibility() == X::Visibility::Visible && !p.allowChannel)
        return planProblem(english ? L"Allow this plan to use the selected channel first." : L"请先允许此计划使用所选渠道的凭据。");
    p.providerVersion=0;
    p.model.clear();
    if(!p.provider.empty())
    {
        if(p.provider.starts_with(L"!")) return planProblem(english?L"Reselect the changed channel.":L"渠道已变更，请重新选择。");
        p.model=control<C::ComboBox>(L"PlanModel").Text();
        for(auto value:channels)
        {
            auto channel=value.GetObject();
            if(get(channel,L"id")!=p.provider) continue;
            auto it=planChannelVersions.find(p.provider);
            if(it==planChannelVersions.end() || it->second!=channel.GetNamedNumber(L"version"))
                return planProblem(english?L"Channel changed. Reopen this plan and verify the channel.":L"渠道配置已更新，请重新打开计划并核对渠道。");
            if(p.model.empty()) p.model=get(channel,L"model");
            if(supportsProviderProtocol(channel,p.agent==L"claude"?L"anthropic":L"responses"))
                p.providerVersion=channel.GetNamedNumber(L"version");
        }
        if(!p.providerVersion || p.model.empty() || p.model.size()>100 || p.model.front()==L'-' ||
           !_wcsnicmp(p.model.c_str(),L"sk-",3) ||
           p.model.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./:@+-")!=wstring::npos)
            return planProblem(english?L"Choose a compatible channel and valid model ID.":L"请选择兼容的渠道并填写有效的模型 ID。");
    }
    if(planType!=1 && planType!=4)
    {
        p.time=val(L"PlanTime");
        if(!validPlanTime(p.time)) return planProblem(english?L"Use 00:00–23:59.":L"时间格式应为 00:00 至 23:59。");
    }
    else p.time=L"09:00";
    if(planType==0)
    {
        auto date=control<C::CalendarDatePicker>(L"PlanDate").Date();
        if(!date) return planProblem(english?L"Choose a date.":L"请选择日期。");
        FILETIME ft=winrt::clock::to_file_time(date.Value());
        SYSTEMTIME utc{},local{},now{};
        FileTimeToSystemTime(&ft,&utc);
        SystemTimeToTzSpecificLocalTime(nullptr,&utc,&local);
        GetLocalTime(&now);
        wchar_t day[11]{},stamp[17]{};
        swprintf_s(day,L"%04u-%02u-%02u",local.wYear,local.wMonth,local.wDay);
        swprintf_s(stamp,L"%04u-%02u-%02uT%02u:%02u",now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute);
        p.date=day;
        if(enable && p.date+L"T"+p.time<=stamp)
            return planProblem(english?L"Choose a future date and time.":L"一次性计划需要选择未来的日期和时间。");
        if(p.date+L"T"+p.time>p.lastMinute) p.lastRunDay.clear();
    }
    if(planType==1)
    {
        auto n=val(L"PlanInterval");
        if(n.empty() || n.find_first_not_of(L"0123456789")!=wstring::npos || std::stoi(n)<1 || std::stoi(n)>1440)
            return planProblem(english?L"Enter 1–1440 whole minutes.":L"请输入 1 至 1440 的整数分钟数。");
        if(!p.enabled || p.scheduleType!=1 || std::stoi(n)!=p.intervalMinutes || !p.anchor)
            p.anchor=std::time(nullptr);
        p.intervalMinutes=std::stoi(n);
    }
    if(planType==3 && !planMask) return planProblem(english?L"Select at least one day.":L"请至少选择一个运行日。");
    p.weekMask=planMask;
    if(planType==4)
    {
        p.cron=trimmed(L"PlanCron");
        if(!schedule::validCron(p.cron)) return planProblem(english?L"Use a valid five-field Cron expression.":L"请填写有效的五段 Cron 表达式。");
    }
    p.scheduleType=planType;
    p.repeat=planType!=3?0:planMask==31?1:planMask==1?2:planMask==16?3:0;
    p.enabled=enable;
    p.scope=control<C::RadioButton>(L"PlanScope2").IsChecked().Value()?2:
            control<C::RadioButton>(L"PlanScope1").IsChecked().Value()?1:0;
    p.mode=pick(L"PlanPermission");
    p.permissionMode=(p.mode?p.mode-1:p.scope)?L"workspace-write":L"read-only";
    p.network=control<C::ToggleSwitch>(L"PlanNetwork").IsOn();
    p.children=control<C::ToggleSwitch>(L"PlanChildren").IsOn();
    p.timeoutSeconds=std::stoi(planTag(L"PlanTimeout"));
    p.keep=std::stoi(planTag(L"PlanKeep"));
    p.roots=planRoots;
    if(p.id.empty()) p.id=randomHex();
    return true;
}
