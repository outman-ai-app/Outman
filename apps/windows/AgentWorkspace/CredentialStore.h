#pragma once
#include "ServiceHost.h"
#include <wincred.h>
#include <map>
#include <mutex>
#pragma comment(lib, "Advapi32.lib")
namespace CredentialStore
{
inline wstring target(JsonObject const &p)
{
    // Provider records carry id. Broker requests carry provider.
    auto id = p.HasKey(L"provider") ? p.GetNamedString(L"provider") : p.GetNamedString(L"id");
    return L"AgentWorkspace/" + wstring(id) + L"/" +
           std::to_wstring((int)p.GetNamedNumber(L"version")) + L"/" + wstring(p.GetNamedString(L"base"));
}
// The broker reads on a worker thread. A session key is scoped to the exact
// provider, version and origin used by the persisted credential.
struct SessionKey
{
    wstring value;
    void clear() { SecureZeroMemory(value.data(), value.size() * sizeof(wchar_t)); }
    ~SessionKey() { clear(); }
};
inline std::mutex sessionLock;
inline std::map<wstring, SessionKey> sessionKeys;
inline bool save(wstring name, wstring value, bool persist = true)
{
    CREDENTIALW c{};
    c.Type = CRED_TYPE_GENERIC;
    c.TargetName = name.data();
    c.CredentialBlob = (LPBYTE)value.data();
    c.CredentialBlobSize = (DWORD)(value.size() * 2);
    c.Persist = CRED_PERSIST_LOCAL_MACHINE;
    std::lock_guard guard(sessionLock);
    bool ok = persist && CredWriteW(&c, 0);
    if (ok)
        sessionKeys.erase(name);
    else
    {
        auto &key = sessionKeys[name];
        key.clear();
        key.value = value;
    }
    SecureZeroMemory(value.data(), value.size() * 2);
    return ok;
}
inline void forgetSessionKey(wstring const &name)
{
    std::lock_guard guard(sessionLock);
    sessionKeys.erase(name);
}
enum class State { Missing, Session, Saved };
inline State state(wstring const &name, bool allowPersistent)
{
    std::lock_guard guard(sessionLock);
    if (sessionKeys.contains(name))
        return State::Session;
    PCREDENTIALW c = nullptr;
    if (!allowPersistent || !CredReadW(name.c_str(), CRED_TYPE_GENERIC, 0, &c))
        return State::Missing;
    bool present = c->CredentialBlobSize > 0;
    SecureZeroMemory(c->CredentialBlob, c->CredentialBlobSize);
    CredFree(c);
    return present ? State::Saved : State::Missing;
}
inline wstring read(wstring name, bool allowPersistent = true)
{
    std::lock_guard guard(sessionLock);
    if (auto it = sessionKeys.find(name); it != sessionKeys.end())
        return it->second.value;
    PCREDENTIALW c = nullptr;
    if (!allowPersistent || !CredReadW(name.c_str(), CRED_TYPE_GENERIC, 0, &c))
        return {};
    wstring value((wchar_t *)c->CredentialBlob, c->CredentialBlobSize / 2);
    SecureZeroMemory(c->CredentialBlob, c->CredentialBlobSize);
    CredFree(c);
    return value;
}
} // namespace CredentialStore
