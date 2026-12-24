// UI-only state. Header values stay in PasswordBoxes and the credential channel.
bool allProviders = false, advanced = false, checkingProvider = false;
uint64_t inspectionRevision = 0;
struct ProviderOption
{
    const wchar_t *controlId, *key;
    std::vector<wstring> values;
};
const std::vector<ProviderOption> providerOptions{
    {L"AnthropicUrl", L"anthropic", {}},
    {L"ChatUrl", L"chat", {}},
    {L"ResponsesUrl", L"responses", {}},
    {L"GeminiUrl", L"gemini", {}},
    {L"BalanceUrl", L"balanceUrl", {}},
    {L"QuotaUrl", L"quotaUrl", {}},
    {L"AuthMode", L"auth", {L"auto", L"bearer", L"apikey", L"google", L"none"}},
    {L"BalanceMode", L"balance", {L"off", L"auto", L"sub2api", L"newapi"}},
    {L"Currency", L"currency", {L"auto", L"USD", L"CNY", L"EUR"}},
    {L"QuotaMode", L"quota", {L"off", L"v1"}}};
int pick(hstring id)
{
    return std::max(0, control<C::ComboBox>(id).SelectedIndex());
}
wstring protocolName()
{
    return pick(L"ChannelProtocol") ? L"responses" : L"anthropic";
}
wstring trimmed(hstring id)
{
    wstring val(control<C::TextBox>(id).Text());
    auto start = val.find_first_not_of(L" \t\r\n");
    return start == val.npos ? L""s : val.substr(start, val.find_last_not_of(L" \t\r\n") - start + 1);
}
void invalidateInspection()
{
    ++inspectionRevision;
    checkingProvider = false;
    show(L"InspectResult", false);
    auto models = control<C::ComboBox>(L"DetectedModels");
    models.PlaceholderText(english ? L"Choose after listing" : L"查询后选择");
    models.Items().Clear();
    models.IsEnabled(false);
    button(L"CheckProvider").IsEnabled(ready && !channelSaving);
}
void clearHeaderSecrets()
{
    for (auto child : stack(L"HeaderRows").Children())
        child.as<C::Grid>().Children().GetAt(1).as<C::PasswordBox>().Password(L"");
}
void addHeaderRow(wstring name = {})
{
    auto list = stack(L"HeaderRows").Children();
    if (list.Size() >= 8)
        return;
    C::Grid row;
    row.ColumnSpacing(6);
    row.ColumnDefinitions().Append(C::ColumnDefinition());
    row.ColumnDefinitions().Append(C::ColumnDefinition());
    C::ColumnDefinition tail;
    tail.Width({1, X::GridUnitType::Auto});
    row.ColumnDefinitions().Append(tail);
    C::TextBox label;
    X::Automation::AutomationProperties::SetAutomationId(label, L"ExtraName");
    label.MaxLength(63);
    label.Text(name);
    label.PlaceholderText(L"X-Project");
    C::PasswordBox value;
    X::Automation::AutomationProperties::SetAutomationId(value, L"ExtraValue");
    value.MaxLength(512);
    value.PasswordRevealMode(C::PasswordRevealMode::Hidden);
    value.PlaceholderText(english ? L"Value" : L"请求头值");
    C::Button remove;
    remove.Content(box_value(L"×"));
    X::Automation::AutomationProperties::SetName(remove, english ? L"Remove header" : L"删除请求头");
    C::Grid::SetColumn(value, 1);
    C::Grid::SetColumn(remove, 2);
    row.Children().Append(label);
    row.Children().Append(value);
    row.Children().Append(remove);
    label.TextChanging([this](auto &&, auto &&) { invalidateInspection(); });
    value.PasswordChanging([this](auto &&, auto &&) { invalidateInspection(); });
    remove.Click([this, weak = make_weak(row)](auto &&, auto &&) {
        auto rows = stack(L"HeaderRows").Children();
        uint32_t i;
        if (auto item = weak.get(); item && rows.IndexOf(item, i))
            rows.RemoveAt(i);
        button(L"AddHeader").IsEnabled(true);
        invalidateInspection();
    });
    list.Append(row);
    button(L"AddHeader").IsEnabled(list.Size() < 8);
    if (name.empty())
        label.Focus(X::FocusState::Keyboard);
}
void updateProviderFields()
{
    auto ep = trimmed(L"Endpoint");
    control<C::TextBox>(L"Model").PlaceholderText(
        pick(L"ChannelProtocol") ? (english ? L"Enter a Responses model" : L"填写 Responses 模型名")
                                 : (english ? L"Enter a Claude model" : L"填写 Claude 模型名"));
    show(L"UseCodexModel", pick(L"ChannelProtocol") && trimmed(L"Model").empty());
    bool cp = ep == codeproxyEndpoint;
    show(L"ChannelMark", cp);
    show(L"GenericMark", !cp);
    show(L"CreateProviderKey", cp || (!presetName.empty() && ep.starts_with(L"https://")));
    auto host =
        ep.substr(std::min(ep.size(), ep.find(L"://") == wstring::npos ? size_t(0) : ep.find(L"://") + 3));
    host = host.substr(0, host.find_first_of(L"/?#@"));
    text(L"ChannelDomain",
         host.empty() ? (english ? L"Local proxy or company gateway" : L"自建接口、公司网关或本机反代")
                      : host);
    button(L"CreateProviderKey")
        .Content(box_value(hstring(cp ? (english ? L"Create at CodeProxy ↗" : L"去 CodeProxy 创建 ↗")
                                      : (english ? L"Provider website ↗" : L"服务商官网 ↗"))));
    auto mode = pick(L"BalanceMode");
    show(L"BalanceUrl", mode > 0);
    control<C::ComboBox>(L"Currency").IsEnabled(mode > 0);
    show(L"QuotaUrl", pick(L"QuotaMode") > 0);
    auto rootUrl = ep;
    while (rootUrl.ends_with(L"/"))
        rootUrl.pop_back();
    if (rootUrl.ends_with(L"/v1"))
        rootUrl.resize(rootUrl.size() - 3);
    else if (rootUrl.ends_with(L"/v1beta"))
        rootUrl.resize(rootUrl.size() - 7);
    for (auto &opt : providerOptions)
        if (opt.values.empty() && wstring(opt.key) != L"quotaUrl")
        {
            auto suffix = wstring(opt.key) == L"anthropic"    ? L""
                          : wstring(opt.key) == L"gemini"     ? L"/v1beta"
                          : wstring(opt.key) == L"balanceUrl" ? (mode == 3 ? L"/api/user/self" : L"/v1/usage")
                                                              : L"/v1";
            control<C::TextBox>(opt.controlId)
                .PlaceholderText(rootUrl.empty() ? (english ? L"Automatic" : L"留空自动推导")
                                                 : rootUrl + suffix);
        }
    control<C::PasswordBox>(L"Secret").PlaceholderText(
        pick(L"AuthMode") == 4 ? (english ? L"No key required" : L"无需密钥")
                               : (english ? L"Paste the provider API key" : L"粘贴服务商的 API Key"));
    show(L"AdvancedPanel", advanced);
    control<C::PasswordBox>(L"Secret").IsEnabled(!channelSaving && pick(L"AuthMode") != 4);
    button(L"PasteKey").IsEnabled(pick(L"AuthMode") != 4);
    if (pick(L"AuthMode") == 4)
        control<C::PasswordBox>(L"Secret").Password(L"");
    text(L"KeyPrivacy",
         pick(L"AuthMode") == 4
             ? (english ? L"No API key is sent." : L"当前接口不发送 API Key。")
             : (cp && !advanced
                    ? (english ? L"Listing models is optional. Keys are stored in Windows Credential Manager."
                               : L"可直接填写模型，无需查询列表。密钥由 Windows 凭据管理器保存。")
                    : (english ? L"Keys and header values stay in Windows Credential Manager. Re-enter when "
                                 L"editing."
                               : L"密钥和请求头值由 Windows 凭据管理器保存，编辑时请重新填写。")));
    control<C::FontIcon>(L"ExpandGlyph").Glyph(advanced ? L"\xE70D" : L"\xE76C");
}
void loadOptions()
{
    show(L"LocalModelHint", false);
    auto options = editingProvider && editingProvider.HasKey(L"options")
                       ? editingProvider.GetNamedObject(L"options")
                       : JsonObject();
    control<C::ComboBox>(L"ChannelProtocol")
        .SelectedIndex(editingProvider && get(editingProvider, L"protocol") == L"responses" ? 1 : 0);
    control<C::ComboBox>(L"InspectProtocol").SelectedIndex(0);
    for (auto &opt : providerOptions)
    {
        auto val = get(options, opt.key);
        if (opt.values.empty())
            control<C::TextBox>(opt.controlId).Text(val);
        else
        {
            auto it = std::find(opt.values.begin(), opt.values.end(), val);
            control<C::ComboBox>(opt.controlId)
                .SelectedIndex(it == opt.values.end() ? 0 : int(it - opt.values.begin()));
        }
    }
    stack(L"HeaderRows").Children().Clear();
    button(L"AddHeader").IsEnabled(true);
    std::wistringstream names(get(options, L"headerNames"));
    wstring name;
    while (std::getline(names, name, L','))
        addHeaderRow(name);
    advanced = false;
    invalidateInspection();
    updateProviderFields();
}
JsonObject readOptions()
{
    JsonObject result;
    for (auto &opt : providerOptions)
        field(result, opt.key,
              opt.values.empty() ? trimmed(opt.controlId) : opt.values.at(pick(opt.controlId)));
    wstring names;
    for (auto child : stack(L"HeaderRows").Children())
    {
        auto row = child.as<C::Grid>().Children();
        wstring name(row.GetAt(0).as<C::TextBox>().Text());
        if (name.empty() || name.find(L',') != name.npos ||
            row.GetAt(1).as<C::PasswordBox>().Password().empty())
        {
            channelIssue(L"INVALID_HEADER");
            return nullptr;
        }
        if (!names.empty())
            names += L",";
        names += name;
    }
    field(result, L"headerNames", names);
    return result;
}
wstring providerSecret()
{
    auto password = control<C::PasswordBox>(L"Secret").Password();
    wstring key = pick(L"AuthMode") == 4 ? L"" : wstring(password);
    if (pick(L"AuthMode") != 4 && key.find_first_not_of(L" \t\r\n") == wstring::npos)
        return {};
    auto rows = stack(L"HeaderRows").Children();
    if (!rows.Size())
        return key;
    JsonArray parts;
    parts.Append(JsonValue::CreateStringValue(key));
    for (auto child : rows)
        parts.Append(JsonValue::CreateStringValue(
            child.as<C::Grid>().Children().GetAt(1).as<C::PasswordBox>().Password()));
    return wstring(parts.Stringify());
}
void inspectProvider()
{
    if (!ready || demo || checkingProvider || channelSaving || !channelEditing)
        return;
    channelIssue(L"");
    auto config = readOptions();
    if (!config)
        return;
    auto secret = providerSecret();
    if (secret.empty() && pick(L"AuthMode") != 4)
        return channelIssue(L"key", L"Secret");
    if (trimmed(L"Endpoint").empty())
        return channelIssue(L"INVALID_ENDPOINT", L"Endpoint");
    static const wchar_t *kinds[] = {L"", L"anthropic", L"chat", L"responses", L"gemini"};
    auto k = pick(L"InspectProtocol");
    JsonObject frame, profile;
    field(profile, L"base", trimmed(L"Endpoint"));
    field(profile, L"protocol", protocolName());
    field(profile, L"kind", k ? kinds[k] : protocolName());
    profile.SetNamedValue(L"options", config);
    frame.SetNamedValue(L"inspect", profile);
    field(frame, L"key", secret);
    SecureZeroMemory(secret.data(), secret.size() * sizeof(wchar_t));
    invalidateInspection();
    checkingProvider = true;
    button(L"CheckProvider").IsEnabled(false);
    text(L"InspectResult", english ? L"Reading provider metadata…" : L"正在读取模型和用量信息…");
    show(L"InspectResult", true);
    control<C::TextBlock>(L"InspectResult").StartBringIntoView();
    auto rev = inspectionRevision;
    auto api = service;
    auto q = queue;
    std::thread([=, this] {
        init_apartment();
        auto result = api->inspect(frame);
        q.TryEnqueue([=, this] {
            if (api != service || rev != inspectionRevision || !channelEditing)
                return;
            checkingProvider = false;
            button(L"CheckProvider").IsEnabled(ready && !channelSaving);
            auto reason = [this](wstring code) -> wstring {
                if (code == L"INVALID_KEY" && pick(L"AuthMode") == 4)
                    return english ? L"Provider reached. This endpoint requires authentication."
                                   : L"已连接到服务商，此接口需要身份验证。";
                static const std::map<wstring, std::pair<wstring, wstring>> reasons{
                    {L"INVALID_KEY", {L"认证失败（401），请核对密钥和认证方式", L"Authentication failed (401). Check the key and auth method."}},
                    {L"FORBIDDEN", {L"此接口拒绝访问（403）", L"Access denied for this endpoint (403)"}},
                    {L"INSUFFICIENT_FUNDS", {L"余额不足", L"Insufficient balance"}},
                    {L"RATE_LIMIT", {L"请求过于频繁或配额已用尽", L"Rate or quota limit"}},
                    {L"TIMEOUT", {L"连接服务商超时，请检查网络和系统代理", L"Provider timed out. Check your network and system proxy."}},
                    {L"LOCAL_SERVICE", {L"本地服务未响应，请重启 Outman", L"Local service did not respond. Restart Outman."}},
                    {L"NETWORK", {L"连接失败，请核对网络和地址", L"Check network and URL"}},
                    {L"UNSUPPORTED", {L"未提供该接口", L"Endpoint unavailable"}},
                    {L"INVALID_REPLY", {L"无法识别返回格式", L"Unexpected response format"}},
                    {L"CROSS_ORIGIN", {L"接口与服务地址必须同源", L"Endpoints must share one origin"}},
                    {L"QUOTA_URL", {L"请填写套餐接口地址", L"Enter a quota URL"}},
                    {L"INVALID_ENDPOINT", {L"请核对接口地址", L"Check endpoint URLs"}},
                    {L"INVALID_HEADER", {L"请核对请求头名称和值", L"Check extra headers"}}};
                auto it = reasons.find(code);
                if (it == reasons.end())
                    return english ? L"Provider request failed" : L"服务商请求失败";
                return english ? it->second.second : it->second.first;
            };
            auto models = control<C::ComboBox>(L"DetectedModels");
            if (result)
                for (auto v : result.GetNamedArray(L"models"))
                    models.Items().Append(box_value(v.GetString()));
            auto count = models.Items().Size();
            models.IsEnabled(count > 0);
            auto err = result ? get(result, L"modelError") : L"LOCAL_SERVICE"s;
            wstring summary;
            if (err == L"FORBIDDEN" || err == L"UNSUPPORTED" || (err.empty() && !count))
            {
                summary = err == L"FORBIDDEN" ? (english ? L"Model list request denied (403)." : L"模型列表请求被拒绝（403）。")
                                              : (english ? L"No model list available." : L"未获取到模型列表。");
                summary += english ? L" Chat access is untested. Enter a model to save."
                                   : L"尚未验证对话权限，填写模型名称后仍可保存。";
                models.PlaceholderText(english ? L"Enter a model name" : L"请直接填写模型名称");
            }
            else if (err.empty())
                summary = (english ? L"Models returned · "s : L"已获取模型 · "s) + std::to_wstring(count);
            else
                summary = (english ? L"Model list · "s : L"模型列表 · "s) + reason(err);
            if (result)
                for (auto key : {L"balance"s, L"quota"s})
                {
                    auto v = get(result, hstring(key)), e = get(result, hstring(key + L"Error"));
                    if (!v.empty() || !e.empty())
                        summary += L"\n"s +
                                   (key == L"balance" ? (english ? L"Balance  " : L"余额  ")
                                                      : (english ? L"Remaining quota  " : L"套餐剩余  ")) +
                                   (e.empty() ? v : reason(e));
                }
            text(L"InspectResult", summary);
            control<C::TextBlock>(L"InspectResult").StartBringIntoView();
        });
    }).detach();
}

void importProvider()
{
    auto input = trimmed(L"ImportLink");
    try
    {
        using namespace winrt::Windows::Foundation;
        wstring name, model, protocol, url = input;
        if (input.starts_with(L"outman://provider?"))
        {
            Uri link{hstring(input)};
            std::set<wstring> seen;
            for (auto field : link.QueryParsed())
            {
                auto k = wstring(field.Name()), val = wstring(field.Value());
                if (!seen.insert(k).second)
                    throw hresult_invalid_argument();
                if (k == L"baseURL")
                    url = val;
                else if (k == L"name")
                    name = val;
                else if (k == L"model")
                    model = val;
                else if (k == L"protocol")
                    protocol = val;
                else
                    throw hresult_invalid_argument();
            }
        }
        Uri uri{hstring(url)};
        if (url.size() > 500 || model.size() > 100 || name.size() > 100 ||
            url.find_first_of(L" \r\n\t\\?#@") != url.npos || uri.Host().empty() ||
            !(url.starts_with(L"https://") || (url.starts_with(L"http://") && uri.Host() == L"127.0.0.1")) ||
            (!protocol.empty() && protocol != L"responses" && protocol != L"anthropic"))
            throw hresult_invalid_argument();
        channelForm(true);
        control<C::TextBox>(L"ChannelName").Text(name.empty() ? wstring(uri.Host()) : name);
        control<C::TextBox>(L"Endpoint").Text(url);
        control<C::TextBox>(L"Model").Text(model);
        control<C::ComboBox>(L"ChannelProtocol").SelectedIndex(protocol == L"responses" ? 1 : 0);
    }
    catch (...)
    {
        text(L"ImportHelp", english ? L"Invalid link. Use an API URL without keys or query parameters."
                                    : L"链接无效。请填不含密钥和查询参数的接口地址，或 Outman 配置链接。");
    }
}
void connectProviderEditor()
{
    auto on = [this](hstring id, auto cb) { button(id).Click([cb](auto &&, auto &&) { cb(); }); };
    on(L"AllProviders", [this] {
        allProviders = !allProviders;
        control<C::TextBox>(L"ProviderSearch").Text(L"");
        drawProviders();
        if (allProviders)
            control<C::TextBox>(L"ProviderSearch").Focus(X::FocusState::Keyboard);
    });
    control<C::TextBox>(L"ProviderSearch").TextChanged([this](auto &&, auto &&) { drawProviders(); });
    on(L"CustomProvider", [this] {
        if (ready && !channelEditing)
            channelForm(true);
    });
    on(L"ImportProvider", [this] {
        bool open = stack(L"ImportPanel").Visibility() != X::Visibility::Visible;
        show(L"ImportPanel", open);
        if (open)
            control<C::TextBox>(L"ImportLink").Focus(X::FocusState::Keyboard);
    });
    on(L"ApplyImport", [this] { importProvider(); });
    on(L"CloseChannel", [this] {
        if (!channelSaving)
            channelForm(false);
    });
    on(L"ChangeProvider", [this] {
        if (!channelSaving)
        {
            channelForm(false);
            control<C::ScrollViewer>(L"Settings").ChangeView(nullptr, 0., nullptr, true);
        }
    });
    on(L"CreateProviderKey", [this] {
        try
        {
            auto url = trimmed(L"Endpoint");
            winrt::Windows::Foundation::Uri u{hstring(url)};
            if (u.SchemeName() != L"https" || !u.UserName().empty() || !u.Password().empty())
                throw hresult_invalid_argument();
            auto target = url == codeproxyEndpoint ? L"https://codeproxy.dev/keys"s
                                                   : L"https://" + wstring(u.Host()) + L"/";
            if (reinterpret_cast<INT_PTR>(
                    ShellExecuteW(hwnd, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                throw hresult_invalid_argument();
        }
        catch (...)
        {
            channelIssue(L"INVALID_ENDPOINT", L"Endpoint");
        }
    });
    on(L"PasteKey", [this] {
        try
        {
            auto data = winrt::Windows::ApplicationModel::DataTransfer::Clipboard::GetContent();
            auto rev = inspectionRevision;
            auto q = queue;
            data.GetTextAsync().Completed([this, q, rev](auto operation, auto) {
                hstring key;
                try
                {
                    key = operation.GetResults();
                }
                catch (...)
                {
                }
                q.TryEnqueue([this, rev, key] {
                    if (rev != inspectionRevision || !channelEditing || channelSaving)
                        return;
                    if (key.empty() || key.size() > 1280 ||
                        std::wstring_view(key).find_first_of(L"\r\n") != wstring::npos)
                        return channelIssue(L"key", L"Secret");
                    control<C::PasswordBox>(L"Secret").Password(key);
                });
            });
        }
        catch (...)
        {
            channelIssue(L"key", L"Secret");
        }
    });
    on(L"Advanced", [this] {
        advanced = !advanced;
        updateProviderFields();
        if (advanced)
            queue.TryEnqueue([this] {
                button(L"Advanced").StartBringIntoView();
                control<C::Grid>(L"EndpointFields").StartBringIntoView();
            });
    });
    on(L"AddHeader", [this] {
        addHeaderRow();
        invalidateInspection();
    });
    on(L"CheckProvider", [this] { inspectProvider(); });
    on(L"TestChat", [this] { testSelectedChat(); });
    on(L"UseCodexModel", [this] {
        if (!channelEditing || channelSaving || !pick(L"ChannelProtocol") || !trimmed(L"Model").empty())
            return;
        auto url = trimmed(L"ResponsesUrl");
        if (url.empty())
            url = trimmed(L"Endpoint");
        auto folder = dataDir / L"codex";
        if (!isolatedProfile)
        {
            wchar_t home[32768]{};
            auto n = GetEnvironmentVariableW(L"CODEX_HOME", home, 32768);
            if (!n)
            {
                n = GetEnvironmentVariableW(L"USERPROFILE", home, 32768);
                if (!n || n >= 32768)
                    return;
                folder = fs::path(home) / L".codex";
            }
            else if (n < 32768)
                folder = fs::path(home);
            else
                return;
        }
        auto model = codexModel::read(folder, to_string(hstring(url)));
        if (model.empty())
        {
            text(L"LocalModelHint", english ? L"No matching Codex configuration. Enter a model name manually."
                                            : L"未找到同地址的 Codex 默认配置，请手动填写模型名称。");
            show(L"LocalModelHint", true);
            return;
        }
        auto field = control<C::TextBox>(L"Model");
        field.Text(to_hstring(model));
        field.Focus(X::FocusState::Keyboard);
        if (channelError == L"model")
            channelIssue(L"");
    });
    control<C::TextBox>(L"Model").TextChanged([this](auto &&, auto &&) {
        show(L"LocalModelHint", false);
        show(L"UseCodexModel", pick(L"ChannelProtocol") && trimmed(L"Model").empty());
    });
    auto changed = [this](auto &&, auto &&) {
        show(L"LocalModelHint", false);
        invalidateInspection();
        updateProviderFields();
    };
    for (auto &opt : providerOptions)
    {
        if (opt.values.empty())
            control<C::TextBox>(opt.controlId).TextChanged(changed);
        else
            control<C::ComboBox>(opt.controlId).SelectionChanged(changed);
    }
    control<C::TextBox>(L"Endpoint").TextChanging([this](auto &&, auto &&) {
        control<C::PasswordBox>(L"Secret").Password(L"");
        clearHeaderSecrets();
        control<C::CheckBox>(L"ConfirmProtocol").IsChecked(false);
    });
    control<C::TextBox>(L"Endpoint").TextChanged(changed);
    control<C::PasswordBox>(L"Secret").PasswordChanging([this](auto &&, auto &&) { invalidateInspection(); });
    control<C::ComboBox>(L"ChannelProtocol").SelectionChanged([this](auto &&, auto &&) {
        show(L"LocalModelHint", false);
        invalidateInspection();
        control<C::CheckBox>(L"ConfirmProtocol").IsChecked(false);
        channelControls();
    });
    control<C::ComboBox>(L"InspectProtocol").SelectionChanged(changed);
    control<C::ComboBox>(L"DetectedModels").SelectionChanged([this](auto &&, auto &&) {
        auto box = control<C::ComboBox>(L"DetectedModels");
        if (box.SelectedIndex() >= 0)
            control<C::TextBox>(L"Model").Text(unbox_value<hstring>(box.SelectedItem()));
    });
}
