#pragma once
#include <winrt/Windows.Data.Json.h>
#include <string_view>
#include <chrono>
#include <array>
#include <bitset>
#include <sstream>
#include <ctime>
#include <algorithm>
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

inline std::wstring localMinute(std::time_t epoch)
{
    std::tm stamp{};
    wchar_t text[17]{};
    if (localtime_s(&stamp,&epoch) || !std::wcsftime(text,17,L"%Y-%m-%d %H:%M",&stamp)) return {};
    return text;
}
// Search dates first so a rare Cron rule never scans years minute by minute.
template<class Plan> std::wstring nextMinute(Plan const &p, std::time_t now)
{
    if (!p.enabled || p.projectId.empty() || p.agent.empty()) return {};
    if (p.scheduleType == 1)
    {
        if (p.intervalMinutes < 1 || !p.anchor) return {};
        auto anchor = p.anchor/60;
        auto begin = std::max<long long>(now/60, p.lastRunEpoch/60+1);
        auto steps = std::max(1LL, (begin-anchor+p.intervalMinutes-1)/p.intervalMinutes);
        return localMinute((anchor+steps*p.intervalMinutes)*60);
    }
    using namespace std::chrono;
    std::tm local{};
    if (localtime_s(&local,&now)) return {};
    auto first = sys_days{year{local.tm_year+1900}/(local.tm_mon+1)/local.tm_mday};
    auto wall = localMinute(now);
    if (p.scheduleType == 0)
    {
        auto at = p.date + L" " + p.time;
        return at >= wall && p.date != p.lastRunDay && p.date+L"T"+p.time > p.lastMinute ? at : L"";
    }
    Cron cron;
    if (p.scheduleType == 4 && !cron.parse(p.cron)) return {};
    // Leap days can be eight years apart across a non-leap century.
    for (int i=0; i<=(p.scheduleType==4?366*8:7); ++i)
    {
        auto date = first + days{i};
        auto dow = weekday{date}.c_encoding();
        auto ymd = year_month_day{date};
        if (p.scheduleType == 3 && !(p.weekMask & (1u << ((dow+6)%7)))) continue;
        if (p.scheduleType == 4 && !cron.date(unsigned(ymd.day()),unsigned(ymd.month()),dow)) continue;
        auto day = dateString(ymd);
        if (p.scheduleType != 4)
        {
            if (day != p.lastRunDay && day+L"T"+p.time > p.lastMinute && day+L" "+p.time >= wall)
                return day+L" "+p.time;
            continue;
        }
        for (int h=i?0:local.tm_hour; h<24; ++h)
        {
            if (!cron.fields[1][h]) continue;
            for (int m=!i && h==local.tm_hour?local.tm_min:0; m<60; ++m)
            {
                if (!cron.fields[0][m]) continue;
                wchar_t clock[6]{};
                swprintf_s(clock,L"%02d:%02d",h,m);
                if (day+L"T"+clock > p.lastMinute) return day+L" "+clock;
            }
        }
    }
    return {};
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
