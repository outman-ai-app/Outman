#pragma once
#include <shlobj.h>
#include <optional>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "uuid.lib")

// This shortcut belongs to the current Windows user. Test profiles use a private folder.
namespace startup
{
enum class State { Off, On, Conflict, Unavailable };

inline State shortcut(fs::path const &testDir, std::optional<bool> enable = {}) noexcept
{
    try
    {
        fs::path directory = testDir;
        if (directory.empty())
        {
            PWSTR path = nullptr;
            auto hr = SHGetKnownFolderPath(FOLDERID_Startup, KF_FLAG_DEFAULT, nullptr, &path);
            if (FAILED(hr))
                return State::Unavailable;
            directory = path;
            CoTaskMemFree(path);
        }
        auto file = directory / L"Outman.lnk";
        wchar_t module[32768]{};
        auto n = GetModuleFileNameW(nullptr, module, ARRAYSIZE(module));
        if (!n || n >= ARRAYSIZE(module))
            return State::Unavailable;
        auto link = winrt::create_instance<IShellLinkW>(CLSID_ShellLink, CLSCTX_INPROC_SERVER);
        auto persist = link.as<IPersistFile>();
        if (fs::exists(file))
        {
            wchar_t target[32768]{}, args[1024]{};
            if (FAILED(persist->Load(file.c_str(), STGM_READ)) ||
                link->GetPath(target, ARRAYSIZE(target), nullptr, SLGP_RAWPATH) != S_OK ||
                _wcsicmp(module, target) || FAILED(link->GetArguments(args, ARRAYSIZE(args))) || *args)
                return State::Conflict;
            if (enable && !*enable)
                return DeleteFileW(file.c_str()) ? State::Off : State::Unavailable;
            return State::On;
        }
        if (!enable.value_or(false))
            return State::Off;
        if (!testDir.empty())
            fs::create_directories(directory);
        winrt::check_hresult(link->SetPath(module));
        winrt::check_hresult(link->SetWorkingDirectory(fs::path(module).parent_path().c_str()));
        winrt::check_hresult(link->SetDescription(L"Outman"));
        // Install atomically, never replace a shortcut another program created.
        auto temp = directory / (L"Outman-" + randomHex() + L".tmp");
        winrt::check_hresult(persist->Save(temp.c_str(), TRUE));
        if (MoveFileW(temp.c_str(), file.c_str()))
            return State::On;
        DeleteFileW(temp.c_str());
    }
    catch (...) {}
    return State::Unavailable;
}
}
