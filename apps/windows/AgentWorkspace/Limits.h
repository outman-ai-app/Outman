#pragma once
#include <string>
#include <string_view>

namespace limits
{
// UI input uses the same integer microdollars as the service. Never round when converting for display.
inline std::wstring usd(long long micros)
{
    return L"USD " + std::to_wstring(micros / 1000000) + L"." +
           std::to_wstring(1000000 + micros % 1000000).substr(1);
}
inline long long amount(std::wstring_view s)
{
    if (s.empty() || s.size() > 14 || s.find_first_not_of(L"0123456789") != s.npos)
        return -1;
    long long n = 0;
    for (auto digit : s)
        n = n * 10 + digit - L'0';
    return n;
}
inline bool ratesReady(std::wstring_view value)
{
    for (int i = 0; i < 4; ++i)
    {
        auto pos = value.find(L',');
        if ((pos == value.npos) != (i == 3) || amount(value.substr(0, pos)) < 0)
            return false;
        if (pos == value.npos)
            return true;
        value.remove_prefix(pos + 1);
    }
    return false;
}
} // namespace limits
