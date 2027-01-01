#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace transcript
{
// Keep a bounded terminal tail without leaving an unmatched UTF-16 low surrogate.
inline bool appendLog(std::wstring &log, std::wstring_view chunk, size_t limit = 64000)
{
    log.append(chunk);
    if (log.size() <= limit)
        return false;
    auto cut = log.size() - limit;
    if (cut < log.size() && log[cut] >= 0xdc00 && log[cut] <= 0xdfff)
        ++cut;
    log.erase(0, cut);
    return true;
}
enum class Style
{
    Normal,
    Strong,
    Code
};
struct Span
{
    Style style;
    std::wstring text;
};
struct Paragraph
{
    int heading = 0;
    bool quote = false;
    std::vector<Span> spans;
};
// A small, inert subset of Markdown. HTML, URLs and unsupported syntax remain literal.
// Fall back to a single run for large messages to bound WinUI element creation.
inline std::vector<Paragraph> paragraphs(std::wstring_view text)
{
    std::vector<Paragraph> result;
    auto plain = [text] { return std::vector<Paragraph>{{0, false, {{Style::Normal, std::wstring(text)}}}}; };
    if (text.size() > 32000)
        return plain();
    size_t count = 0;
    while (!text.empty())
    {
        auto end = text.find(L'\n');
        auto line = text.substr(0, end);
        Paragraph p;
        size_t hashes = 0;
        while (hashes < line.size() && line[hashes] == L'#')
            ++hashes;
        if (hashes && hashes <= 6 && hashes < line.size() && line[hashes] == L' ')
        {
            p.heading = static_cast<int>(hashes);
            line.remove_prefix(hashes + 1);
        }
        else if (line.starts_with(L"> "))
        {
            p.quote = true;
            line.remove_prefix(2);
        }
        else if (line.starts_with(L"- ") || line.starts_with(L"* "))
        {
            p.spans.push_back({Style::Normal, L"•  "});
            line.remove_prefix(2);
        }
        size_t pos = 0;
        while (pos < line.size())
        {
            auto at = line.find_first_of(L"*`", pos);
            if (at == line.npos)
                break;
            bool tick = line[at] == L'`';
            auto token = tick ? std::wstring_view(L"`") : std::wstring_view(L"**");
            if (!line.substr(at).starts_with(token))
            {
                pos = at + 1;
                continue;
            }
            auto start = at + token.size(), close = line.find(token, start);
            if (close == line.npos || start == close)
            {
                pos = start;
                continue;
            }
            if (at)
                p.spans.push_back({Style::Normal, std::wstring(line.substr(0, at))});
            p.spans.push_back(
                {tick ? Style::Code : Style::Strong, std::wstring(line.substr(start, close - start))});
            line.remove_prefix(close + token.size());
            pos = 0;
        }
        if (!line.empty() || p.spans.empty())
            p.spans.push_back({Style::Normal, std::wstring(line)});
        count += p.spans.size();
        if (count > 384)
            return plain();
        result.push_back(std::move(p));
        text.remove_prefix(end == text.npos ? text.size() : end + 1);
    }
    return result;
}
struct Block
{
    bool code;
    std::wstring language, body;
    bool operator==(Block const &) const = default;
};
inline std::vector<Block> split(const std::wstring &text)
{
    std::vector<Block> blocks;
    bool code = false;
    std::wstring language, body;
    auto push = [&] {
        if (!body.empty())
        {
            if (!code)
                while (!body.empty() && (body.back() == L'\n' || body.back() == L'\r'))
                    body.pop_back();
            if (!body.empty())
                blocks.push_back({code, language, body});
        }
        body.clear();
    };
    for (size_t start = 0; start < text.size();)
    {
        auto end = text.find(L'\n', start);
        auto line = text.substr(start, end - start);
        if (!line.empty() && line.back() == L'\r')
            line.pop_back();
        auto indent = line.find_first_not_of(L' ');
        if (indent <= 3 && line.compare(indent, 3, L"```") == 0 &&
            (code ? line.find_first_not_of(L" \t", indent + 3) == std::wstring::npos
                  : line.find(L'`', indent + 3) == std::wstring::npos))
        {
            push();
            code = !code;
            language = code ? line.substr(indent + 3, 32) : L"";
        }
        else
        {
            body += line;
            if (end != std::wstring::npos)
                body += L"\n";
        }
        if (end == std::wstring::npos)
            break;
        start = end + 1;
    }
    push();
    return blocks;
}
} // namespace transcript
