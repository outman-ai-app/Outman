#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace codexModel
{
// Accept only simple scalar settings in the default profile. Never import
// environment references, auth.json, headers or arbitrary provider options.
inline std::string_view trim(std::string_view s)
{
    auto first = s.find_first_not_of(" \t\r");
    return first == s.npos ? std::string_view{} : s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}
inline bool valid(std::string_view model)
{
    return !model.empty() && model.front() != '-' && model.size() <= 100 &&
           !(model.size() >= 3 && (model[0] == 's' || model[0] == 'S') &&
             (model[1] == 'k' || model[1] == 'K') && model[2] == '-') &&
           model.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-/:@+") == model.npos;
}
inline std::string parse(std::istream &input, std::string endpoint)
{
    if (endpoint.ends_with('/'))
        endpoint.pop_back();
    std::string model, provider, base, wire, line;
    bool root = true, selected = false;
    while (std::getline(input, line))
    {
        auto s = trim(line);
        if (s.empty() || s.front() == '#')
            continue;
        if (s.find("\"\"\"") != s.npos || s.find("'''") != s.npos)
            return {};
        if (s.front() == '[')
        {
            root = false;
            selected = !provider.empty() && trim(s.substr(0, s.find('#'))) == "[model_providers." + provider + "]";
            continue;
        }
        auto eq = s.find('=');
        if (eq == s.npos || (!root && !selected))
            continue;
        auto key = trim(s.substr(0, eq));
        auto val = trim(s.substr(eq + 1));
        if (val.size() < 2 || (val.front() != '"' && val.front() != '\''))
            continue;
        auto end = val.find(val.front(), 1);
        if (end == val.npos)
            continue;
        auto tail = trim(val.substr(end + 1));
        if (!tail.empty() && tail.front() != '#')
            continue;
        val = val.substr(1, end - 1);
        if (root && key == "model")
            model = val;
        else if (root && key == "model_provider")
            provider = val;
        else if (selected && key == "base_url")
            base = val;
        else if (selected && key == "wire_api")
            wire = val;
    }
    if (endpoint.empty())
        return valid(model) ? model : std::string{};
    if (base.ends_with('/'))
        base.pop_back();
    if (base.empty() || base != endpoint || wire != "responses" || !valid(model))
        return {};
    return model;
}
inline std::string read(std::filesystem::path const &folder, std::string const &endpoint)
{
    auto file = folder / L"config.toml";
    std::error_code ec;
    if (std::filesystem::file_size(file, ec) > 1024 * 1024 || ec)
        return {};
    std::ifstream input(file);
    return parse(input, endpoint);
}
}
