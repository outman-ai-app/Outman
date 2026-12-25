#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#include "ServiceProxy.h"
#include <shlobj.h>
#include <filesystem>
#include <thread>
#include <fstream>
#include <functional>
#include <future>
#include <mutex>
#include <map>
#include <winrt/Windows.Data.Json.h>
#pragma comment(lib, "bcrypt")
#pragma comment(lib, "winhttp")
#pragma comment(lib, "shell32")
namespace fs = std::filesystem;
using namespace winrt;
using namespace winrt::Windows::Data::Json;
using std::wstring;
struct Handle
{
    HANDLE h{};
    ~Handle()
    {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
    HANDLE *put()
    {
        return &h;
    }
};
inline fs::path base()
{
    wchar_t path[32768];
    GetModuleFileNameW(nullptr, path, 32768);
    return fs::path(path).parent_path();
}
inline wstring randomHex()
{
    unsigned char bytes[32];
    if (BCryptGenRandom(nullptr, bytes, 32, BCRYPT_USE_SYSTEM_PREFERRED_RNG))
        throw hresult_error(E_FAIL);
    wstring s;
    for (auto b : bytes)
    {
        s += L"0123456789abcdef"[b >> 4];
        s += L"0123456789abcdef"[b & 15];
    }
    return s;
}
inline void field(JsonObject const &o, hstring const &key, std::wstring_view val)
{
    o.SetNamedValue(key, JsonValue::CreateStringValue(hstring(val)));
}
inline void version(JsonObject const &o, double val)
{
    o.SetNamedValue(L"version", JsonValue::CreateNumberValue(val));
}
struct Http
{
    HINTERNET h;
    ~Http()
    {
        if (h)
            WinHttpCloseHandle(h);
    }
};
inline wstring childEnvironment(serviceProxy::Settings const &proxy = {})
{
    auto less = [](wstring const &a, wstring const &b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; };
    std::map<wstring, wstring, decltype(less)> values;
    for (auto key : {L"APPDATA", L"ComSpec", L"CODEX_HOME", L"CLAUDE_CONFIG_DIR", L"HOME", L"LOCALAPPDATA", L"Path", L"PATHEXT", L"ProgramFiles",
                     L"ProgramFiles(x86)", L"SystemRoot", L"TEMP", L"TMP", L"USERPROFILE", L"WINDIR"})
    {
        wchar_t val[32768];
        auto len = GetEnvironmentVariableW(key, val, 32768);
        if (len && len < 32768)
            values[key] = val;
    }
    if (!proxy.https.empty())
    {
        values[L"HTTPS_PROXY"] = proxy.https;
        values[L"NO_PROXY"] = proxy.bypass;
        values[L"NODE_USE_ENV_PROXY"] = L"1";
    }
    wstring env;
    for (auto const &[key, value] : values)
    {
        env += key + L"=" + value;
        env.push_back(0);
    }
    env.push_back(0);
    return env;
}
struct ServiceHost
{
    Handle job, process, input, output;
    wstring token = randomHex();
    int port{};
    std::mutex pipeLock, pendingLock;
    // One grant per explicitly submitted run, scoped to this service process.
    struct Grant { wstring task, agent, model, target; };
    std::mutex grantLock;
    std::map<wstring, Grant> grants;
    std::map<wstring, std::promise<JsonObject>> pendingChecks;
    void sendPrivate(JsonObject frame)
    {
        std::lock_guard lock(pipeLock);
        auto data = to_string(frame.Stringify()) + "\n";
        DWORD sent{};
        auto ok = WriteFile(input.h, data.data(), (DWORD)data.size(), &sent, nullptr);
        SecureZeroMemory(data.data(), data.size());
        if (!ok || sent != data.size())
            throw hresult_error(E_FAIL);
    }
    void receiveCheck(wstring const &id, JsonObject result)
    {
        std::lock_guard lock(pendingLock);
        if (auto it = pendingChecks.find(id); it != pendingChecks.end())
        {
            it->second.set_value(result);
            pendingChecks.erase(it);
        }
    }
    JsonObject inspect(JsonObject frame)
    {
        auto id = randomHex();
        field(frame, L"id", id);
        std::future<JsonObject> result;
        {
            std::lock_guard lock(pendingLock);
            result = pendingChecks[id].get_future();
        }
        try
        {
            sendPrivate(frame);
            if (result.wait_for(std::chrono::seconds(12)) == std::future_status::ready)
                return result.get();
        }
        catch (...) {}
        std::lock_guard lock(pendingLock);
        pendingChecks.erase(id);
        return nullptr;
    }
    void start(fs::path dir, bool demo)
    {
        auto service = base() / L"service", node = service / L"node.exe";
        auto args = L"\"" + node.wstring() + L"\" \"" + (service / L"boot.mjs").wstring() + L"\"";
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        Handle reader, writer, err, thread;
        check_bool(CreatePipe(reader.put(), input.put(), &sa, 0));
        check_bool(CreatePipe(output.put(), writer.put(), &sa, 0));
        check_bool(SetHandleInformation(input.h, HANDLE_FLAG_INHERIT, 0));
        check_bool(SetHandleInformation(output.h, HANDLE_FLAG_INHERIT, 0));
        err.h = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0,
                            nullptr);
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput = reader.h;
        si.StartupInfo.hStdOutput = writer.h;
        si.StartupInfo.hStdError = err.h;
        HANDLE handles[]{reader.h, writer.h, err.h};
        SIZE_T n = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
        std::vector<BYTE> storage(n);
        si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)storage.data();
        check_bool(InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n));
        check_bool(UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles,
                                             sizeof(handles), nullptr, nullptr));
        job.h = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        check_bool(SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &info, sizeof(info)));
        PROCESS_INFORMATION pi{};
        auto env = childEnvironment(serviceProxy::current());
        auto ok = CreateProcessW(node.c_str(), args.data(), nullptr, nullptr, TRUE,
                                 CREATE_SUSPENDED | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT |
                                     CREATE_UNICODE_ENVIRONMENT,
                                 env.data(), service.c_str(), &si.StartupInfo, &pi);
        auto error = GetLastError();
        DeleteProcThreadAttributeList(si.lpAttributeList);
        if (!ok)
            throw hresult_error(HRESULT_FROM_WIN32(error));
        process.h = pi.hProcess;
        thread.h = pi.hThread;
        if (!AssignProcessToJobObject(job.h, process.h))
        {
            TerminateProcess(process.h, 1);
            throw hresult_error(E_FAIL);
        }
        ResumeThread(thread.h);
        JsonObject cfg;
        auto nonce = randomHex();
        field(cfg, L"token", token);
        field(cfg, L"instance", nonce);
        field(cfg, L"dir", dir.wstring());
        cfg.SetNamedValue(L"protocol", JsonValue::CreateNumberValue(1));
        cfg.SetNamedValue(L"demo", JsonValue::CreateBooleanValue(demo));
        auto data = to_string(cfg.Stringify()) + "\n";
        DWORD sent;
        check_bool(WriteFile(input.h, data.data(), (DWORD)data.size(), &sent, nullptr));
        std::string line;
        for (int i = 0; i < 600; i++)
        {
            DWORD count = 0;
            check_bool(PeekNamedPipe(output.h, nullptr, 0, nullptr, &count, nullptr));
            if (count)
            {
                char buf[2048];
                check_bool(ReadFile(output.h, buf, sizeof(buf), &count, nullptr));
                line.append(buf, count);
                if (line.find('\n') != line.npos)
                    break;
            }
            if (WaitForSingleObject(process.h, 25) != WAIT_TIMEOUT)
                throw hresult_error(E_FAIL, L"Nitro exited");
        }
        auto result = JsonObject::Parse(to_hstring(line));
        if (result.GetNamedString(L"instance") != nonce || result.GetNamedNumber(L"protocol") != 1)
            throw hresult_error(E_FAIL, L"Protocol mismatch");
        port = (int)result.GetNamedNumber(L"port");
    }
    JsonObject call(wstring path, JsonObject body = nullptr, std::function<void(JsonObject)> stream = {})
    {
        Http session{WinHttpOpen(L"outman", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0)};
        WinHttpSetTimeouts(session.h, 3000, 3000, 10000, 30000);
        Http connection{WinHttpConnect(session.h, L"127.0.0.1", (INTERNET_PORT)port, 0)};
        Http req{WinHttpOpenRequest(connection.h,
                                    body ? (path.starts_with(L"agents/") || path.starts_with(L"providers/") ||
                                                    path.ends_with(L"/budget")
                                                ? L"PUT"
                                                : L"POST")
                                         : L"GET",
                                    (L"/api/v1/" + path).c_str(), nullptr, nullptr, nullptr, 0)};
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        check_bool(WinHttpSetOption(req.h, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)));
        auto headers = L"Authorization: Bearer " + token + L"\r\nContent-Type: application/json\r\n";
        std::string s;
        if (body)
        {
            field(body, L"commandId", randomHex());
            s = to_string(body.Stringify());
        }
        check_bool(
            WinHttpSendRequest(req.h, headers.c_str(), -1, s.data(), (DWORD)s.size(), (DWORD)s.size(), 0));
        check_bool(WinHttpReceiveResponse(req.h, nullptr));
        char buf[8192];
        DWORD n;
        s.clear();
        for (;;)
        {
            DWORD available = 0;
            check_bool(WinHttpQueryDataAvailable(req.h, &available));
            if (!available)
                break;
            check_bool(WinHttpReadData(req.h, buf, available > sizeof(buf) ? sizeof(buf) : available, &n));
            if (!n)
                break;
            s.append(buf, n);
            if (stream)
            {
                size_t end;
                while ((end = s.find('\n')) != s.npos)
                {
                    auto l = s.substr(0, end);
                    s.erase(0, end + 1);
                    if (l.starts_with("data: "))
                        stream(JsonObject::Parse(to_hstring(l.substr(6))));
                }
            }
        }
        if (stream)
            return nullptr;
        auto o = JsonObject::Parse(to_hstring(s));
        if (o.HasKey(L"code"))
            throw hresult_error(E_FAIL, o.GetNamedString(L"code"));
        return o;
    }
};
