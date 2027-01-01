#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>

namespace changes
{
// Reports contain "? path" for untracked files and Git --name-status for tracked files.
inline std::wstring reportPath(std::wstring_view entry)
{
    if (entry.starts_with(L"? "))
        return std::wstring(entry.substr(2));
    auto split = entry.rfind(L'\t');
    if (split != entry.npos && split + 1 < entry.size())
        return std::wstring(entry.substr(split + 1));
    return std::wstring(entry);
}
struct Line
{
    wchar_t sign;
    std::uint64_t number;
    std::wstring text;
    std::uint64_t oldNumber = 0;
};
enum class Kind { Modified, Added, Deleted, Renamed, Untracked };
struct File
{
    std::wstring name;
    int added = 0, removed = 0;
    std::vector<Line> lines;
    Kind kind = Kind::Modified;
    bool binary = false;
    std::wstring previousName;
};
// Parse the service's unified hunks and its separate "+++ path\n+ text" untracked sections.
// Interpret markers only at boundaries. A source line may itself begin with ++ or --.
inline std::vector<File> parse(std::wstring_view input)
{
    std::vector<File> files;
    bool hunk = false, untracked = false, binary = false, afterOldPath = false;
    std::uint64_t old = 0, next = 0;
    auto number = [](std::wstring_view s) {
        std::uint64_t result = 0;
        for (auto digit : s)
        {
            if (digit < L'0' || digit > L'9' || result > 1000000000)
                break;
            result = result * 10 + digit - L'0';
        }
        return result;
    };
    auto path = [](std::wstring_view s) {
        if (s.ends_with(L"\t"))
            s.remove_suffix(1);
        if (s.starts_with(L"a/") || s.starts_with(L"b/"))
            s.remove_prefix(2);
        return std::wstring(s);
    };
    while (!input.empty())
    {
        auto end = input.find(L'\n');
        auto line = input.substr(0, end);
        input.remove_prefix(end == input.npos ? input.size() : end + 1);
        if (untracked && line.ends_with(L"\r+ "))
            line.remove_suffix(2);
        if (line.ends_with(L"\r"))
            line.remove_suffix(1);
        if (line.empty())
        {
            hunk = untracked = binary = afterOldPath = false;
            continue;
        }
        if (line.starts_with(L"diff --git "))
        {
            auto split = line.rfind(L" b/");
            files.push_back({std::wstring(line.substr(split == line.npos ? 11 : split + 3))});
            hunk = untracked = binary = afterOldPath = false;
            continue;
        }
        if (!hunk && line.starts_with(L"+++ "))
        {
            auto name = line.substr(4);
            if (!afterOldPath)
            {
                files.push_back({std::wstring(name)});
                files.back().kind = Kind::Untracked;
                binary = false;
                untracked = true;
                next = 1;
            }
            else if (name != L"/dev/null")
                files.back().name = path(name);
            else
                files.back().kind = Kind::Deleted;
            afterOldPath = false;
            continue;
        }
        if (files.empty())
            continue;
        auto &file = files.back();
        afterOldPath = !untracked && !hunk && line.starts_with(L"--- ");
        if (afterOldPath && line.substr(4) != L"/dev/null")
            file.name = path(line.substr(4));
        if ((afterOldPath && line.substr(4) == L"/dev/null") || line.starts_with(L"new file mode "))
            file.kind = Kind::Added;
        if (line.starts_with(L"deleted file mode ")) file.kind = Kind::Deleted;
        if (line.starts_with(L"rename from ")) file.previousName = line.substr(12);
        if (line.starts_with(L"rename to "))
        {
            file.kind = Kind::Renamed;
            file.name = line.substr(10);
        }
        if (line == L"GIT binary patch" || line.starts_with(L"Binary files ") || line == L"[binary]")
        {
            binary = true;
            file.binary = true;
            file.lines.push_back({L'@', 0, L"[binary]"});
        }
        if (binary)
            continue;
        if (!untracked && line.starts_with(L"@@ -"))
        {
            auto plus = line.find(L" +");
            if (plus != line.npos)
            {
                old = number(line.substr(4));
                next = number(line.substr(plus + 2));
                hunk = true;
                file.lines.push_back({L'@', 0, std::wstring(line)});
            }
        }
        else if (untracked && line.starts_with(L"+ "))
        {
            // The serializer emits a trailing empty record for a terminating newline.
            if (line.size() == 2 && (input.empty() || input.starts_with(L"+++ ")))
                continue;
            ++file.added;
            file.lines.push_back({L'+', next++, std::wstring(line.substr(2))});
        }
        else if (hunk && (line.front() == L'+' || line.front() == L'-' || line.front() == L' '))
        {
            const auto sign = line.front();
            file.added += sign == L'+';
            file.removed += sign == L'-';
            file.lines.push_back({sign, sign == L'-' ? old : next, std::wstring(line.substr(1)),
                                  sign == L'+' ? 0 : old});
            old += sign != L'+';
            next += sign != L'-';
        }
        else if (line.starts_with(L"rename to ") || line.starts_with(L"new mode ") ||
                 line.starts_with(L"deleted file mode ") || line.starts_with(L"\\ "))
            file.lines.push_back({L'@', 0, std::wstring(line)});
    }
    return files;
}
} // namespace changes
