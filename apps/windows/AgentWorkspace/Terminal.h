#pragma once
#include "ServiceHost.h"
#include "TerminalText.h"
#include <atomic>
struct Terminal
{
    HPCON console{};
    COORD size{80, 25};
    Handle input, output, process, job;
    std::thread reader;
    void start(wstring cwd, std::function<void(terminalText::Log)> show, bool powershell = false)
    {
        Handle in, out, thread;
        check_bool(CreatePipe(in.put(), input.put(), nullptr, 0));
        check_bool(CreatePipe(output.put(), out.put(), nullptr, 0));
        check_hresult(CreatePseudoConsole(size, in.h, out.h, 0, &console));
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        std::vector<BYTE> buffer(bytes);
        si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)buffer.data();
        check_bool(InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes));
        check_bool(UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, console,
                                             sizeof(console), nullptr, nullptr));
        wchar_t sys[MAX_PATH];
        auto len = GetSystemDirectoryW(sys, MAX_PATH);
        check_bool(len && len < MAX_PATH);
        auto shell = wstring(sys) + (powershell ? L"\\WindowsPowerShell\\v1.0\\powershell.exe" : L"\\cmd.exe");
        auto cmd =
            L"\"" + shell +
            (powershell
                 ? L"\" -NoLogo -NoProfile -NoExit -Command \"Remove-Module PSReadLine -ErrorAction SilentlyContinue\""
                 : L"\" /d /q");
        auto env = childEnvironment();
        job.h = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        check_bool(SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &info, sizeof(info)));
        PROCESS_INFORMATION pi{};
        auto ok = CreateProcessW(shell.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                                 CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
                                 env.data(), cwd.c_str(), &si.StartupInfo, &pi);
        DeleteProcThreadAttributeList(si.lpAttributeList);
        check_bool(ok);
        process.h = pi.hProcess;
        thread.h = pi.hThread;
        if (!AssignProcessToJobObject(job.h, process.h))
        {
            TerminateProcess(process.h, 1);
            throw hresult_error(E_FAIL);
        }
        ResumeThread(thread.h);
        reader = std::thread([this, show] {
            char buf[8192];
            DWORD n;
            terminalText::Decoder decoder;
            while (ReadFile(output.h, buf, sizeof(buf), &n, nullptr) && n)
            {
                auto chunk = decoder.read({buf, n});
                if (!chunk.text.empty() || !chunk.edits.empty())
                    show(std::move(chunk));
            }
        });
    }
    void resize(short cols, short rows)
    {
        if (size.X == cols && size.Y == rows)
            return;
        check_hresult(ResizePseudoConsole(console, {cols, rows}));
        size = {cols, rows};
    }
    void send(std::string const &data)
    {
        DWORD n;
        check_bool(WriteFile(input.h, data.data(), (DWORD)data.size(), &n, nullptr));
    }
    bool hasCommand() const
    {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION counts{};
        if (!job.h || !QueryInformationJobObject(job.h, JobObjectBasicAccountingInformation, &counts, sizeof(counts), nullptr))
            return false;
        // The interactive shell itself stays alive between commands.
        return counts.ActiveProcesses > (WaitForSingleObject(process.h, 0) == WAIT_TIMEOUT ? 1u : 0u);
    }
    ~Terminal()
    {
        if (job.h)
            TerminateJobObject(job.h, 0);
        if (console)
            ClosePseudoConsole(console);
        if (reader.joinable())
            reader.join();
    }
};
