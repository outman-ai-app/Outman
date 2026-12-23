#pragma once
#include "ServiceHost.h"
#include <map>
#include <atomic>
struct Terminal
{
    HPCON console{};
    Handle input, output, process, job;
    std::thread reader;
    void start(wstring cwd, std::function<void(std::string)> show)
    {
        Handle in, out, thread;
        check_bool(CreatePipe(in.put(), input.put(), nullptr, 0));
        check_bool(CreatePipe(output.put(), out.put(), nullptr, 0));
        check_hresult(CreatePseudoConsole({80, 25}, in.h, out.h, 0, &console));
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        std::vector<BYTE> buffer(bytes);
        si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)buffer.data();
        check_bool(InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes));
        check_bool(UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                                             console, sizeof(console), nullptr, nullptr));
        wchar_t sys[MAX_PATH];
        GetSystemDirectoryW(sys, MAX_PATH);
        auto shell = wstring(sys) + L"\\cmd.exe";
        auto cmd = L"\"" + shell + L"\" /d /q";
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
            std::string pending;
            int state = 0;
            while (ReadFile(output.h, buf, sizeof(buf), &n, nullptr) && n)
            {
                for (DWORD i = 0; i < n; i++)
                {
                    auto c = buf[i];
                    if (state == 1)
                    {
                        state = c == '[' ? 2 : c == ']' ? 3 : 0;
                        continue;
                    }
                    if (state == 2)
                    {
                        if (c >= '@' && c <= '~')
                            state = 0;
                        continue;
                    }
                    if (state == 3)
                    {
                        if (c == 7)
                            state = 0;
                        else if (c == 27)
                            state = 4;
                        continue;
                    }
                    if (state == 4)
                    {
                        state = 0;
                        continue;
                    }
                    if (c == 27)
                    {
                        state = 1;
                        continue;
                    }
                    if ((unsigned char)c >= 32 || c == '\n' || c == '\t')
                        pending += c;
                }
                if (!pending.empty() && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pending.data(),
                                                            (int)pending.size(), nullptr, 0) > 0)
                {
                    show(pending);
                    pending.clear();
                }
                if (pending.size() > 64000)
                    pending.clear();
            }
        });
    }
    void resize(short cols, short rows)
    {
        check_hresult(ResizePseudoConsole(console, {cols, rows}));
    }
    void send(std::string const &data)
    {
        DWORD n;
        check_bool(WriteFile(input.h, data.data(), (DWORD)data.size(), &n, nullptr));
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
