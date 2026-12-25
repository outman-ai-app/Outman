#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>
#include <set>
#include <string>
#include <vector>

// View model over the server's normalized ledger. Calendar days, not elapsed 24-hour windows.
namespace usageView
{
using Count = long long;
using Units = std::array<Count, 4>; // read, input, output, write
struct Row
{
    int day, hour, minute;
    std::wstring group;
    Units units;
    bool known;
    Count cost; // -1 for unavailable
    bool estimated;
    int count = 1, priced = -1;
    Count tokens() const
    {
        return std::accumulate(units.begin(), units.end(), 0LL);
    }
};
struct Summary
{
    Count tokens = 0, cost = 0;
    int priced = 0, missing = 0, rows = 0;
    bool estimated = false;
    void add(Row const &r)
    {
        rows += r.count;
        if (!r.known)
            missing += r.count;
        tokens += r.tokens();
        if (r.cost >= 0)
        {
            priced += r.priced < 0 ? 1 : r.priced;
            cost += r.cost;
            estimated |= r.estimated;
        }
    }
};
struct Dashboard
{
    int today, start, end, minutes;
    bool all;
    Summary total, prior, recent, currentDay;
    Units split{};
    std::array<Count, 365> activity{};
    std::array<Count, 24> hours{}, history{};
    std::map<std::wstring, Summary> groups;
    std::map<int, Count> series;
    std::set<int> active;
    std::array<Summary, 7> trend;
    Dashboard(int now, int first, int last, int elapsed, bool everything = false)
        : today(now), start(first), end(last), minutes(elapsed), all(everything)
    {
    }
    bool hourly() const
    {
        return !all && start == end;
    }
    int days() const
    {
        return end - start + 1;
    }
    bool add(Row const &r)
    {
        if (r.day > today)
            return false;
        const int age = today - r.day;
        if (!age)
            currentDay.add(r);
        if (age < 365)
            activity[364 - age] += r.tokens();
        if (age < 30)
        {
            recent.add(r);
            hours[r.hour] += r.tokens();
        }
        if (hourly() && r.day < start && r.day >= start - 30)
            history[r.hour] += r.tokens();
        addTrend(r);
        if (all)
            start = std::min(start, r.day);
        if (!all && r.day >= start - days() && r.day < start &&
            (end != today || r.day != start - 1 || 60 * r.hour + r.minute <= minutes))
            prior.add(r);
        if (r.day < start || r.day > end)
            return false;
        total.add(r);
        int key = hourly() ? r.hour : r.day;
        if (r.known)
        {
            series[key] += r.tokens();
            if (r.tokens())
                active.insert(key);
            groups[r.group].add(r);
            for (int i = 0; i < 4; ++i)
                split[i] += r.units[i];
        }
        // Seven small bars show the last seven local days ending on the chosen date.
        return true;
    }
    void addTrend(Row const &r)
    {
        int age = end - r.day;
        if (age >= 0 && age < 7)
            trend[6 - age].add(r);
    }
    std::vector<Count> bins() const
    {
        int count = hourly() ? 24 : std::min(30, days());
        std::vector<Count> values(count);
        for (auto const &[k, v] : series)
            values[hourly() ? k : (k - start) * count / days()] += v;
        return values;
    }
};
struct Activity
{
    int days = 0, streak = 0, longest = 0, weekday = 0;
    Count total = 0, peak = 0;
    std::array<Count, 7> weekdays{};
    explicit Activity(std::array<Count, 365> const &values, int firstWeekday)
    {
        for (int i = 0; i < 365; ++i)
        {
            auto n = values[i];
            total += n;
            weekdays[(i + firstWeekday) % 7] += n;
            streak = n ? streak + 1 : 0;
            if (n)
                ++days;
            longest = std::max(longest, streak);
            peak = std::max(peak, n);
        }
        weekday = (int)(std::max_element(weekdays.begin(), weekdays.end()) - weekdays.begin());
    }
};
inline std::wstring compact(Count n, bool en)
{
    if (n < (en ? 1000 : 10000))
        return std::to_wstring(n);
    auto unit = en ? (n >= 1000000000 ? 1000000000
                      : n >= 1000000  ? 1000000
                                      : 1000)
                   : (n >= 100000000 ? 100000000 : 10000);
    auto label = en ? (unit == 1000 ? L"K" : unit == 1000000 ? L"M" : L"B") : (unit == 10000 ? L"万" : L"亿");
    auto tenths = std::llround(double(n) * 10 / unit);
    return std::to_wstring(tenths / 10) + (tenths % 10 ? L"." + std::to_wstring(tenths % 10) : L"") + label;
}
} // namespace usageView
