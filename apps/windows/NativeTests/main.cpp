#include <windows.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <fstream>
#include <iostream>
#include "../AgentWorkspace/Terminal.h"
#include "../AgentWorkspace/CodexModel.h"
#include "../AgentWorkspace/CredentialStore.h"
#include "../AgentWorkspace/Diagnostics.h"
#include "../AgentWorkspace/Transcript.h"
#include "../AgentWorkspace/Diff.h"
#include "../AgentWorkspace/Limits.h"
#include "../AgentWorkspace/Schedule.h"
#include "../AgentWorkspace/WorkspaceLayout.h"
static_assert(workspaceLayout::details(740, 640) == 320);
static_assert(workspaceLayout::details(1200, 0) == 348);
static_assert(workspaceLayout::details(840, 0) == 310);
static_assert(workspaceLayout::details(1200, 800) == 640);
static_assert(workspaceLayout::details(1200, 1) == 310);
static_assert(workspaceLayout::pixels(480, 96) == 480);
static_assert(workspaceLayout::pixels(480, 120) == 600);
static_assert(workspaceLayout::pixels(480, 144) == 720);
static_assert(workspaceLayout::pixels(480, 168) == 840);
static_assert(workspaceLayout::pixels(480, 192) == 960);
static_assert(schedule::includes(0, 6) && !schedule::includes(0, 7));
static_assert(schedule::includes(1, 4) && !schedule::includes(1, 5) && !schedule::includes(1, -1));
static_assert(schedule::includes(2, 0) && !schedule::includes(2, 1));
static_assert(schedule::includes(3, 4) && !schedule::includes(3, 5) && !schedule::includes(4, 4));
#include <mutex>
#include <condition_variable>
static HANDLE interrupted;
static BOOL WINAPI captureInterrupt(DWORD code)
{
    return code == CTRL_C_EVENT && SetEvent(interrupted);
}
int main(int argc, char **argv)
{
    if (argc == 2 && std::string(argv[1]) == "--probe")
    {
        CONSOLE_SCREEN_BUFFER_INFO info{};
        interrupted = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!SetConsoleCtrlHandler(captureInterrupt, TRUE) ||
            !GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info))
            return 10;
        if (GetEnvironmentVariableW(L"AW_TEST_SECRET", nullptr, 0))
            return 11;
        if (!fs::equivalent(fs::current_path(), fs::temp_directory_path()))
            return 12;
        std::cout << "SIZE=" << info.srWindow.Right - info.srWindow.Left + 1 << "x"
                  << info.srWindow.Bottom - info.srWindow.Top + 1 << std::endl;
        if (WaitForSingleObject(interrupted, 15000) != WAIT_OBJECT_0)
            return 13;
        std::cout << "CTRL_RECEIVED" << std::endl;
        CloseHandle(interrupted);
        return 0;
    }
    winrt::init_apartment();
    if (argc == 3 && std::string(argv[1]) == "--verify-disposable")
    {
        const auto suffix = to_hstring(argv[2]);
        const std::wstring id(suffix);
        if (id.size() != 64 || id.find_first_not_of(L"0123456789abcdef") != id.npos)
            return 88;
        const auto target = L"Outman.NativeTests/" + id;
        return CredentialStore::state(target, true) == CredentialStore::State::Saved &&
               CredentialStore::read(target) == L"synthetic-" + id &&
               CredentialStore::read(target, false).empty() ? 0 : 89;
    }
    if (argc == 2 && std::string(argv[1]) == "--test-credential")
    {
        // A unique disposable test target. Never enumerate or read user credentials.
        const auto id = randomHex();
        const auto name = L"Outman.NativeTests/" + id;
        const auto sample = L"synthetic-" + id;
        if (!CredentialStore::save(name, sample))
            return 85;
        const auto exe = base() / L"NativeTests.exe";
        auto line = L"\"" + exe.wstring() + L"\" --verify-disposable " + id;
        STARTUPINFOW startup{sizeof(STARTUPINFOW)};
        PROCESS_INFORMATION proc{};
        bool matches = false;
        if (CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                           nullptr, nullptr, &startup, &proc))
        {
            Handle child{proc.hProcess}, thread{proc.hThread};
            DWORD code = 1;
            matches = WaitForSingleObject(child.h, 15000) == WAIT_OBJECT_0 &&
                      GetExitCodeProcess(child.h, &code) && code == 0;
        }
        if (!CredDeleteW(name.c_str(), CRED_TYPE_GENERIC, 0))
            return 86;
        return matches && CredentialStore::state(name, true) == CredentialStore::State::Missing ? 0 : 87;
    }
    {
        const hresult_error failure(E_FAIL, L"synthetic-credential-in-error-message");
        std::ostringstream summary;
        writeDiagnostic(summary, "launch", failure.code());
        if (summary.str() != "launch HRESULT=0x80004005\n")
            return 90;
    }
    auto localModel = [](std::string wire, std::string base) {
        std::istringstream config(
            "model = \"sample-model\" # default\nmodel_provider = 'Sample'\n"
            "[model_providers.Other]\nbase_url = 'https://example.invalid/v1'\nwire_api = 'responses'\n"
            "[model_providers.Sample]\nbase_url = '" + base + "'\nwire_api = '" + wire + "'\n"
            "[profiles.other]\nmodel = 'other-model'\n");
        return codexModel::parse(config, "https://example.invalid/v1");
    };
    if (localModel("responses", "https://example.invalid/v1/") != "sample-model" ||
        !localModel("responses", "https://example.invalid/other").empty() ||
        !localModel("chat", "https://example.invalid/v1").empty())
        return 83;
    if (!codexModel::valid("team/model:v2") || codexModel::valid("--help") || codexModel::valid("SK-secret") ||
        codexModel::valid("model name") || codexModel::valid(std::string(101, 'x')))
        return 84;
    auto proxy = serviceProxy::parse(L"http=unused:80; HTTPS=127.0.0.1:8080", L"*.example.org;intranet;<local>");
    if (proxy.https != L"http://127.0.0.1:8080" ||
        proxy.bypass != L"localhost,127.0.0.1,::1,[::1],*.example.org,intranet" ||
        serviceProxy::parse(L"proxy.example:8081", L"").https != L"http://proxy.example:8081" ||
        serviceProxy::parse(L"https://proxy.example:8443", L"").https != L"https://proxy.example:8443" ||
        !serviceProxy::parse(L"proxy.example:65536", L"").https.empty() ||
        !serviceProxy::parse(L"proxy.example:8080", L"*").https.empty() ||
        !serviceProxy::parse(L"http=unused:80", L"").https.empty() ||
        !serviceProxy::parse(L"user:pass@proxy.example", L"").https.empty() ||
        !serviceProxy::parse(L"socks5://proxy.example:1080", L"").https.empty())
        return 81;
    auto serviceEnv = childEnvironment(proxy);
    if (serviceEnv.find(L"NODE_USE_ENV_PROXY=1") == wstring::npos ||
        serviceEnv.find(L"HTTPS_PROXY=" + proxy.https) == wstring::npos ||
        serviceEnv.find(L"NO_PROXY=" + proxy.bypass) == wstring::npos ||
        serviceEnv[serviceEnv.size() - 2] || serviceEnv.back() ||
        childEnvironment().find(L"PROXY=") != wstring::npos)
        return 82;
    JsonObject record, request;
    auto channelId = randomHex();
    field(record, L"id", channelId);
    field(request, L"provider", channelId);
    for (auto const &p : {record, request})
    {
        p.SetNamedValue(L"version", winrt::Windows::Data::Json::JsonValue::CreateNumberValue(2));
        field(p, L"base", L"https://example.invalid");
    }
    auto target = CredentialStore::target(record);
    if (CredentialStore::state(target, false) != CredentialStore::State::Missing ||
        CredentialStore::target(request) != target ||
        CredentialStore::save(target, L"test-one", false) || CredentialStore::read(target, false) != L"test-one" ||
        CredentialStore::state(target, false) != CredentialStore::State::Session ||
        !CredentialStore::read(target + L"/different", false).empty() ||
        CredentialStore::save(target, L"test-two", false) || CredentialStore::read(target, false) != L"test-two")
        return 61;
    CredentialStore::forgetSessionKey(target);
    if (CredentialStore::state(target, false) != CredentialStore::State::Missing ||
        !CredentialStore::read(target, false).empty())
        return 62;
    if (changes::reportPath(L"? 项目/新 文档.md") != L"项目/新 文档.md" ||
        changes::reportPath(L"R100\ta.txt\tb.txt") != L"b.txt" ||
        changes::reportPath(L"D\told.txt") != L"old.txt" || changes::reportPath(L"x") != L"x")
        return 40;
    const auto parts = transcript::split(L"中文\r\n```js\r\n  x();\r\n```\n后续\n```\npartial");
    if (parts.size() != 4 || parts[0].body != L"中文" || parts[1].language != L"js" ||
        parts[1].body != L"  x();\n" || parts[2].code || !parts[3].code || parts[3].body != L"partial")
        return 15;
    if (transcript::split(L"inline ``` value").front().code)
        return 16;
    auto formatted = transcript::paragraphs(L"## 确认\n- **单测** `x()<b>`\n> 只读\n**未结束");
    if (formatted.size() != 4 || formatted[0].heading != 2 || formatted[0].spans[0].text != L"确认" ||
        formatted[1].spans.size() != 4 || formatted[1].spans[1].style != transcript::Style::Strong ||
        formatted[1].spans[3].text != L"x()<b>" || !formatted[2].quote ||
        formatted[3].spans[0].text != L"**未结束")
        return 23;
    std::wstring many = L"开头" + std::wstring(400, L'\n') + L"末尾";
    if (transcript::paragraphs(many).front().spans.front().text != many)
        return 24;
    std::wstring log;
    if (transcript::appendLog(log, L"甲\U0001F680", 4) || !transcript::appendLog(log, L"乙丙丁", 4) ||
        log != L"乙丙丁")
        return 17;
    for (int i = 0; i < 10000; ++i)
        transcript::appendLog(log, L"第 123 行 中文\n");
    if (log.size() > 64000 || !log.ends_with(L"第 123 行 中文\n"))
        return 18;
    auto files = changes::parse(
        L"diff --git a/x y b/x y\n--- a/x y\t\n+++ b/x y\t\n@@ -3,2 +4,2 @@\n same\n--- old\n+++ new\n"
        L"@@ -9 +10 @@\n-a\n+b\n\n+++ 文档.md\n+ 中文\r+ \n+ \n+++ b/new\n+ second\n+++ image\n[binary]");
    if (files.size() != 4 || files[0].name != L"x y" || files[0].added != 2 || files[0].removed != 2 ||
        files[0].lines[2].number != 4 || files[0].lines.back().number != 10 || files[1].name != L"文档.md" ||
        files[1].added != 1 || files[1].lines.front().text != L"中文" || files[2].name != L"b/new" ||
        files[2].added != 1 || files[3].added || files[3].lines.front().text != L"[binary]")
        return 19;
    files = changes::parse(L"diff --git a/file b/file\n--- a/file\n+++ /dev/null\n@@ -1 +0,0 @@\n-text\n");
    if (files.size() != 1 || files[0].name != L"file" || files[0].removed != 1 || !changes::parse(L"").empty())
        return 20;
    files = changes::parse(L"\n+++ photo.png\n[binary]\n+++ after.md\n+ test\n+ ");
    if (files.size() != 2 || files[1].added != 1 || files[1].lines.front().text != L"test")
        return 21;
    if (limits::usd(1) != L"USD 0.000001" || limits::usd(850000) != L"USD 0.850000" ||
        limits::amount(L"1.00") != -1 || limits::amount(L"-9") != -1 || limits::amount(L"1000000") != 1000000 ||
        limits::ratesReady(L"1,2,3,") || limits::ratesReady(L"1,2,-3,4") || !limits::ratesReady(L"1,0,3,4") ||
        limits::ratesReady(L"1,2,3,4,5"))
        return 22;
    std::ifstream f("contracts/v1/event.json");
    std::string s((std::istreambuf_iterator<char>(f)), {});
    auto o = winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(s));
    if (o.GetNamedNumber(L"seq") != 3 ||
        o.GetNamedObject(L"payload").GetNamedString(L"text") != L"中文 / Hello")
        return 1;
    std::cout << "T22 native JSON OK\n";
    std::string output;
    std::mutex mutex;
    std::condition_variable changed;
    auto seen = [&](std::string text) {
        std::unique_lock lock(mutex);
        return changed.wait_for(lock, std::chrono::seconds(10),
                                [&] { return output.find(text) != std::string::npos; });
    };
    SetEnvironmentVariableW(L"AW_TEST_SECRET", L"test-only");
    Terminal term;
    term.start(fs::temp_directory_path().wstring(), [&](auto value) {
        std::lock_guard guard(mutex);
        output += value;
        changed.notify_all();
    });
    term.send("chcp 65001 >nul\recho READY_OK\r");
    if (!seen("READY_OK"))
        return 2;
    term.resize(110, 36);
    term.send("echo 中文\r");
    if (!seen("中文"))
        return 3;
    term.send("\"" + to_string((base() / L"NativeTests.exe").wstring()) + "\" --probe\r");
    if (!seen("SIZE=110x36"))
        return 4;
    term.send("\x03");
    if (!seen("CTRL_RECEIVED"))
        return 5;
    std::cout << "T07 ConPTY text, cwd, dimensions, Ctrl+C and environment OK\n";
}
