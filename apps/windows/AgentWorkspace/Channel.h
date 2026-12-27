#pragma once
#include "CredentialStore.h"
inline void submitRun(ServiceHost &api, JsonObject const &task, JsonObject const &body, wstring const &expectedTarget,
                      JsonObject const &destination)
{
    auto id = get(task, L"id");
    auto path = L"tasks/" + id + L"/";
    auto route = body.GetNamedObject(L"route", task);
    auto provider = destination ? destination : api.call(path + L"provider").GetNamedObject(L"provider");
    auto target = CredentialStore::target(provider);
    if ((!expectedTarget.empty() && target != expectedTarget) ||
        get(provider, L"id") != get(route, L"provider") ||
        provider.GetNamedNumber(L"version") != route.GetNamedNumber(L"providerVersion"))
        throw hresult_error(E_FAIL, L"CHANNEL_UNAVAILABLE");
    auto model = route.HasKey(L"model") ? get(route, L"model") : get(provider, L"model");
    // The pipe request can arrive before the HTTP acknowledgement.
    std::lock_guard lock(api.grantLock);
    auto result = api.call(path + L"runs", body);
    auto run = get(result, L"runId");
    if (get(result, L"id") != id || run.empty())
        throw hresult_error(E_FAIL, L"OPERATION_FAILED");
    std::erase_if(api.grants, [&](auto const &entry) { return entry.second.task == id; });
    api.grants.emplace(run, ServiceHost::Grant{id, get(task, L"agent"), model, target});
}
// Control messages arrive on the service's private stdout pipe. Only answer after
// verifying the current task, run and provider against the authenticated API.
inline void broker(std::shared_ptr<ServiceHost> api, bool allowPersistent)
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
                    auto info = api->call(L"tasks/" + taskId + L"/provider").GetNamedObject(L"provider");
                    if (get(info, L"id") != id || get(info, L"base") != endpoint ||
                        get(info, L"protocol") != (agent == L"codex" ? L"responses" : L"anthropic") ||
                        info.GetNamedNumber(L"version") != p.GetNamedNumber(L"version"))
                        return false;
                    model = t.HasKey(L"model") ? get(t, L"model") : get(info, L"model");
                    return true;
                };
                wstring key;
                auto grant = [&] {
                    std::lock_guard lock(api->grantLock);
                    return api->grants.extract(runId);
                }();
                if (grant && grant.mapped().task == taskId && grant.mapped().agent == agent &&
                    grant.mapped().target == CredentialStore::target(p) && valid() && grant.mapped().model == model)
                    key = CredentialStore::read(
                        grant.mapped().target, allowPersistent || allowSavedTestCredentials);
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
