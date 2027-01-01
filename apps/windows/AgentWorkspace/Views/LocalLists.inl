// Local schedules are persisted independently from the service database.
static bool validPlanTime(wstring const &t)
{
    return t.size() == 5 && t[2] == L':' &&
           t.substr(0, 2).find_first_not_of(L"0123456789") == wstring::npos &&
           t.substr(3).find_first_not_of(L"0123456789") == wstring::npos &&
           t.substr(0, 2) <= L"23" && t.substr(3) <= L"59";
}
static bool validPlanDate(wstring const &value)
{
    if (value.size() != 10 || value[4] != L'-' || value[7] != L'-') return false;
    auto digits = [](std::wstring_view part) { return part.find_first_not_of(L"0123456789") == std::wstring_view::npos; };
    if (!digits(std::wstring_view(value).substr(0, 4)) || !digits(std::wstring_view(value).substr(5, 2)) ||
        !digits(std::wstring_view(value).substr(8, 2))) return false;
    int year = std::stoi(value.substr(0, 4)), month = std::stoi(value.substr(5, 2)), day = std::stoi(value.substr(8, 2));
    using namespace std::chrono;
    return year_month_day{std::chrono::year(year), std::chrono::month((unsigned)month), std::chrono::day((unsigned)day)}.ok();
}

enum class LocalStatus { Ready, Unreadable, WriteFailed };
LocalStatus draftStatus = LocalStatus::Ready, savedStatus = LocalStatus::Ready;
static constexpr size_t localFileLimit = 4 * 1024 * 1024;

void showLocalStatus(bool draft)
{
    auto state = draft ? draftStatus : savedStatus;
    auto id = draft ? L"DraftNotice" : L"SavedNotice";
    show(id, state != LocalStatus::Ready);
    if (state == LocalStatus::Ready)
        return;
    if (state == LocalStatus::Unreadable)
        text(id, english ? L"Could not read local data. The original file is protected. Check it and reopen the app."
                         : L"无法读取本地数据，已保留原文件。请检查文件后重新打开应用。");
    else
        text(id, english ? L"Could not save this change. Check available space and permissions, then try again."
                         : L"更改未保存。请检查可用空间与写入权限后重试。");
    control<C::TextBlock>(id).StartBringIntoView();
}

template <typename Decode> void readLocalList(wchar_t const *name, LocalStatus &state, Decode decode)
{
    try
    {
        auto path = dataDir / name;
        if (!fs::exists(path))
            return;
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        auto size = file.tellg();
        if (!file || size <= 0 || (size_t)size > localFileLimit)
            throw winrt::hresult_invalid_argument();
        file.seekg(0);
        std::string raw((size_t)size, '\0');
        if (!file.read(raw.data(), (std::streamsize)raw.size()))
            throw winrt::hresult_invalid_argument();
        auto obj = JsonObject::Parse(to_hstring(raw));
        if (obj.GetNamedNumber(L"version") != 1)
            throw winrt::hresult_invalid_argument();
        decode(obj.GetNamedArray(L"items"));
    }
    catch (...)
    {
        state = LocalStatus::Unreadable;
        diagnostic("Cannot load local list");
    }
}

void loadLocalLists()
{
    readLocalList(L"drafts.json", draftStatus, [this](JsonArray const &items) {
        std::vector<Plan> loaded;
        for (auto entry : items)
        {
            auto item = entry.GetObject();
            auto repeat = item.GetNamedNumber(L"repeat");
            if (!(repeat >= 0 && repeat <= 3) || repeat != (int)repeat)
                throw winrt::hresult_invalid_argument();
            Plan p{wstring(item.GetNamedString(L"title")), wstring(item.GetNamedString(L"goal")),
                   wstring(item.GetNamedString(L"time")), (int)repeat};
            p.enabled = item.GetNamedBoolean(L"enabled", false);
            p.projectId = wstring(item.GetNamedString(L"projectId", L""));
            p.agent = wstring(item.GetNamedString(L"agent", L""));
            p.provider = wstring(item.GetNamedString(L"provider", L""));
            p.model = wstring(item.GetNamedString(L"model", L""));
            p.providerVersion = item.GetNamedNumber(L"providerVersion", 0);
            p.lastRunDay = wstring(item.GetNamedString(L"lastRunDay", L""));
            p.permissionMode = wstring(item.GetNamedString(L"permissionMode", L"read-only"));
            auto timeout = item.GetNamedNumber(L"timeoutSeconds", 0);
            if ((p.permissionMode != L"read-only" && p.permissionMode != L"workspace-write") ||
                timeout < 0 || timeout > 86400 || timeout != (int)timeout)
                throw winrt::hresult_invalid_argument();
            p.timeoutSeconds = (int)timeout;
            auto integer = [&](hstring key,long long fallback,long long min,long long max) {
                auto n=item.GetNamedNumber(key,(double)fallback);
                if (!(n>=min && n<=max) || n!=(long long)n) throw hresult_invalid_argument();
                return (long long)n;
            };
            p.id = item.GetNamedString(L"id",L"");
            if (p.id.empty()) p.id=randomHex();
            if (p.id.size()!=64 || p.id.find_first_not_of(L"0123456789abcdef")!=wstring::npos)
                throw hresult_invalid_argument();
            p.scheduleType=(int)integer(L"scheduleType",p.repeat?3:2,0,4);
            p.intervalMinutes=(int)integer(L"intervalMinutes",60,1,1440);
            p.weekMask=(unsigned)integer(L"weekMask",schedule::legacyMask(p.repeat),0,127);
            p.date=get(item,L"date");
            p.cron=get(item,L"cron");
            p.lastMinute=get(item,L"lastMinute");
            p.attempt=get(item,L"attempt");
            p.attemptedAt=get(item,L"attemptedAt");
            p.dispatch=get(item,L"dispatch");
            p.submittedTask=get(item,L"submittedTask");
            p.allowChannel=item.GetNamedBoolean(L"allowChannel",false);
            p.lastRunEpoch=integer(L"lastRunEpoch",0,0,32503680000LL);
            p.anchor=integer(L"anchor",p.lastRunEpoch?p.lastRunEpoch:std::time(nullptr),0,32503680000LL);
            p.scope=(int)integer(L"scope",p.permissionMode==L"read-only"?0:1,0,2);
            p.mode=(int)integer(L"mode",0,0,3);
            p.keep=(int)integer(L"keep",100,0,200);
            if (!(p.keep==0 || p.keep==1 || p.keep==5 || p.keep==10 || p.keep==25 || p.keep==50 || p.keep==100 || p.keep==200))
                throw hresult_invalid_argument();
            p.network=item.GetNamedBoolean(L"network",false);
            p.children=item.GetNamedBoolean(L"children",false);
            for (auto path : item.GetNamedArray(L"roots",JsonArray())) p.roots.emplace_back(path.GetString());
            if (p.roots.size()>8 || ((p.mode?p.mode-1:p.scope)==0)!=(p.permissionMode==L"read-only") ||
                (p.enabled && p.agent!=L"codex" && p.agent!=L"claude")) throw hresult_invalid_argument();
            if (p.title.size() > 60 || p.title.find_first_not_of(L" \t\n\r") == wstring::npos ||
                p.goal.find_first_not_of(L" \t\n\r") == wstring::npos || !validPlanTime(p.time))
                throw winrt::hresult_invalid_argument();
            if ((p.scheduleType == 0 && !validPlanDate(p.date)) ||
                (p.scheduleType == 1 && (p.intervalMinutes < 1 || p.intervalMinutes > 1440)) ||
                (p.scheduleType == 3 && (p.weekMask == 0 || p.weekMask > 0x7f)) ||
                (p.scheduleType == 4 && !schedule::validCron(p.cron)))
                throw winrt::hresult_invalid_argument();
            loaded.push_back(std::move(p));
        }
        plans.swap(loaded);
    });
    readLocalList(L"favorites.json", savedStatus, [this](JsonArray const &items) {
        std::set<int> loaded;
        for (auto entry : items)
        {
            auto key = entry.GetString();
            auto it = std::find_if(zhCatalog.begin(), zhCatalog.end(), [&](auto const &m) { return m.id == std::wstring_view(key); });
            if (it != zhCatalog.end())
                loaded.insert((int)(it - zhCatalog.begin()));
        }
        favorites.swap(loaded);
    });
}

template <typename Encode> bool writeLocalList(bool draft, Encode encode)
{
    auto &state = draft ? draftStatus : savedStatus;
    if (state == LocalStatus::Unreadable)
    {
        showLocalStatus(draft);
        return false;
    }
    try
    {
        JsonArray items;
        encode(items);
        JsonObject obj;
        obj.SetNamedValue(L"version", JsonValue::CreateNumberValue(1));
        obj.SetNamedValue(L"items", items);
        auto raw = to_string(obj.Stringify());
        if (raw.size() > localFileLimit)
            throw winrt::hresult_invalid_argument();
        auto path = dataDir / (draft ? L"drafts.json" : L"favorites.json");
        auto tmp = path;
        tmp += L"." + randomHex() + L".tmp";
        std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
        file.write(raw.data(), (std::streamsize)raw.size());
        file.close();
        bool saved = file && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        if (!saved)
            DeleteFileW(tmp.c_str());
        state = saved ? LocalStatus::Ready : LocalStatus::WriteFailed;
    }
    catch (...)
    {
        state = LocalStatus::WriteFailed;
    }
    showLocalStatus(draft);
    return state == LocalStatus::Ready;
}

bool updateDrafts(std::vector<Plan> next)
{
    if (!writeLocalList(true, [&](JsonArray const &items) {
            for (auto const &p : next)
            {
                JsonObject obj;
                field(obj, L"title", p.title);
                field(obj, L"goal", p.goal);
                field(obj, L"time", p.time);
                obj.SetNamedValue(L"repeat", JsonValue::CreateNumberValue(p.repeat));
                obj.SetNamedValue(L"enabled", JsonValue::CreateBooleanValue(p.enabled));
                field(obj, L"projectId", p.projectId);
                field(obj, L"agent", p.agent);
                field(obj, L"provider", p.provider);
                field(obj, L"model", p.model);
                obj.SetNamedValue(L"providerVersion", JsonValue::CreateNumberValue(p.providerVersion));
                field(obj, L"lastRunDay", p.lastRunDay);
                field(obj, L"permissionMode", p.permissionMode);
                obj.SetNamedValue(L"timeoutSeconds", JsonValue::CreateNumberValue(p.timeoutSeconds));
                obj.SetNamedValue(L"scheduleType", JsonValue::CreateNumberValue(p.scheduleType));
                obj.SetNamedValue(L"intervalMinutes", JsonValue::CreateNumberValue(p.intervalMinutes));
                obj.SetNamedValue(L"weekMask", JsonValue::CreateNumberValue(p.weekMask));
                field(obj, L"date", p.date);
                field(obj, L"cron", p.cron);
                obj.SetNamedValue(L"lastRunEpoch", JsonValue::CreateNumberValue((double)p.lastRunEpoch));
                field(obj,L"id",p.id);
                field(obj,L"lastMinute",p.lastMinute);
                field(obj,L"attempt",p.attempt);
                field(obj,L"attemptedAt",p.attemptedAt);
                field(obj,L"dispatch",p.dispatch);
                field(obj,L"submittedTask",p.submittedTask);
                obj.SetNamedValue(L"allowChannel",JsonValue::CreateBooleanValue(p.allowChannel));
                obj.SetNamedValue(L"anchor",JsonValue::CreateNumberValue((double)p.anchor));
                obj.SetNamedValue(L"scope",JsonValue::CreateNumberValue(p.scope));
                obj.SetNamedValue(L"mode",JsonValue::CreateNumberValue(p.mode));
                obj.SetNamedValue(L"keep",JsonValue::CreateNumberValue(p.keep));
                obj.SetNamedValue(L"network",JsonValue::CreateBooleanValue(p.network));
                obj.SetNamedValue(L"children",JsonValue::CreateBooleanValue(p.children));
                JsonArray paths;
                for (auto const &path:p.roots) paths.Append(JsonValue::CreateStringValue(path));
                obj.SetNamedValue(L"roots",paths);
                items.Append(obj);
            }
        }))
        return false;
    plans.swap(next);
    syncScheduleTray();
    return true;
}
