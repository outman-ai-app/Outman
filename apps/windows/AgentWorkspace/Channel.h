#pragma once
#include "CredentialStore.h"
// Control messages arrive on the service's private stdout pipe. Only answer after
// verifying the current task, run and provider against the authenticated API.
inline void broker(std::shared_ptr<ServiceHost> api, HWND owner, bool allowPersistent)
{
    init_apartment();
    std::string pending;
    char buf[2048];
    DWORD n;
    while (ReadFile(api->output.h, buf, sizeof(buf), &n, nullptr) && n)
    {
        pending.append(buf, n);
        size_t end;
        while ((end = pending.find('\n')) != pending.npos)
        {
            auto line = pending.substr(0, end);
            pending.erase(0, end + 1);
            try
            {
                auto req = JsonObject::Parse(to_hstring(line));
                if (req.HasKey(L"inspection"))
                {
                    api->receiveCheck(get(req, L"id"), req.GetNamedObject(L"inspection"));
                    continue;
                }
                auto p = req.GetNamedObject(L"credential");
                auto taskId = get(p, L"taskId");
                auto runId = get(p, L"runId");
                auto id = get(p, L"provider");
                auto endpoint = get(p, L"base");
                auto agent = get(p,L"agent");
                if (agent != L"codex" && agent != L"claude") continue;
                wstring model;
                auto valid = [&]() {
                    auto t = api->call(L"tasks/" + taskId).GetNamedObject(L"task");
                    auto runs = t.GetNamedArray(L"runs");
                    if (!runs.Size() || get(t, L"agent") != agent || get(t, L"status") != L"running" ||
                        get(runs.GetAt(runs.Size() - 1).GetObject(), L"id") != runId ||
                        get(t, L"provider") != id ||
                        t.GetNamedNumber(L"providerVersion") != p.GetNamedNumber(L"version"))
                        return false;
                    for (auto row : api->call(L"providers").GetNamedArray(L"providers"))
                    {
                        auto info = row.GetObject();
                        if (get(info, L"id") == id && get(info, L"base") == endpoint &&
                            get(info,L"protocol") == (agent == L"codex" ? L"responses" : L"anthropic") &&
                            info.GetNamedNumber(L"version") == p.GetNamedNumber(L"version"))
                        {
                            model = t.HasKey(L"model") ? get(t, L"model") : get(info, L"model");
                            return true;
                        }
                    }
                    return false;
                };
                wstring key;
                if (valid() &&
                    MessageBoxW(
                        owner,
                        (L"仅本次允许 " + agent + L" 使用该渠道的凭据？\n" + model + L"\n" + endpoint + L"\nTask: " + taskId).c_str(),
                        L"Outman", MB_YESNO | MB_DEFBUTTON2) == IDYES &&
                    valid())
                    key = CredentialStore::read(CredentialStore::target(p), allowPersistent);
                JsonObject reply;
                field(reply, L"id", get(req, L"id"));
                field(reply, L"key", key);
                SecureZeroMemory(key.data(), key.size() * 2);
                api->sendPrivate(reply);
            }
            catch (...)
            { /* No approval on malformed or stale control frames. */
            }
        }
    }
}
