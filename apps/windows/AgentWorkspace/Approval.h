#pragma once
#include <winrt/Windows.Data.Json.h>
#include <string>

namespace approval
{
using std::wstring;
struct Explanation
{
    wstring purpose, impact, details;
};
inline Explanation explain(wstring const &raw, bool en)
{
    using namespace winrt::Windows::Data::Json;
    if (raw == L"写入 messages.md / Write bilingual copy")
        return {raw, {}, {}};
    Explanation result{en ? L"Run a command" : L"请求执行命令",
                       en ? L"Effects unknown. Review the details before allowing."
                          : L"无法确定影响范围，请先展开核对，拿不准时请拒绝。", raw};
    JsonObject data{nullptr};
    if (!JsonObject::TryParse(raw, data))
    {
        result.purpose = en ? L"Incomplete operation details" : L"操作详情不完整";
        return result;
    }
    auto field = [](JsonObject const &o, auto key) { return wstring(o.GetNamedString(key, L"")); };
    auto tool = field(data, L"tool");
    auto method = field(data, L"method");
    auto input = data.GetNamedObject(L"input", JsonObject{});
    if (tool == L"Read" || tool == L"Edit" || tool == L"Write" || method == L"item/fileChange/requestApproval")
    {
        bool read = tool == L"Read";
        result.purpose = read ? (en ? L"Read a file" : L"读取文件") : (en ? L"Change files" : L"修改文件");
        auto file = field(input, L"file_path");
        if (!file.empty())
            result.purpose += L" · " + file.substr(file.find_last_of(L"/\\") + 1, 100);
        result.impact = read ? (en ? L"The model may receive file contents." : L"文件内容可能发送给模型。")
                             : (en ? L"May create, overwrite or remove content." : L"可能新建、覆盖或删除文件内容。");
        return result;
    }
    if (method != L"item/commandExecution/requestApproval" && tool != L"Bash")
    {
        result.purpose = en ? L"Use a tool" : L"请求使用工具";
        return result;
    }
    auto cmd = tool == L"Bash" ? field(input, L"command") : field(data, L"command");
    if (cmd.empty())
        return result;
    auto reason = field(data, L"reason");
    result.details = cmd;
    if (auto cwd = field(data, L"cwd"); !cwd.empty())
        result.details += L"\n\n" + cwd;
    if (!reason.empty())
        result.details += L"\n\n" + reason;
    // Only unwrap a single, quoted PowerShell command. Never execute or expand input.
    if (cmd.starts_with(L"\""))
    {
        auto end = cmd.find(L'"', 1);
        auto exe = cmd.substr(1, end - 1);
        if (end != wstring::npos && (exe.ends_with(L"\\pwsh.exe") || exe.ends_with(L"\\powershell.exe")) &&
            cmd.substr(end + 1).starts_with(L" -Command '") && cmd.ends_with(L"'"))
            cmd = cmd.substr(end + 12, cmd.size() - end - 13);
    }
    bool simple = cmd.find_first_not_of(L"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ ._-/:\\") == wstring::npos;
    auto arg = cmd.starts_with(L"node --test ") ? cmd.substr(12) : L"";
    if (simple && (cmd == L"node --test" || cmd == L"npm test" || cmd == L"pnpm test" ||
                   (!arg.empty() && !arg.starts_with(L"-") && arg.find(L' ') == wstring::npos)))
    {
        result.purpose = en ? L"Run project tests" : L"运行项目测试，检查代码是否符合预期";
        if (!arg.empty())
            result.purpose += L" · " + arg.substr(0, 100);
        result.impact = en ? L"Tests execute project code and may change files or access the network."
                           : L"测试会执行项目代码，可能修改文件或访问网络。";
    }
    else if (cmd == L"git status" || cmd == L"git status --short" || cmd == L"git diff" || cmd == L"git diff --stat")
    {
        result.purpose = en ? L"Check project changes" : L"查看项目中有哪些改动";
        result.impact = en ? L"File names or changes may reach the model." : L"文件名或改动内容可能发送给模型。";
    }
    else if (simple && (cmd.starts_with(L"Get-Content ") || cmd.starts_with(L"cat ") || cmd == L"Get-ChildItem"))
    {
        result.purpose = en ? L"Inspect files" : L"查看文件或目录";
        result.impact = en ? L"Names or file contents may reach the model." : L"文件名或内容可能发送给模型。";
    }
    if (method == L"item/commandExecution/requestApproval")
    {
        bool worker = reason.find(L"outside the sandbox") != wstring::npos && reason.find(L"test worker") != wstring::npos;
        result.impact = wstring(worker ? (en ? L"Requests a test process outside the sandbox. " : L"申请在受限环境外启动测试子进程。")
                                      : (en ? L"May run outside normal restrictions. " : L"可能在受限环境外执行。")) + result.impact;
    }
    return result;
}
}
