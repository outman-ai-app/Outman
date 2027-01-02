#include <windows.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <fstream>
#include <iostream>
#include "../AgentWorkspace/Terminal.h"
#include "../AgentWorkspace/Approval.h"
#include "../AgentWorkspace/CodexModel.h"
#include "../AgentWorkspace/CredentialStore.h"
#include "../AgentWorkspace/Diagnostics.h"
#include "../AgentWorkspace/Transcript.h"
#include "../AgentWorkspace/Diff.h"
#include "../AgentWorkspace/Limits.h"
#include "../AgentWorkspace/Schedule.h"
#include "../AgentWorkspace/Usage.h"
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
static_assert(schedule::due(true, 0, 6, true, false));
static_assert(!schedule::due(false, 0, 6, true, false));
static_assert(!schedule::due(true, 1, 5, true, false));
static_assert(!schedule::due(true, 2, 0, false, false));
static_assert(!schedule::due(true, 3, 4, true, true));
static_assert(!schedule::due(true, 3, 3, true, false));
#include <mutex>
#include <condition_variable>
static HANDLE interrupted;
static BOOL WINAPI captureInterrupt(DWORD code)
{
    return code == CTRL_C_EVENT && SetEvent(interrupted);
}
static int vtScreenProbe()
{
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD original{};
    const bool hasConsoleMode = GetConsoleMode(input, &original) != FALSE;
    if (hasConsoleMode)
    {
        DWORD mode = (original & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT)) |
                     ENABLE_VIRTUAL_TERMINAL_INPUT;
        SetConsoleMode(input, mode);
    }
    std::cout << "\x1b[?1049h\x1b[?1h\x1b[2J\x1b[H\x1b[1;34mSCREEN-PROBE\x1b[0m\nPress Up, then type q" << std::flush;
    char received[4]{};
    size_t count = 0;
    while (count < sizeof(received))
    {
        DWORD read{};
        if (!ReadFile(input, received + count, (DWORD)(sizeof(received) - count), &read, nullptr) || !read)
        {
            if (hasConsoleMode) SetConsoleMode(input, original);
            return 103;
        }
        count += read;
    }
    const bool expected = received[0] == 27 && received[1] == 'O' && received[2] == 'A' && received[3] == 'q';
    std::cout << "\x1b[2J\x1b[H\x1b[2;1H\x1b[?1l\x1b[?1049l"
              << (expected ? "UP+TEXT-OK\r\n" : "KEY-SEQUENCE-ERROR\r\n") << std::flush;
    if (hasConsoleMode) SetConsoleMode(input, original);
    return expected ? 0 : 104;
}
int main(int argc, char **argv)
{
    if (argc == 2 && std::string(argv[1]) == "--vt-screen-probe") return vtScreenProbe();
    if (!schedule::validCron(L"*/15 9-17 * * 1-5") || schedule::validCron(L"61 9 * * 1-5") ||
        !schedule::cronMatches(L"0 9 * * 1-5", 0, 9, 29, 12, 1) ||
        schedule::cronMatches(L"0 9 * * 1-5", 1, 9, 29, 12, 1))
        return 42;
    if (schedule::validCron(L"0,61 8 * * *") || schedule::validCron(L"0 0 31 2 *") ||
        schedule::validCron(L"0 0 * * 2,") || schedule::validCron(L"*/0 3 * * 2") ||
        !schedule::cronMatches(L"0,30 9 1 * 7",30,9,27,12,0) ||
        !schedule::cronMatches(L"0 9 1 * 1",0,9,1,12,2)) return 43;
    static_assert(schedule::intervalDue(360,60,5,0) && !schedule::intervalDue(367,60,5,360));
    static_assert(!schedule::intervalDue(420,60,5,0) && schedule::intervalDue(660,60,5,360));
    static_assert(schedule::legacyMask(1)==31 && schedule::legacyMask(3)==16);
    {
        struct SamplePlan
        {
            bool enabled = true;
            std::wstring projectId = L"p", agent = L"codex", time = L"09:00", date, lastRunDay, lastMinute, cron;
            int scheduleType = 2, intervalMinutes = 15;
            unsigned weekMask = 1;
            long long anchor{}, lastRunEpoch{};
        } p;
        std::tm local{};
        local.tm_year=126; local.tm_mon=11; local.tm_mday=31; local.tm_hour=9; local.tm_isdst=-1;
        auto now=std::mktime(&local);
        auto next=[&]{return schedule::nextMinute(p,now);};
        if (next()!=L"2026-12-31 09:00") return 91;
        p.lastMinute=L"2026-12-31T09:00"; p.lastRunDay=L"2026-12-31";
        if (next()!=L"2027-01-01 09:00") return 92;
        p.scheduleType=3;
        if (next()!=L"2027-01-04 09:00") return 93;
        p.scheduleType=4; p.cron=L"*/15 9 * * *";
        if (next()!=L"2026-12-31 09:15") return 94;
        p.cron=L"0 8 29 2 *";
        if (next()!=L"2028-02-29 08:00") return 95;
        p.scheduleType=1; p.anchor=now-61*60;
        if (next()!=L"2026-12-31 09:14") return 96;
        p.scheduleType=0; p.date=L"2026-12-30";
        if (!next().empty()) return 97;
        p.date=L"2027-01-01";
        if (next()!=L"2027-01-01 09:00") return 98;
        p.enabled=false;
        if (!next().empty()) return 99;
    }
    {
        using namespace usageView;
        Dashboard d(500,500,500,720);
        d.add({500,11,0,L"m",{80,10,5,5},true,100,false});
        d.add({500,11,3,L"m",{10,0,0,0},true,-1,false});
        d.add({500,9,0,L"m",{},false,-1,false});
        d.add({499,11,3,L"m",{12,0,0,0},true,1,false});
        d.add({499,13,0,L"m",{15,0,0,0},true,1,false});
        d.add({135,13,0,L"m",{25,0,0,0},true,1,false});
        if (d.total.rows!=3 || d.total.tokens!=110 || d.total.missing!=1 || d.total.priced!=1 || d.total.cost!=100 ||
            d.prior.tokens!=12 || d.history[13]!=15 || d.split[0]!=90 || d.bins()[11]!=110 || d.recent.tokens!=137) return 150;
        Dashboard grouped(500,500,500,720);
        grouped.add({500,11,0,L"m",{90,10,5,5},true,100,false,2,1});
        grouped.add({500,9,0,L"m",{},false,-1,false,1,0});
        if (grouped.total.rows!=d.total.rows || grouped.total.tokens!=d.total.tokens ||
            grouped.total.missing!=d.total.missing || grouped.total.priced!=d.total.priced ||
            grouped.total.cost!=d.total.cost || grouped.trend.back().rows!=3 || grouped.groups[L"m"].rows!=2) return 153;
        Activity a(d.activity,3);
        if (a.days!=2 || a.longest!=2 || a.streak!=2 || a.total!=137 || compact(210000000,false)!=L"2.1亿")return 151;
        Dashboard range(500,411,500,720);
        for(int i=410;i<=500;i++)range.add({i,0,0,L"m",{1,0,0,0},true,-1,false});
        for(auto n:range.bins())if(n!=3)return 152;
    }
    if (argc == 2 && std::string(argv[1]) == "--interactive-probe")
    {
        if (!fs::exists("billing.mjs") || fs::exists("copy.scope")) return 30;
        if (GetEnvironmentVariableW(L"AW_TEST_SECRET", nullptr, 0)) return 36;
        auto block = GetEnvironmentStringsW();
        if (!block) return 37;
        bool leaked = false;
        for (auto p = block; *p; p += wcslen(p) + 1)
            if (auto value = wcschr(p, L'='); value &&
                wcsspn(value + 1, L"0123456789abcdefABCDEF") >= 64) leaked = true;
        FreeEnvironmentStringsW(block);
        if (leaked) return 38;
        interrupted = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!SetConsoleCtrlHandler(captureInterrupt, TRUE)) return 31;
        auto reportSize = [] {
            CONSOLE_SCREEN_BUFFER_INFO info{};
            if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) return false;
            std::cout << "PTY=" << info.srWindow.Right - info.srWindow.Left + 1 << "x"
                      << info.srWindow.Bottom - info.srWindow.Top + 1 << std::endl;
            return true;
        };
        if (!reportSize()) return 32;
        for (int i = 0; i < 2; ++i)
        {
            wchar_t line[128]{};
            DWORD n = 0;
            if (!ReadConsoleW(GetStdHandle(STD_INPUT_HANDLE), line, 127, &n, nullptr)) return 33;
            std::cout << "收到=" << to_string(std::wstring_view(line,n)) << std::flush;
            if (!reportSize()) return 34;
        }
        if (WaitForSingleObject(interrupted, 20000) != WAIT_OBJECT_0) return 35;
        std::cout << "INT_CONFIRMED" << std::endl;
        CloseHandle(interrupted);
        return 0;
    }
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
    auto scheduledCreate = schedule::taskRequest(7, L"检查变更", L"codex", L"provider-test", L"model-test", 4);
    auto scheduledOptions = schedule::runRequest(8, true).GetNamedObject(L"options");
    auto scheduledClaudeRun = schedule::runRequest(9, false);
    auto scheduledWriteOptions = schedule::runRequest(10, true, L"workspace-write").GetNamedObject(L"options");
    assert(scheduledWriteOptions.GetNamedString(L"permissionMode") == L"workspace-write");
    if (scheduledCreate.GetNamedNumber(L"version") != 7 || scheduledCreate.GetNamedString(L"goal") != L"检查变更" || !scheduledCreate.GetNamedBoolean(L"preservePrompt") ||
        scheduledCreate.GetNamedString(L"agent") != L"codex" ||
        scheduledCreate.GetNamedString(L"provider") != L"provider-test" ||
        scheduledCreate.GetNamedString(L"model") != L"model-test" ||
        scheduledCreate.GetNamedNumber(L"providerVersion") != 4 ||
        scheduledOptions.GetNamedString(L"permissionMode") != L"read-only" ||
        scheduledOptions.GetNamedString(L"collaborationMode") != L"default" ||
        scheduledOptions.GetNamedBoolean(L"fastMode") || scheduledClaudeRun.HasKey(L"options"))
        return 96;
    std::cout << "Scheduled task payload and Codex read-only options OK\n";
    auto testCommand = approval::explain(
        LR"({"method":"item/commandExecution/requestApproval","command":"\"C:\\Program Files\\PowerShell\\7\\pwsh.exe\" -Command 'node --test shipping.test.mjs'","reason":"outside the sandbox for a test worker"})", false);
    if (!testCommand.purpose.starts_with(L"运行项目测试") || !testCommand.purpose.ends_with(L"shipping.test.mjs") ||
        testCommand.impact.find(L"受限环境外") == std::wstring::npos || testCommand.details.find(L"pwsh.exe") == std::wstring::npos)
        return 71;
    if (approval::explain(LR"({"tool":"Bash","input":{"command":"node --test a.js && echo other"}})", false).purpose != L"请求执行命令" ||
        approval::explain(LR"({"tool":"Edit","input":{"file_path":"dir/file.txt"}})", false).purpose != L"修改文件 · file.txt" ||
        approval::explain(L"{truncated", true).purpose != L"Incomplete operation details")
        return 72;
    auto path = std::wstring(3200, L'a') + L".test.js";
    auto longRequest = approval::explain(LR"({"tool":"Bash","input":{"command":"node --test )" + path + LR"("}})", true);
    if (!longRequest.purpose.starts_with(L"Run project tests") || longRequest.purpose.size() > 130 ||
        longRequest.details != L"node --test " + path)
        return 73;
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
    files = changes::parse(
        L"diff --git a/a b/a\nnew file mode 100644\n--- /dev/null\n+++ b/a\n@@ -0,0 +1 @@\n+one\n"
        L"diff --git a/b b/b\ndeleted file mode 100644\nGIT binary patch\nliteral 1\n"
        L"diff --git a/c b/d\nrename from c\nrename to d\n"
        L"diff --git a/e b/e\n--- a/e\n+++ b/e\n@@ -999,2 +1002,2 @@\n same\n-before\n+after\n"
        L"\n+++ 中文.md\n+ hi");
    if (files.size() != 5 || files[0].kind != changes::Kind::Added || files[1].kind != changes::Kind::Deleted ||
        !files[1].binary || files[2].kind != changes::Kind::Renamed || files[2].previousName != L"c" ||
        files[2].name != L"d" || files[3].lines.size() != 4 || files[3].lines[1].oldNumber != 999 ||
        files[3].lines[1].number != 1002 || files[3].lines[2].oldNumber != 1000 ||
        files[3].lines[3].oldNumber != 0 || files[4].kind != changes::Kind::Untracked)
        return 90;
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
    terminalText::Decoder decoder;
    terminalText::Log ansiLog;
    for (auto bytes : {"a\x1b[3", "1m\xe4\xb8", "\xad\x1b[48;5;200mB", "\x1b[0mC\x1b]52;c;secret",
                       "\x1b\\\x1b]8;;https://invalid.test\aD", "\x1b[38;2;5;6;7mE"})
        ansiLog.append(decoder.read(bytes));
    if (ansiLog.text != L"a中BCDE" || ansiLog.ranges.size() != 3 || ansiLog.ranges[0].start != 1 ||
        ansiLog.ranges[0].end != 2 || ansiLog.ranges[0].style.foreground != 1 || ansiLog.ranges[1].style.background != 200 ||
        terminalText::rgb(ansiLog.ranges[2].style.foreground, false) != 0x050607) return 62;
    ansiLog.append(decoder.read(std::string(63999, 'x')));
    if (!ansiLog.clipped || ansiLog.text.size() != 64000 || ansiLog.ranges.size() != 1 ||
        ansiLog.ranges.front().start != 0 || ansiLog.ranges.front().end != 64000) return 63;
    terminalText::Decoder progressDecoder;
    terminalText::Log progressLog;
    progressLog.append(progressDecoder.read("download 50%\r"));
    progressLog.append(progressDecoder.read("\x1b[Kdownload 100%\x1b[K\r\nready\n"));
    if (progressLog.text != L"download 100%\nready\n") return 66;
    terminalText::Log eraseLog;
    eraseLog.append(progressDecoder.read("old row\r"));
    eraseLog.append(progressDecoder.read("\x1b[Knew\x1b[K\r\nkeep\n"));
    if (eraseLog.text != L"new\nkeep\n") return 67;
    terminalText::Log eraseModes;
    eraseModes.append(progressDecoder.read("whole line\x1b[2Kclean\r\n"));
    eraseModes.append(progressDecoder.read("prefix remove\x1b[1Ktail\r\n"));
    if (eraseModes.text != L"clean\ntail\n") return 68;
    terminalText::Decoder cursorDecoder;
    terminalText::Log cursorLog;
    cursorLog.append(cursorDecoder.read("abcdef\x1b[3DXYZ"));
    if (cursorLog.text != L"abcXYZ") return 74;
    terminalText::Log cursorColumn;
    cursorColumn.append(cursorDecoder.read("abcdef\x1b[2GZ"));
    if (cursorColumn.text != L"aZcdef") return 76;
    terminalText::Log cursorSave;
    cursorSave.append(cursorDecoder.read("abcdef\x1b[2D\x1b[s\x1b[1GZ\x1b[uX"));
    if (cursorSave.text != L"ZbcdXf") return 77;
    terminalText::Log cursorRows;
    cursorRows.screenRows = 3;
    cursorRows.append(cursorDecoder.read("111\n222\n333\x1b[2A!"));
    if (cursorRows.text != L"111!\n222\n333") return 78;
    terminalText::Log absolutePosition;
    absolutePosition.screenRows = 3;
    absolutePosition.append(cursorDecoder.read("one\ntwo\nthree\x1b[2;2H!"));
    if (absolutePosition.text != L"one\nt!o\nthree") return 79;
    terminalText::Log clearLog;
    clearLog.append(cursorDecoder.read("old screen\x1b[2Jnew screen"));
    if (clearLog.text != L"new screen") return 75;
    terminalText::Log screenLog;
    screenLog.screenRows = 3;
    screenLog.screenColumns = 10;
    screenLog.append(cursorDecoder.read("primary history\n"));
    auto primaryBefore = screenLog.text;
    screenLog.append(cursorDecoder.read("\x1b[?1049h\x1b[2;2Hhello!"));
    if (!screenLog.alternateScreen || screenLog.text.size() != 32 || screenLog.text.substr(11, 6) != L" hello") return 80;
    screenLog.append(cursorDecoder.read("\x1b[2J\x1b[Hclear\x1b[3;1Hdone"));
    if (screenLog.text.substr(0, 5) != L"clear" || screenLog.text.substr(22, 4) != L"done") return 81;
    screenLog.append(cursorDecoder.read("\x1b[?1049l"));
    if (screenLog.alternateScreen || screenLog.text != primaryBefore) return 82;
    screenLog.append(cursorDecoder.read("\x1b[?1049halt\x1b[?1049lrestored"));
    if (screenLog.alternateScreen || screenLog.text != primaryBefore + L"restored") return 86;
    terminalText::Log scrollingScreen;
    scrollingScreen.screenRows = 3;
    scrollingScreen.screenColumns = 10;
    scrollingScreen.append(cursorDecoder.read("\x1b[?1049hrow1\nrow2\nrow3\nrow4"));
    if (scrollingScreen.text.find(L"row1") != std::wstring::npos ||
        scrollingScreen.text.find(L"row4") == std::wstring::npos) return 83;
    scrollingScreen.append(cursorDecoder.read("\x1b[S"));
    if (scrollingScreen.text.find(L"row2") != std::wstring::npos) return 84;
    scrollingScreen.append(cursorDecoder.read("\x1b[T"));
    if (scrollingScreen.text.find(L"row3") == std::wstring::npos ||
        scrollingScreen.text.find(L"row4") == std::wstring::npos) return 85;
    terminalText::Log regionScreen;
    regionScreen.screenRows = 4;
    regionScreen.screenColumns = 10;
    regionScreen.append(cursorDecoder.read("\x1b[?1049h\x1b[1;1Hrow1\x1b[2;1Hrow2\x1b[3;1Hrow3\x1b[4;1Hrow4"));
    regionScreen.append(cursorDecoder.read("\x1b[2;3r\x1b[3;1H\x1b[L"));
    if (regionScreen.text.substr(33, 4) != L"row4" || regionScreen.text.substr(22, 4) != L"    ") return 87;
    regionScreen.append(cursorDecoder.read("\x1b[2;1H\x1b[M"));
    if (regionScreen.text.substr(11, 4) != L"    ") return 88;
    terminalText::Log lineEditScreen;
    lineEditScreen.screenRows = 2;
    lineEditScreen.screenColumns = 10;
    lineEditScreen.append(cursorDecoder.read("\x1b[?1049habcdefghij\x1b[1;3H\x1b[2@"));
    if (lineEditScreen.text.substr(0, 10) != L"ab  cdefgh") return 89;
    terminalText::Log progressScreen;
    progressScreen.screenRows = 2;
    progressScreen.screenColumns = 10;
    progressScreen.append(cursorDecoder.read("\x1b[?1049hold value\r\x1b[Knew\x1b[K"));
    if (progressScreen.text.substr(0, 10) != L"new       ") return 93;
    terminalText::Log unicodeScreen;
    unicodeScreen.screenRows = 2;
    unicodeScreen.screenColumns = 10;
    unicodeScreen.append(cursorDecoder.read("\x1b[?1049hA界B e\xcc\x81"));
    if (unicodeScreen.text.substr(0, 6) != L"A界B e\u0301") return 91;
    terminalText::Log sgrText;
    sgrText.append(cursorDecoder.read("plain\x1b[1;7mreverse-bold\x1b[27;22m normal"));
    auto styled = std::find_if(sgrText.ranges.begin(), sgrText.ranges.end(), [](auto const &range) {
        return range.style.bold && range.style.inverse;
    });
    if (styled == sgrText.ranges.end()) return 92;
    terminalText::Log applicationKeys;
    applicationKeys.screenRows = 2;
    applicationKeys.screenColumns = 10;
    applicationKeys.append(cursorDecoder.read("\x1b[?1049h\x1b[?1h"));
    if (!applicationKeys.applicationCursor) return 94;
    applicationKeys.append(cursorDecoder.read("\x1b[?1l"));
    if (applicationKeys.applicationCursor) return 95;
    applicationKeys.append(cursorDecoder.read("\x1b[?2004h"));
    if (!applicationKeys.bracketedPaste) return 96;
    applicationKeys.append(cursorDecoder.read("\x1b[?2004l"));
    if (applicationKeys.bracketedPaste) return 97;
    terminalText::Decoder manyLineDecoder;
    terminalText::Log manyLineLog;
    std::string manyLines;
    for (int i=1; i<=140; ++i) manyLines += "pane-row-" + std::to_string(i) + "\r\n";
    manyLineLog.append(manyLineDecoder.read(manyLines));
    if (manyLineLog.text.find(L"pane-row-140") == std::wstring::npos ||
        std::count(manyLineLog.text.begin(), manyLineLog.text.end(), L'\n') != 140) return 69;
    terminalText::Decoder chunkDecoder;
    terminalText::Log chunkLog;
    for (int i=1; i<=140; ++i)
    {
        auto row = "pane-row-" + std::to_string(i) + "\r\n";
        chunkLog.append(chunkDecoder.read(std::string_view(row).substr(0, row.size()-1)));
        chunkLog.append(chunkDecoder.read(std::string_view(row).substr(row.size()-1)));
    }
    if (chunkLog.text.find(L"pane-row-140") == std::wstring::npos ||
        std::count(chunkLog.text.begin(), chunkLog.text.end(), L'\n') != 140) return 71;
    if (terminalText::validInput(L"echo \x1b[2J") || terminalText::validInput(L"a\3") ||
        !terminalText::validInput(L"测试\r\nok") || terminalText::lines(L"a\r\nb\nc") != L"a\rb\rc") return 64;
    std::cout << "Terminal ANSI ranges, split UTF-8, progress lines, tail and multi-line input OK\n";
    Terminal term;
    term.start(fs::temp_directory_path().wstring(), [&](auto value) {
        std::lock_guard guard(mutex);
        output += to_string(hstring(value.text));
        changed.notify_all();
    });
    term.send("chcp 65001 >nul\recho READY_OK\r");
    if (!seen("READY_OK"))
        return 2;
    term.send("for /L %i in (1,1,140) do @echo pane-row-%i\r");
    if (!seen("pane-row-140")) return 70;
    Terminal logTerm;
    terminalText::Log conptyLog;
    logTerm.start(fs::temp_directory_path().wstring(), [&](terminalText::Log chunk) {
        std::lock_guard guard(mutex);
        conptyLog.append(chunk);
        changed.notify_all();
    });
    logTerm.send("for /L %i in (1,1,140) do @echo pane-row-%i\r");
    {
        std::unique_lock lock(mutex);
        if (!changed.wait_for(lock, std::chrono::seconds(10), [&] { return conptyLog.text.find(L"pane-row-140") != std::wstring::npos; }))
            return 73;
    }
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
    Terminal ps;
    ps.start(fs::temp_directory_path().wstring(), [&](terminalText::Log chunk) {
        std::lock_guard guard(mutex);
        output += to_string(hstring(chunk.text));
        changed.notify_all();
    }, true);
    ps.send("if (!$env:AW_TEST_SECRET) { Write-Host ('SHELL_'+(6*7)) -ForegroundColor Green }\r");
    if (!seen("SHELL_42")) return 65;
    std::cout << "T07 ConPTY text, cwd, dimensions, Ctrl+C and environment OK\n";
}
