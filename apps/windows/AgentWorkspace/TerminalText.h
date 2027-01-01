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
    bool operator==(Style const &) const = default;
};
struct Range
{
    size_t start, end;
    Style style;
};
struct Log
{
    std::wstring text;
    std::vector<Range> ranges;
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
        }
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
    bool previousCarriageReturn{};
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
            switch (state)
            {
            case State::Text:
                if (c == 27)
                {
                    flush(out, false);
                    previousCarriageReturn = false;
                    state = State::Escape;
                }
                else if (c == '\r')
                {
                    pending += '\n';
                    previousCarriageReturn = true;
                }
                else if (c == '\n')
                {
                    if (!previousCarriageReturn) pending += '\n';
                    previousCarriageReturn = false;
                }
                else if ((c >= 32 && c != 127) || c == '\t')
                {
                    pending += (char)c;
                    previousCarriageReturn = false;
                }
                else if (c != 0x08)
                    previousCarriageReturn = false;
                break;
            case State::Escape:
                if (c == '[')
                {
                    params.clear();
                    state = State::Csi;
                }
                else if (c == ']' || c == 'P' || c == 'X' || c == '^' || c == '_')
                    state = State::String;
                else if (c >= 32 && c < 48)
                    state = State::Intermediate;
                else if (c != 27)
                    state = State::Text;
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
                    if (c == 'm' && params.size() <= 128)
                        sgr();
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
