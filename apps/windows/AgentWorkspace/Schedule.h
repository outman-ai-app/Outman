#pragma once
#include <winrt/Windows.Data.Json.h>
#include <string_view>
#include <chrono>
#include <array>
#include <bitset>
#include <sstream>
#include <ctime>
#include <vector>

namespace schedule
{
using winrt::hstring;
using winrt::Windows::Data::Json::JsonObject;
using winrt::Windows::Data::Json::JsonValue;
// Day 0 is Monday. Repeat follows the Frequency combo.
constexpr bool includes(int repeat, int day)
{
    if (day < 0 || day > 6)
        return false;
    return repeat == 0 || (repeat == 1 && day < 5) || (repeat == 2 && day == 0) ||
           (repeat == 3 && day == 4);
}

// The UI polls periodically, so a schedule is due for the whole matching minute.
// The persisted day stamp makes this idempotent across repeated polls and restarts.
constexpr bool due(bool enabled, int repeat, int weekday, bool matchingMinute, bool alreadyRunToday)
{
    return enabled && includes(repeat, weekday) && matchingMinute && !alreadyRunToday;
}

// Parse the entire expression before matching. A valid prefix cannot hide a bad list entry.
struct Cron
{
    std::array<std::bitset<60>,5> fields{};
    bool either{};
    bool parse(std::wstring_view expression)
    {
        if (expression.size() > 100) return false;
        constexpr int low[]{0,0,1,1,0}, high[]{59,23,31,12,7};
        std::wistringstream stream{std::wstring(expression)};
        std::wstring token;
        either = true;
        for (int i = 0; i < 5; ++i)
        {
            if (!(stream >> token)) return false;
            if ((i == 2 || i == 4) && token.starts_with(L'*')) either = false;
            auto &bits = fields[i];
            bits.reset();
            size_t pos = 0;
            auto take = [&](wchar_t c) {
                if (pos == token.size() || token[pos] != c) return false;
                ++pos;
                return true;
            };
            auto number = [&]() {
                auto start = pos;
                int n = 0;
                while (pos < token.size() && token[pos] >= L'0' && token[pos] <= L'9')
                {
                    n = n * 10 + token[pos++] - L'0';
                    if (n > 60) return -1;
                }
                return pos == start ? -1 : n;
            };
            do
            {
                int first = low[i], last = high[i];
                if (!take(L'*'))
                {
                    first = number();
                    if (take(L'-')) last = number();
                    else if (token[pos] != L'/') last = first;
                }
                int step = take(L'/') ? number() : 1;
                if (first < low[i] || last < first || last > high[i] || step < 1 || step > high[i]-low[i]+1)
                    return false;
                for (int n = first; n <= last; n += step) bits.set(n);
            } while (take(L','));
            if (pos != token.size()) return false;
        }
        return !(stream >> token);
    }
    bool date(int day, int month, int sundayBased) const
    {
        bool dom = fields[2][day], dow = fields[4][sundayBased] || (!sundayBased && fields[4][7]);
        return fields[3][month] && (either ? dom || dow : dom && dow);
    }
};
inline bool validCron(std::wstring_view expression)
{
    Cron c;
    if (!c.parse(expression)) return false;
    if (c.either) return true;
    constexpr int lengths[]{0,31,29,31,30,31,30,31,31,30,31,30,31};
    for (int m=1; m<=12; ++m)
        if (c.fields[3][m])
            for (int d=1; d<=lengths[m]; ++d)
                if (c.fields[2][d]) return true;
    return false;
}
inline bool cronMatches(std::wstring_view expression, int minute, int hour, int day, int month, int weekday)
{
    Cron c;
    return c.parse(expression) && c.date(day,month,weekday) && c.fields[0][minute] && c.fields[1][hour];
}
inline std::wstring dateString(std::chrono::year_month_day date)
{
    wchar_t value[11]{};
    swprintf_s(value,L"%04d-%02u-%02u",int(date.year()),unsigned(date.month()),unsigned(date.day()));
    return value;
}
constexpr unsigned legacyMask(int repeat)
{
    return repeat == 1 ? 31 : repeat == 2 ? 1 : repeat == 3 ? 16 : 127;
}
// Interval starts at the minute of enabling. Skip missed slots without shifting the anchor.
constexpr bool intervalDue(long long now, long long anchor, int minutes, long long last)
{
    return minutes > 0 && anchor > 0 && now/60 > anchor/60 &&
           (now/60 - anchor/60) % minutes == 0 && now/60 > last/60;
}

inline JsonObject taskRequest(double projectVersion, std::wstring_view goal, std::wstring_view agent,
                              std::wstring_view provider, std::wstring_view model, double providerVersion)
{
    JsonObject request;
    request.SetNamedValue(L"version", JsonValue::CreateNumberValue(projectVersion));
    request.SetNamedValue(L"preservePrompt", JsonValue::CreateBooleanValue(true));
    request.SetNamedValue(L"goal", JsonValue::CreateStringValue(hstring(goal)));
    request.SetNamedValue(L"agent", JsonValue::CreateStringValue(hstring(agent)));
    if (!provider.empty())
    {
        request.SetNamedValue(L"provider", JsonValue::CreateStringValue(hstring(provider)));
        request.SetNamedValue(L"model", JsonValue::CreateStringValue(hstring(model)));
        request.SetNamedValue(L"providerVersion", JsonValue::CreateNumberValue(providerVersion));
    }
    return request;
}

inline JsonObject runRequest(double taskVersion, bool codex, std::wstring_view permissionMode = L"read-only")
{
    JsonObject request;
    request.SetNamedValue(L"version", JsonValue::CreateNumberValue(taskVersion));
    if (codex)
    {
        JsonObject options;
        options.SetNamedValue(L"permissionMode", JsonValue::CreateStringValue(hstring(permissionMode)));
        options.SetNamedValue(L"collaborationMode", JsonValue::CreateStringValue(L"default"));
        options.SetNamedValue(L"fastMode", JsonValue::CreateBooleanValue(false));
        request.SetNamedValue(L"options", options);
    }
    return request;
}
} // namespace schedule
