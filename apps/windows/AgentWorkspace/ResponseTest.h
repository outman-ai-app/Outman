#pragma once
#include "CredentialStore.h"

namespace responseTest
{
inline bool confirm(HWND owner, JsonObject const &p, bool english)
{
    if (!p || get(p, L"protocol") != L"responses")
        return false;
    auto url = get(p, L"base"), model = get(p, L"model");
    if (p.HasKey(L"options"))
    {
        auto overrideUrl = get(p.GetNamedObject(L"options"), L"responses");
        if (!overrideUrl.empty())
            url = overrideUrl;
    }
    if (url.empty() || model.empty() || url.find_first_of(L"\r\n\t") != url.npos ||
        model.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-/:@+") != model.npos)
        return false;
    auto prompt = (english ? L"Allow one paid test using this saved provider?\n\n"
                           : L"允许 Outman 使用已保存的渠道凭据测试一次对话？可能消耗额度。\n\n") +
                  url + L"\n" + model +
                  (english ? L"\n\nRequest only an OK reply. No files, history, tools or automatic retries."
                           : L"\n\n只要求回复 OK，不发送项目文件或历史对话，不使用工具，不自动重试。");
    return MessageBoxW(owner, prompt.c_str(), english ? L"Outman · Test chat" : L"Outman · 测试对话",
                       MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2 | MB_SETFOREGROUND) == IDYES;
}

// Called only after the native confirmation, with a snapshot of the selected channel.
inline wstring send(std::shared_ptr<ServiceHost> const &api, JsonObject const &p, bool persistent)
{
    try
    {
        auto opt = p.HasKey(L"options") ? p.GetNamedObject(L"options") : JsonObject();
        JsonObject frame;
        frame.SetNamedValue(L"testChat", p);
        if (get(opt, L"auth") != L"none" || !get(opt, L"headerNames").empty())
        {
            auto key = CredentialStore::read(CredentialStore::target(p), persistent);
            if (key.empty())
                return L"NO_KEY";
            field(frame, L"key", key);
            SecureZeroMemory(key.data(), key.size() * sizeof(wchar_t));
        }
        else
            field(frame, L"key", L"");
        auto result = api->inspect(frame);
        if (result)
            return get(result, L"code");
    }
    catch (...) {}
    return L"LOCAL_SERVICE";
}
struct Outcome
{
    const wchar_t *code, *zh, *en;
};
inline constexpr Outcome outcomes[] = {
    {L"OK", L"对话测试通过，模型回复了 OK。", L"Chat test passed. The model replied OK."},
    {L"NO_KEY", L"未找到已保存的密钥，请编辑渠道后保存。", L"No saved key. Edit and save the provider."},
    {L"INVALID_KEY", L"对话认证失败（401），请核对密钥和认证方式。", L"Chat authentication failed (401)."},
    {L"FORBIDDEN", L"对话请求被拒绝（403），请核对模型和套餐权限。", L"Chat denied (403). Check model and plan access."},
    {L"INSUFFICIENT_FUNDS", L"余额不足（402）。", L"Insufficient balance (402)."},
    {L"RATE_LIMIT", L"请求受限或额度已用尽（429）。", L"Rate or quota limit (429)."},
    {L"UNSUPPORTED", L"未找到对话接口或模型（404）。", L"Endpoint or model not found (404)."},
    {L"TIMEOUT", L"对话超时，未重试，可能已计费。", L"Timed out. No retry. Charges may apply."},
    {L"NETWORK", L"对话连接中断，未自动重试。", L"Network failure. No retry."},
    {L"INCOMPLETE", L"对话未完整结束。", L"The response did not complete."},
    {L"UNEXPECTED_REPLY", L"对话已结束，未收到预期的 OK。", L"Chat finished without the expected OK."},
    {L"INVALID_REPLY", L"无法识别对话返回格式。", L"Unrecognized response."},
    {L"INVALID_OPTIONS", L"请核对模型、地址和认证配置。", L"Check model, URL and authentication settings."},
    {L"LOCAL_SERVICE", L"本地服务未响应，未自动重试。", L"Local service did not respond. No retry."},
    {L"PROVIDER_ERROR", L"对话请求失败，未自动重试。", L"Chat request failed. No retry."}
};
inline int index(wstring const &code)
{
    for (int i = 0; i < std::size(outcomes); ++i)
        if (code == outcomes[i].code)
            return i;
    return int(std::size(outcomes)) - 1;
}
}
