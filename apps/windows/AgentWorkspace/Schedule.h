#pragma once

namespace schedule
{
// Local draft preview only. Day 0 is Monday. Repeat follows the Frequency combo.
constexpr bool includes(int repeat, int day)
{
    if (day < 0 || day > 6)
        return false;
    return repeat == 0 || (repeat == 1 && day < 5) || (repeat == 2 && day == 0) ||
           (repeat == 3 && day == 4);
}
} // namespace schedule
