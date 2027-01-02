#pragma once
#include "Transcript.h"
#include <algorithm>
#include <string_view>

namespace terminalText
{
// -1 inherits the theme, 0..255 are palette entries, higher values encode RGB.
struct Style
{
    int foreground = -1, background = -1;
    bool bold{}, inverse{};
    bool operator==(Style const &) const = default;
};
struct Range
{
    size_t start, end;
    Style style;
};
struct Edit
{
    size_t at{};
    int kind{};
    int mode{};
    int value{};
    int value2{};
};
struct Cell
{
    std::wstring value = L" ";
    Style style{};
    bool continuation{};
};
inline bool combining(wchar_t value)
{
    return (value >= 0x0300 && value <= 0x036f) || (value >= 0x1ab0 && value <= 0x1aff) ||
           (value >= 0x1dc0 && value <= 0x1dff) || (value >= 0x20d0 && value <= 0x20ff) ||
           (value >= 0xfe20 && value <= 0xfe2f) || (value >= 0xfe00 && value <= 0xfe0f);
}
inline int cellWidth(wchar_t first, wchar_t second = 0)
{
    unsigned codepoint = (unsigned)first;
    if (first >= 0xd800 && first <= 0xdbff && second >= 0xdc00 && second <= 0xdfff)
        codepoint = 0x10000 + ((unsigned)first - 0xd800) * 0x400 + ((unsigned)second - 0xdc00);
    if (combining(first)) return 0;
    return (codepoint >= 0x1100 &&
            (codepoint <= 0x115f || codepoint == 0x2329 || codepoint == 0x232a ||
             (codepoint >= 0x2e80 && codepoint <= 0xa4cf && codepoint != 0x303f) ||
             (codepoint >= 0xac00 && codepoint <= 0xd7a3) ||
             (codepoint >= 0xf900 && codepoint <= 0xfaff) ||
             (codepoint >= 0xfe10 && codepoint <= 0xfe19) ||
             (codepoint >= 0xfe30 && codepoint <= 0xfe6f) ||
             (codepoint >= 0xff00 && codepoint <= 0xff60) ||
             (codepoint >= 0xffe0 && codepoint <= 0xffe6) ||
             (codepoint >= 0x1f300 && codepoint <= 0x1faff) ||
             (codepoint >= 0x20000 && codepoint <= 0x3fffd))) ? 2 : 1;
}
struct Log
{
    std::wstring text;
    std::vector<Range> ranges;
    std::vector<Edit> edits;
    size_t cursor{}, lineStart{}, savedCursor{};
    int screenRows = 25, screenColumns = 80, screenRow{}, screenColumn{}, savedScreenRow{}, savedScreenColumn{};
    int scrollTop{}, scrollBottom{24}, savedScrollTop{}, savedScrollBottom{24};
    bool alternateScreen{};
    bool applicationCursor{};
    bool bracketedPaste{};
    std::vector<Cell> screen;
    std::vector<Cell> primaryScreen;
    std::wstring primaryText;
    std::vector<Range> primaryRanges;
    size_t primaryCursor{}, primaryLineStart{}, primarySavedCursor{};
    bool primaryClipped{};
    bool primaryApplicationCursor{};
    bool clipped = false;
    void mark(size_t start, size_t end, Style style)
    {
        if (start == end || style == Style{})
            return;
        if (!ranges.empty() && ranges.back().end == start && ranges.back().style == style)
            ranges.back().end = end;
        else
            ranges.push_back({start, end, style});
    }
    void append(Log const &chunk)
    {
        auto entersAlternate = std::any_of(chunk.edits.begin(), chunk.edits.end(),
                                           [](auto const &edit) { return edit.kind == 8 && edit.mode == 1; });
        if (alternateScreen || entersAlternate)
        {
            const int rows = (std::clamp)(screenRows, 2, 500);
            const int columns = (std::clamp)(screenColumns, 10, 1000);
            auto ensureGrid = [&] {
                if ((int)screen.size() != rows * columns)
                {
                    std::vector<Cell> next((size_t)rows * columns);
                    for (int y = 0; y < (std::min)(rows, screenRows); ++y)
                        for (int x = 0; x < (std::min)(columns, screenColumns); ++x)
                            if (!screen.empty()) next[(size_t)y * columns + x] = screen[(size_t)y * screenColumns + x];
                    screen = std::move(next);
                }
                screenRows = rows;
                screenColumns = columns;
                scrollTop = (std::clamp)(scrollTop, 0, rows - 1);
                scrollBottom = (std::clamp)(scrollBottom, scrollTop, rows - 1);
                screenRow = (std::clamp)(screenRow, 0, rows - 1);
                screenColumn = (std::clamp)(screenColumn, 0, columns - 1);
            };
            auto clearScreen = [&](int mode) {
                ensureGrid();
                auto position = (size_t)screenRow * columns + screenColumn;
                auto begin = mode == 1 || mode == 2 ? (size_t)0 : position;
                auto end = mode == 0 ? screen.size() : mode == 2 ? screen.size() : position + 1;
                for (auto i = begin; i < end; ++i) screen[i] = {};
            };
            auto scroll = [&](bool up, int count) {
                ensureGrid();
                const int height = scrollBottom - scrollTop + 1;
                count = (std::clamp)(count, 1, height);
                auto begin = screen.begin() + (size_t)scrollTop * columns;
                auto end = screen.begin() + (size_t)(scrollBottom + 1) * columns;
                if (up)
                {
                    std::move(begin + (size_t)count * columns, end, begin);
                    std::fill(end - (size_t)count * columns, end, Cell{});
                }
                else
                {
                    std::move_backward(begin, end - (size_t)count * columns, end);
                    std::fill(begin, begin + (size_t)count * columns, Cell{});
                }
            };
            auto moveRows = [&](bool insert, int count) {
                ensureGrid();
                if (screenRow < scrollTop || screenRow > scrollBottom) return;
                count = (std::clamp)(count, 1, scrollBottom - screenRow + 1);
                auto begin = screen.begin() + (size_t)screenRow * columns;
                auto end = screen.begin() + (size_t)(scrollBottom + 1) * columns;
                if (insert)
                {
                    std::move_backward(begin, end - (size_t)count * columns, end);
                    std::fill(begin, begin + (size_t)count * columns, Cell{});
                }
                else
                {
                    std::move(begin + (size_t)count * columns, end, begin);
                    std::fill(end - (size_t)count * columns, end, Cell{});
                }
            };
            auto moveCells = [&](int operation, int count) {
                ensureGrid();
                auto begin = screen.begin() + (size_t)screenRow * columns;
                auto end = begin + columns;
                count = (std::clamp)(count, 1, columns - screenColumn);
                auto cursorCell = begin + screenColumn;
                if (operation == '@')
                {
                    std::move_backward(cursorCell, end - count, end);
                    std::fill(cursorCell, cursorCell + count, Cell{});
                }
                else if (operation == 'P')
                {
                    std::move(cursorCell + count, end, cursorCell);
                    std::fill(end - count, end, Cell{});
                }
                else std::fill(cursorCell, cursorCell + count, Cell{});
            };
            auto lineFeed = [&] {
                screenColumn = 0;
                if (screenRow == scrollBottom && screenRow >= scrollTop) scroll(true, 1);
                else if (screenRow < rows - 1) ++screenRow;
            };
            auto render = [&] {
                text.clear();
                ranges.clear();
                auto count = (size_t)rows * columns;
                size_t outputPosition = 0;
                for (size_t i = 0; i < count; ++i)
                {
                    auto cell = screen[i];
                    if (!cell.continuation)
                    {
                        text += cell.value;
                        auto length = cell.value.size();
                        mark(outputPosition, outputPosition + length, cell.style);
                        outputPosition += length;
                    }
                    if ((i + 1) % columns == 0 && i + 1 < count) text.push_back(L'\n'), ++outputPosition;
                }
                cursor = (size_t)screenRow * (columns + 1) + screenColumn;
                lineStart = (size_t)screenRow * (columns + 1);
                if (ranges.size() > 512) ranges.erase(ranges.begin(), ranges.end() - 512);
            };
            auto applyEdit = [&](Edit const &edit) {
                if (edit.kind == 8 && edit.mode == 1 && !alternateScreen)
                {
                    primaryText = text;
                    primaryRanges = ranges;
                    primaryCursor = cursor;
                    primaryLineStart = lineStart;
                    primarySavedCursor = savedCursor;
                    primaryClipped = clipped;
                    primaryApplicationCursor = applicationCursor;
                    primaryScreen = std::move(screen);
                    screenRow = screenColumn = savedScreenRow = savedScreenColumn = 0;
                    scrollTop = 0;
                    scrollBottom = rows - 1;
                    screen.assign((size_t)rows * columns, Cell{});
                    alternateScreen = true;
                    return;
                }
                if (edit.kind == 8 && edit.mode == 0 && alternateScreen)
                {
                    alternateScreen = false;
                    screen = std::move(primaryScreen);
                    primaryScreen.clear();
                    screenRow = screenColumn = savedScreenRow = savedScreenColumn = 0;
                    scrollTop = 0;
                    scrollBottom = rows - 1;
                    text = std::move(primaryText);
                    ranges = std::move(primaryRanges);
                    cursor = primaryCursor;
                    lineStart = primaryLineStart;
                    savedCursor = primarySavedCursor;
                    clipped = primaryClipped;
                    applicationCursor = primaryApplicationCursor;
                    return;
                }
                if (!alternateScreen) return;
                ensureGrid();
                const int amount = (std::clamp)(edit.value, 1, (std::max)(rows, columns));
                if (edit.kind == 1)
                    screenColumn = 0;
                else if (edit.kind == 3 && screenColumn > 0)
                    --screenColumn;
                else if (edit.kind == 4)
                {
                    switch (edit.mode)
                    {
                    case 'A': screenRow = (std::max)(0, screenRow - amount); break;
                    case 'B': screenRow = (std::min)(rows - 1, screenRow + amount); break;
                    case 'C': screenColumn = (std::min)(columns - 1, screenColumn + amount); break;
                    case 'D': screenColumn = (std::max)(0, screenColumn - amount); break;
                    case 'G': screenColumn = (std::clamp)(edit.value - 1, 0, columns - 1); break;
                    case 'H': case 'f':
                        screenRow = (std::clamp)(edit.value - 1, 0, rows - 1);
                        screenColumn = (std::clamp)(edit.value2 - 1, 0, columns - 1);
                        break;
                    }
                }
                else if (edit.kind == 2)
                {
                    auto begin = (size_t)screenRow * columns;
                    if (edit.mode == 1 || edit.mode == 2)
                        std::fill(screen.begin() + begin, screen.begin() + begin + screenColumn + (edit.mode == 1), Cell{});
                    if (edit.mode == 0 || edit.mode == 2)
                        std::fill(screen.begin() + begin + screenColumn + (edit.mode == 0), screen.begin() + begin + columns, Cell{});
                }
                else if (edit.kind == 5) clearScreen(edit.mode);
                else if (edit.kind == 6) { savedScreenRow = screenRow; savedScreenColumn = screenColumn; }
                else if (edit.kind == 7) { screenRow = savedScreenRow; screenColumn = savedScreenColumn; }
                else if (edit.kind == 9) scroll(edit.mode == 'S', amount);
                else if (edit.kind == 10)
                {
                    int top = edit.value ? edit.value - 1 : 0;
                    int bottom = edit.value2 ? edit.value2 - 1 : rows - 1;
                    if (top < bottom && top < rows && bottom < rows)
                    {
                        scrollTop = top;
                        scrollBottom = bottom;
                        screenRow = top;
                        screenColumn = 0;
                    }
                }
                else if (edit.kind == 11) moveRows(edit.mode == 'L', amount);
                else if (edit.kind == 12) moveCells(edit.mode, amount);
                else if (edit.kind == 13) applicationCursor = edit.mode != 0;
                else if (edit.kind == 14) bracketedPaste = edit.mode != 0;
            };
            size_t position = 0;
            auto writeText = [&](size_t end) {
                end = (std::min)(end, chunk.text.size());
                while (position < end)
                {
                    wchar_t value = chunk.text[position];
                    auto style = Style{};
                    for (auto const &range : chunk.ranges)
                        if (position >= range.start && position < range.end) { style = range.style; break; }
                    ensureGrid();
                    if (combining(value))
                    {
                        int previousRow = screenRow, previousColumn = screenColumn - 1;
                        if (previousColumn < 0 && previousRow > 0) { --previousRow; previousColumn = columns - 1; }
                        if (previousColumn >= 0)
                        {
                            auto &candidate = screen[(size_t)previousRow * columns + previousColumn];
                            if (candidate.continuation && previousColumn > 0) --previousColumn;
                            auto &previous = screen[(size_t)previousRow * columns + previousColumn];
                            if (!previous.continuation) previous.value.push_back(value);
                        }
                        ++position;
                        continue;
                    }
                    if (value == L'\n')
                    {
                        lineFeed();
                    }
                    else
                    {
                        if (combining(value))
                        {
                            int previousRow = screenRow, previousColumn = screenColumn - 1;
                            if (previousColumn < 0 && previousRow > 0) { --previousRow; previousColumn = columns - 1; }
                            if (previousColumn >= 0)
                            {
                                auto &previous = screen[(size_t)previousRow * columns + previousColumn];
                                if (!previous.continuation) previous.value.push_back(value);
                            }
                            ++position;
                            continue;
                        }
                        wchar_t second = position + 1 < end ? chunk.text[position + 1] : 0;
                        auto width = cellWidth(value, second);
                        const bool surrogatePair = width == 2 && value >= 0xd800 && value <= 0xdbff &&
                                                   second >= 0xdc00 && second <= 0xdfff;
                        if (width == 2 && screenColumn == columns - 1)
                        {
                            lineFeed();
                        }
                        std::wstring grapheme(1, value);
                        if (surrogatePair)
                            grapheme.push_back(second);
                        screen[(size_t)screenRow * columns + screenColumn] = {std::move(grapheme), style, false};
                        if (width == 2) screen[(size_t)screenRow * columns + screenColumn + 1] = {L"", style, true};
                        screenColumn += width;
                        if (screenColumn >= columns)
                        {
                            lineFeed();
                        }
                        position += surrogatePair ? 2 : 1;
                        continue;
                    }
                    ++position;
                }
            };
            for (auto const &edit : chunk.edits)
            {
                writeText(edit.at);
                applyEdit(edit);
                if (edit.kind == 8 && edit.mode == 0 && !alternateScreen)
                {
                    Log rest;
                    rest.text = chunk.text.substr(position);
                    for (auto const &range : chunk.ranges)
                    {
                        if (range.end <= position) continue;
                        rest.mark((std::max)(position, range.start) - position, range.end - position, range.style);
                    }
                    for (auto later = &edit + 1; later != chunk.edits.data() + chunk.edits.size(); ++later)
                        rest.edits.push_back({later->at > position ? later->at - position : 0,
                                              later->kind, later->mode, later->value, later->value2});
                    if (!rest.text.empty() || !rest.edits.empty()) append(rest);
                    return;
                }
            }
            writeText(chunk.text.size());
            if (alternateScreen) render();
            return;
        }
        auto styleAt = [&](size_t position) {
            for (auto const &range : chunk.ranges)
                if (position >= range.start && position < range.end) return range.style;
            return Style{};
        };
        auto removeStyle = [&](size_t start, size_t end) {
            std::vector<Range> kept;
            kept.reserve(ranges.size() + 1);
            for (auto const &range : ranges)
            {
                if (range.end <= start || range.start >= end) kept.push_back(range);
                else
                {
                    if (range.start < start) kept.push_back({range.start, start, range.style});
                    if (range.end > end) kept.push_back({end, range.end, range.style});
                }
            }
            ranges = std::move(kept);
        };
        auto write = [&](wchar_t value, Style style) {
            const auto start = cursor;
            if (cursor < text.size() && text[cursor] == L'\n' && value != L'\n')
            {
                text.insert(cursor, 1, value);
                for (auto &range : ranges)
                {
                    if (range.start >= cursor) ++range.start;
                    if (range.end > cursor) ++range.end;
                }
            }
            else if (cursor < text.size())
            {
                // Preserve UTF-16 scalar boundaries when replacing a supplementary character.
                size_t width = 1;
                if (text[cursor] >= 0xd800 && text[cursor] <= 0xdbff && cursor + 1 < text.size() &&
                    text[cursor + 1] >= 0xdc00 && text[cursor + 1] <= 0xdfff) width = 2;
                text.replace(cursor, width, 1, value);
                removeStyle(start, start + width);
            }
            else text.push_back(value);
            ++cursor;
            mark(start, cursor, style);
            if (value == L'\n') lineStart = cursor;
        };
        auto eraseLine = [&](int mode) {
            auto end = text.find(L'\n', lineStart);
            if (end == std::wstring::npos) end = text.size();
            size_t begin = mode == 1 || mode == 2 ? lineStart : (std::min)(cursor, end);
            size_t finish = mode == 1 ? (std::min)(cursor, end) : end;
            if (finish > begin)
            {
                text.erase(begin, finish - begin);
                removeStyle(begin, finish);
                for (auto &range : ranges)
                {
                    if (range.start >= finish) range.start -= finish - begin;
                    if (range.end >= finish) range.end -= finish - begin;
                }
                if (cursor > finish) cursor -= finish - begin;
                else if (cursor >= begin) cursor = begin;
                if (lineStart > finish) lineStart -= finish - begin;
                else if (lineStart >= begin) lineStart = begin;
            }
            if (mode == 1 || mode == 2) cursor = lineStart;
        };
        auto eraseDisplay = [&](int mode) {
            size_t begin = mode == 1 || mode == 2 ? 0 : cursor;
            size_t finish = mode == 0 ? text.size() : cursor;
            finish = (std::min)(finish, text.size());
            if (finish <= begin) return;
            text.erase(begin, finish - begin);
            removeStyle(begin, finish);
            for (auto &range : ranges)
            {
                if (range.start >= finish) range.start -= finish - begin;
                if (range.end >= finish) range.end -= finish - begin;
            }
            if (cursor > finish) cursor -= finish - begin;
            else if (cursor >= begin) cursor = begin;
            if (lineStart > finish) lineStart -= finish - begin;
            else if (lineStart >= begin) lineStart = begin;
            if (mode == 2) cursor = lineStart = savedCursor = 0;
        };
        auto lineEndAt = [&](size_t start) {
            auto end = text.find(L'\n', start);
            return end == std::wstring::npos ? text.size() : end;
        };
        auto viewportStart = [&] {
            auto last = text.rfind(L'\n');
            size_t rowStart = last == std::wstring::npos ? 0 : last + 1;
            for (int row = 1; row < (std::max)(1, screenRows) && rowStart; ++row)
            {
                if (rowStart <= 1) return size_t{};
                auto previous = text.rfind(L'\n', rowStart - 2);
                rowStart = previous == std::wstring::npos ? 0 : previous + 1;
            }
            return rowStart;
        };
        auto rowStartAt = [&](size_t start, int row) {
            auto current = start;
            for (int i = 1; i < row; ++i)
            {
                auto end = text.find(L'\n', current);
                if (end == std::wstring::npos) return text.size();
                current = end + 1;
            }
            return current;
        };
        auto moveColumn = [&](size_t start, int column) {
            auto end = lineEndAt(start);
            auto target = start + (size_t)((std::max)(1, column) - 1);
            if (target > end)
            {
                auto padding = target - end;
                text.insert(end, padding, L' ');
                for (auto &range : ranges)
                {
                    if (range.start >= end) range.start += padding;
                    if (range.end > end) range.end += padding;
                }
            }
            lineStart = start;
            cursor = target;
        };
        if (!chunk.edits.empty() || cursor < text.size())
        {
            size_t position = 0;
            auto appendSegment = [&](size_t end) {
                end = (std::min)(end, chunk.text.size());
                while (position < end) write(chunk.text[position], styleAt(position)), ++position;
            };
            for (auto const &edit : chunk.edits)
            {
                appendSegment(edit.at);
                if (edit.kind == 1) cursor = lineStart;
                else if (edit.kind == 2) eraseLine(edit.mode);
                else if (edit.kind == 3 && cursor > lineStart) --cursor;
                else if (edit.kind == 4)
                {
                    auto end = lineEndAt(lineStart);
                    const auto distance = (size_t)(std::max)(1, edit.value);
                    if (edit.mode == 'C') cursor = (std::min)(end, cursor + distance);
                    else if (edit.mode == 'D') cursor = cursor > lineStart + distance ? cursor - distance : lineStart;
                    else if (edit.mode == 'G') moveColumn(lineStart, edit.value);
                    else if (edit.mode == 'A' || edit.mode == 'B')
                    {
                        auto top = viewportStart();
                        auto current = lineStart;
                        if (edit.mode == 'A')
                        {
                            for (size_t i = 0; i < distance && current > top; ++i)
                            {
                                auto previous = text.rfind(L'\n', current - 1);
                                if (previous == std::wstring::npos || previous <= top) current = top;
                                else
                                {
                                    auto earlier = text.rfind(L'\n', previous - 1);
                                    current = earlier == std::wstring::npos || earlier + 1 < top ? top : earlier + 1;
                                }
                            }
                        }
                        else
                        {
                            auto bottom = text.rfind(L'\n');
                            bottom = bottom == std::wstring::npos ? 0 : bottom + 1;
                            for (size_t i = 0; i < distance && current < bottom; ++i)
                            {
                                auto next = text.find(L'\n', current);
                                current = next == std::wstring::npos ? bottom : next + 1;
                            }
                        }
                        moveColumn(current, (int)(cursor - lineStart) + 1);
                    }
                    else if (edit.mode == 'H' || edit.mode == 'f')
                    {
                        auto top = viewportStart();
                        auto row = (std::clamp)(edit.value, 1, (std::max)(1, screenRows));
                        moveColumn(rowStartAt(top, row), edit.value2);
                    }
                }
                else if (edit.kind == 5) eraseDisplay(edit.mode);
                else if (edit.kind == 6) savedCursor = cursor;
                else if (edit.kind == 7) cursor = (std::min)(savedCursor, text.size());
            }
            appendSegment(chunk.text.size());
            if (cursor >= text.size())
            {
                auto last = text.rfind(L'\n');
                lineStart = last == std::wstring::npos ? 0 : last + 1;
                cursor = text.size();
            }
            if (text.size() > 64000)
            {
                auto removed = text.size() - 64000;
                auto cut = text.find(L'\n', removed);
                if (cut != std::wstring::npos && cut + 1 < text.size()) removed = cut + 1;
                text.erase(0, removed);
                std::erase_if(ranges, [=](Range const &r) { return r.end <= removed; });
                for (auto &range : ranges) { range.start -= removed; range.end -= removed; }
                cursor -= (std::min)(cursor, removed);
                lineStart -= (std::min)(lineStart, removed);
                clipped = true;
            }
            if (ranges.size() > 512) ranges.erase(ranges.begin(), ranges.end() - 512);
            return;
        }
        auto offset = text.size();
        for (auto const &r : chunk.ranges)
            mark(offset + r.start, offset + r.end, r.style);
        if (transcript::appendLog(text, chunk.text))
        {
            clipped = true;
            auto cut = offset + chunk.text.size() - text.size();
            std::erase_if(ranges, [=](Range const &r) { return r.end <= cut; });
            for (auto &r : ranges)
            {
                r.start = (std::max)(cut, r.start) - cut;
                r.end -= cut;
            }
            cursor -= (std::min)(cursor, cut);
            lineStart -= (std::min)(lineStart, cut);
        }
        cursor = text.size();
        auto last = text.rfind(L'\n');
        lineStart = last == std::wstring::npos ? 0 : last + 1;
        // Keep all readable text, even if a process changes color per character.
        if (ranges.size() > 512)
            ranges.erase(ranges.begin(), ranges.end() - 512);
    }
};
inline int rgb(int index, bool dark)
{
    constexpr int lightColors[] = {0x141414, 0xb11b29, 0x157238, 0x835900, 0x174ab0, 0x912899, 0x007079, 0x555b67,
                                   0x626774, 0xd02631, 0x098044, 0x936a00, 0x175ed1, 0xae33ad, 0x007e89, 0x777777};
    constexpr int darkColors[] = {0x838895, 0xff7171, 0x72cd88, 0xeac060, 0x81aaff, 0xde8de5, 0x66ced4, 0xd9dce2,
                                  0xb5bac5, 0xff9898, 0xa4ecad, 0xffdf82, 0xa8caff, 0xf5a9fb, 0x9fe8ed, 0xffffff};
    if (index < 16)
        return (dark ? darkColors : lightColors)[index];
    if (index >= 256)
        return index & 0xffffff;
    if (index >= 232)
        return (8 + (index - 232) * 10) * 0x010101;
    auto component = [](int x) { return x ? 55 + x * 40 : 0; };
    int n = index - 16;
    return component(n / 36) * 65536 + component(n / 6 % 6) * 256 + component(n % 6);
}
class Decoder
{
    enum class State
    {
        Text,
        Escape,
        Csi,
        String,
        StringEscape,
        Intermediate
    };
    State state = State::Text;
    Style current;
    std::string params, pending;
    bool pendingCarriageReturn{};
    bool pendingCarriageSequence{};
    void sgr()
    {
        std::vector<int> codes{0};
        for (char c : params)
        {
            if (c == ';')
                codes.push_back(0);
            else if (c >= '0' && c <= '9' && codes.back() <= 999)
                codes.back() = codes.back() * 10 + c - '0';
            else
                return;
        }
        for (size_t i = 0; i < codes.size(); ++i)
        {
            int n = codes[i];
            if (n == 0)
                current = {};
            else if (n == 1)
                current.bold = true;
            else if (n == 22)
                current.bold = false;
            else if (n == 7)
                current.inverse = true;
            else if (n == 27)
                current.inverse = false;
            else if (n == 39)
                current.foreground = -1;
            else if (n == 49)
                current.background = -1;
            else if (n >= 30 && n <= 37)
                current.foreground = n - 30;
            else if (n >= 40 && n <= 47)
                current.background = n - 40;
            else if (n >= 90 && n <= 97)
                current.foreground = n - 90 + 8;
            else if (n >= 100 && n <= 107)
                current.background = n - 100 + 8;
            else if ((n == 38 || n == 48) && i + 1 < codes.size())
            {
                int &color = n == 38 ? current.foreground : current.background;
                int mode = codes[++i];
                if (mode == 5 && i + 1 < codes.size() && codes[i + 1] <= 255)
                    color = codes[++i];
                else if (mode == 2 && i + 3 < codes.size() && codes[i + 1] <= 255 && codes[i + 2] <= 255 &&
                         codes[i + 3] <= 255)
                {
                    color = 0x1000000 + codes[i + 1] * 65536 + codes[i + 2] * 256 + codes[i + 3];
                    i += 3;
                }
                else
                    return;
            }
        }
    }
    void flush(Log &out, bool partial)
    {
        size_t count = pending.size();
        if (!count)
            return;
        if (partial)
        {
            auto start = count - 1;
            while (start && count - start < 4 && (pending[start] & 0xc0) == 0x80)
                --start;
            auto lead = (unsigned char)pending[start];
            size_t need = lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : lead >= 0xc0 ? 2 : 1;
            if (count - start < need)
                count = start;
        }
        if (!count)
            return;
        auto offset = out.text.size();
        out.text.resize(offset + count);
        auto used = MultiByteToWideChar(CP_UTF8, 0, pending.data(), (int)count, out.text.data() + offset, (int)count);
        out.text.resize(offset + used);
        out.mark(offset, out.text.size(), current);
        pending.erase(0, count);
    }

  public:
    Log read(std::string_view bytes)
    {
        Log out;
        for (unsigned char c : bytes)
        {
            if (pendingCarriageReturn)
            {
                pendingCarriageReturn = false;
                if (c == '\n')
                {
                    pending += '\n';
                    continue;
                }
                if (c == 27)
                {
                    pendingCarriageSequence = true;
                    state = State::Escape;
                    continue;
                }
                else pending += '\n';
            }
            switch (state)
            {
            case State::Text:
                if (c == 27)
                {
                    flush(out, false);
                    state = State::Escape;
                }
                else if (c == '\r')
                {
                    pendingCarriageReturn = true;
                }
                else if (c == '\n')
                {
                    pending += '\n';
                }
                else if ((c >= 32 && c != 127) || c == '\t')
                {
                    pending += (char)c;
                }
                else if (c == 0x08)
                {
                    flush(out, false);
                    out.edits.push_back({out.text.size(), 3, 0});
                }
                break;
            case State::Escape:
                if (c == '[')
                {
                    params.clear();
                    state = State::Csi;
                }
                else
                {
                    if (pendingCarriageSequence)
                    {
                        pending += '\n';
                        pendingCarriageSequence = false;
                    }
                    if (c == ']' || c == 'P' || c == 'X' || c == '^' || c == '_')
                        state = State::String;
                    else if (c >= 32 && c < 48)
                        state = State::Intermediate;
                    else if (c != 27)
                        state = State::Text;
                }
                break;
            case State::Intermediate:
                if (c >= 48)
                    state = State::Text;
                break;
            case State::Csi:
                if (c == 27)
                    state = State::Escape;
                else if (c >= '@' && c <= '~')
                {
                    if (pendingCarriageSequence)
                    {
                        pendingCarriageSequence = false;
                        if (c == 'K')
                        {
                            flush(out, false);
                            out.edits.push_back({out.text.size(), 1, 0});
                        }
                        else pending += '\n';
                    }
                    if (c == 'm' && params.size() <= 128)
                        sgr();
                    else if (c == 'K' && params.size() <= 8)
                    {
                        int mode = params.empty() ? 0 : params[0] - '0';
                        bool valid = params.empty() || (params.size() == 1 && params[0] >= '0' && params[0] <= '2');
                        if (valid && mode >= 0 && mode <= 2)
                        {
                            flush(out, false);
                            out.edits.push_back({out.text.size(), 2, mode});
                        }
                    }
                    else if ((c == 'A' || c == 'B' || c == 'C' || c == 'D' || c == 'G' || c == 'H' || c == 'f') &&
                             params.size() <= 24)
                    {
                        int value = params.empty() ? 1 : 0;
                        int value2 = 1;
                        bool valid = true;
                        auto separator = params.find(';');
                        auto parseNumber = [&](std::string_view digits, int fallback) {
                            if (digits.empty()) return fallback;
                            int result = 0;
                            for (char digit : digits)
                            {
                                if (digit < '0' || digit > '9' || result > 100000) { valid = false; return 0; }
                                result = result * 10 + digit - '0';
                            }
                            return result ? result : fallback;
                        };
                        if (separator == std::string::npos)
                            value = parseNumber(params, 1);
                        else
                        {
                            if (c != 'H' && c != 'f') valid = false;
                            value = parseNumber(std::string_view(params).substr(0, separator), 1);
                            value2 = parseNumber(std::string_view(params).substr(separator + 1), 1);
                        }
                        if (valid)
                        {
                            flush(out, false);
                            out.edits.push_back({out.text.size(), 4, c, value, value2});
                        }
                    }
                    else if (c == 'J' && params.size() <= 1 && (params.empty() || (params[0] >= '0' && params[0] <= '2')))
                    {
                        flush(out, false);
                        out.edits.push_back({out.text.size(), 5, params.empty() ? 0 : params[0] - '0'});
                    }
                    else if (c == 'r' && params.size() <= 8)
                    {
                        int top = 1, bottom = 0;
                        bool valid = true;
                        auto split = params.find(';');
                        auto number = [&](std::string_view value, int fallback) {
                            if (value.empty()) return fallback;
                            int result = 0;
                            for (char digit : value)
                            {
                                if (digit < '0' || digit > '9' || result > 100000) { valid = false; return 0; }
                                result = result * 10 + digit - '0';
                            }
                            return result ? result : fallback;
                        };
                        if (split == std::string::npos) valid = params.empty();
                        else
                        {
                            top = number(std::string_view(params).substr(0, split), 1);
                            bottom = number(std::string_view(params).substr(split + 1), 0);
                        }
                        if (valid)
                        {
                            flush(out, false);
                            out.edits.push_back({out.text.size(), 10, 0, top, bottom});
                        }
                    }
                    else if ((c == 'L' || c == 'M' || c == '@' || c == 'P' || c == 'X') && params.size() <= 8)
                    {
                        int count = params.empty() ? 1 : 0;
                        bool valid = true;
                        if (!params.empty())
                            for (char digit : params)
                            {
                                if (digit < '0' || digit > '9' || count > 100000) { valid = false; break; }
                                count = count * 10 + digit - '0';
                            }
                        if (valid)
                        {
                            flush(out, false);
                            out.edits.push_back({out.text.size(), c == 'L' || c == 'M' ? 11 : 12,
                                                 c, (std::max)(1, count)});
                        }
                    }
                    else if (c == 's')
                    {
                        flush(out, false);
                        out.edits.push_back({out.text.size(), 6, 0});
                    }
                    else if (c == 'u')
                    {
                        flush(out, false);
                        out.edits.push_back({out.text.size(), 7, 0});
                    }
                    else if ((c == 'S' || c == 'T') && params.size() <= 8)
                    {
                        int count = params.empty() ? 1 : params[0] - '0';
                        bool valid = params.empty() || (params.find_first_not_of("0123456789") == std::string::npos);
                        if (!params.empty() && valid)
                        {
                            count = 0;
                            for (char digit : params)
                            {
                                if (count > 100000) { valid = false; break; }
                                count = count * 10 + digit - '0';
                            }
                        }
                        if (valid)
                        {
                            flush(out, false);
                            out.edits.push_back({out.text.size(), 9, c, (std::max)(1, count)});
                        }
                    }
                    else if ((c == 'h' || c == 'l') && params == "?1049")
                    {
                        flush(out, false);
                        out.edits.push_back({out.text.size(), 8, c == 'h' ? 1 : 0});
                    }
                    else if ((c == 'h' || c == 'l') && params == "?1")
                    {
                        flush(out, false);
                        out.edits.push_back({out.text.size(), 13, c == 'h' ? 1 : 0});
                    }
                    else if ((c == 'h' || c == 'l') && params == "?2004")
                    {
                        flush(out, false);
                        out.edits.push_back({out.text.size(), 14, c == 'h' ? 1 : 0});
                    }
                    state = State::Text;
                }
                else if (params.size() <= 128)
                    params += (char)c;
                break;
            case State::String:
                if (c == 7)
                    state = State::Text;
                else if (c == 27)
                    state = State::StringEscape;
                break;
            case State::StringEscape:
                if (c == '\\' || c == 7)
                    state = State::Text;
                else if (c != 27)
                    state = State::String;
                break;
            }
        }
        flush(out, true);
        return out;
    }
};
inline bool validInput(std::wstring_view input)
{
    for (auto c : input)
        if ((c < 32 && c != '\r' && c != '\n') || (c >= 127 && c <= 159) || c == 0x2028 || c == 0x2029)
            return false;
    return true;
}
inline std::wstring lines(std::wstring_view input)
{
    std::wstring result;
    wchar_t prev = 0;
    for (auto c : input)
    {
        if (c != '\n' || prev != '\r')
            result += c == '\n' ? '\r' : c;
        prev = c;
    }
    return result;
}
} // namespace terminalText
