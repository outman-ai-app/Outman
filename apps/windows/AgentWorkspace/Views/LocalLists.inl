// Local UI data only. A draft is never queued or dispatched to an agent.
static bool validPlanTime(wstring const &t)
{
    return t.size() == 5 && t[2] == L':' &&
           t.substr(0, 2).find_first_not_of(L"0123456789") == wstring::npos &&
           t.substr(3).find_first_not_of(L"0123456789") == wstring::npos &&
           t.substr(0, 2) <= L"23" && t.substr(3) <= L"59";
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
            if (p.title.size() > 60 || p.title.find_first_not_of(L" \t\n\r") == wstring::npos ||
                p.goal.find_first_not_of(L" \t\n\r") == wstring::npos || !validPlanTime(p.time))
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
                items.Append(obj);
            }
        }))
        return false;
    plans.swap(next);
    return true;
}
