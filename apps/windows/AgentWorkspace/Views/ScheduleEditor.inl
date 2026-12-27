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
    planStatus();
    show(L"PlanError",false);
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
void drawPlanHistory()
{
    auto list=stack(L"PlanHistory").Children();
    list.Clear();
    if(editing<0 || editing>=(int)plans.size()) return;
    for(unsigned i=tasks.Size();i>0;--i)
    {
        auto task=tasks.GetAt(i-1).GetObject();
        auto runs=task.GetNamedArray(L"runs");
        if(!runs.Size()) continue;
        auto run=runs.GetAt(0).GetObject();
        if(!run.HasKey(L"schedule") || get(run.GetNamedObject(L"schedule"),L"id")!=plans[editing].id) continue;
        if(!list.Size()) list.Append(note(english?L"Recent runs":L"最近运行",16));
        auto id=get(task,L"id");
        list.Append(tile(L"ScheduledRun"+std::to_wstring(list.Size()),get(task,L"title"),
            get(run,L"at")+L" · "+taskLabel(task),[this,id]{openTask(id);}));
        if(list.Size()>10) break;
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
    for(auto id:{L"PlanScope0",L"PlanScope1",L"PlanScope2"}) control<C::RadioButton>(id).Click(changed);
    for(auto id:{L"PlanNetwork",L"PlanChildren"}) control<C::ToggleSwitch>(id).Toggled(changed);
    for(auto id:{L"PlanProject",L"PlanModel",L"PlanPermission",L"PlanTimeout",L"PlanKeep"})
        control<C::ComboBox>(id).SelectionChanged(changed);
    control<C::ComboBox>(L"PlanModel").RegisterPropertyChangedCallback(C::ComboBox::TextProperty(),changed);
    control<C::ComboBox>(L"PlanAgent").SelectionChanged([this](auto&&,auto&&){
        if(loadingPlan || !editingPlan) return;
        auto channel=planTag(L"PlanChannel");
        auto it=planChannelVersions.find(channel);
        auto version=it==planChannelVersions.end()?0:it->second;
        auto model=wstring(control<C::ComboBox>(L"PlanModel").Text());
        fillPlanChannels(channel,version,model);planChanged();
    });
    control<C::ComboBox>(L"PlanChannel").SelectionChanged([this](auto&&,auto&&){
        if(loadingPlan || !editingPlan) return;
        fillPlanModels();planChanged();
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
    p.projectId=planTag(L"PlanProject");
    p.agent=planTag(L"PlanAgent");
    if(enable && (demo || p.projectId.empty() || p.agent.empty()))
        return planProblem(english?L"Select a trusted project and agent in local mode.":L"请在本机模式选择已信任的项目和智能体。");
    p.provider=planTag(L"PlanChannel");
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
