#pragma once
#include <windows.h>
#include <winhttp.h>
#include <string>
#include <sstream>

namespace serviceProxy
{
struct Settings
{
    std::wstring https, bypass;
};

// Windows assigns proxies by destination scheme. "https=host:port" uses HTTP CONNECT.
inline Settings parse(std::wstring servers, std::wstring exceptions)
{
    for (auto &ch : servers)
        if (ch == L';')
            ch = L' ';
    std::wistringstream entries(servers);
    std::wstring endpoint, item;
    while (entries >> item)
    {
        if (!_wcsnicmp(item.c_str(), L"https=", 6))
        {
            endpoint = item.substr(6);
            break;
        }
        if (endpoint.empty() && item.find(L'=') == std::wstring::npos)
            endpoint = item;
    }
    if (endpoint.empty())
        return {};
    if (endpoint.find(L"://") == std::wstring::npos)
        endpoint.insert(0, L"http://");
    if (endpoint.back() == L'/')
        endpoint.pop_back();
    auto start = endpoint.find(L"://") + 3;
    auto authority = endpoint.substr(start);
    auto port = authority.find_last_of(L':');
    if (port != std::wstring::npos && !authority.ends_with(L"]"))
    {
        auto digits = authority.substr(port + 1);
        if (digits.empty() || digits.size() > 5 || digits.find_first_not_of(L"0123456789") != std::wstring::npos ||
            std::stoul(digits) > 65535)
            return {};
    }
    if (endpoint.find_first_of(L"/\\@?#%", start) != std::wstring::npos)
        return {};
    URL_COMPONENTS url{sizeof(URL_COMPONENTS)};
    url.dwHostNameLength = DWORD(-1);
    if (!WinHttpCrackUrl(endpoint.c_str(), 0, 0, &url) || !url.dwHostNameLength || !url.nPort ||
        (url.nScheme != INTERNET_SCHEME_HTTP && url.nScheme != INTERNET_SCHEME_HTTPS))
        return {};

    Settings result{endpoint, L"localhost,127.0.0.1,::1,[::1]"};
    for (auto &ch : exceptions)
        if (ch == L';' || ch == L',')
            ch = L' ';
    std::wistringstream bypass(exceptions);
    while (bypass >> item)
    {
        // NO_PROXY has no equivalent for Windows <local> or wildcard IP ranges.
        if (item == L"*")
            return {};
        if (item.find_first_of(L"<>/@?#\\") != std::wstring::npos ||
            (item.find(L'*') != std::wstring::npos && !item.starts_with(L"*.")))
            continue;
        result.bypass += L"," + item;
    }
    return result;
}

inline Settings current()
{
    WINHTTP_CURRENT_USER_IE_PROXY_CONFIG config{};
    if (!WinHttpGetIEProxyConfigForCurrentUser(&config))
        return {};
    auto result = parse(config.lpszProxy ? config.lpszProxy : L"",
                        config.lpszProxyBypass ? config.lpszProxyBypass : L"");
    GlobalFree(config.lpszProxy);
    GlobalFree(config.lpszProxyBypass);
    GlobalFree(config.lpszAutoConfigUrl);
    return result;
}
}
