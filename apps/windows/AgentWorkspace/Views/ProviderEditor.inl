std::string localCodexModel(wstring const &url)
{
    auto folder = dataDir / L"codex";
    if (!isolatedProfile)
    {
        wchar_t home[32768]{};
        auto n = GetEnvironmentVariableW(L"CODEX_HOME", home, 32768);
        if (!n)
        {
            n = GetEnvironmentVariableW(L"USERPROFILE", home, 32768);
            if (!n || n >= 32768)
                return {};
            folder = fs::path(home) / L".codex";
        }
        else if (n < 32768)
            folder = fs::path(home);
        else
            return {};
    }
    return codexModel::read(folder, to_string(hstring(url)));
}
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
    return control<C::CheckBox>(L"SupportsCodex").IsChecked().Value() ? L"responses" : L"anthropic";
}
std::vector<wstring> selectedProtocols()
{
    std::vector<wstring> result;
    if (control<C::CheckBox>(L"SupportsClaude").IsChecked().Value())
        result.push_back(L"anthropic");
    if (control<C::CheckBox>(L"SupportsCodex").IsChecked().Value())
        result.push_back(L"responses");
    return result;
}
JsonArray protocolArray(std::vector<wstring> const &protocols)
{
    JsonArray result;
    for (auto const &protocol : protocols)
        result.Append(JsonValue::CreateStringValue(protocol));
    return result;
}
std::vector<wstring> providerProtocols(JsonObject const &provider)
{
    std::vector<wstring> result;
    if (provider && provider.HasKey(L"protocols") &&
        provider.GetNamedValue(L"protocols").ValueType() == JsonValueType::Array)
        for (auto item : provider.GetNamedArray(L"protocols"))
            result.emplace_back(item.GetString());
    else if (provider)
        result.push_back(get(provider, L"protocol"));
    return result;
}
wstring trimmed(hstring id)
{
    wstring val(control<C::TextBox>(id).Text());
    auto start = val.find_first_not_of(L" \t\r\n");
    return start == val.npos ? L""s : val.substr(start, val.find_last_not_of(L" \t\r\n") - start + 1);
}
std::vector<wstring> detectedModels;
bool expandedModels = false, modelsConfirmed = false;
int modelTagsWidth = 0;
void drawModelTags()
{
    auto tags = stack(L"ModelTags");
    auto count = detectedModels.size();
    show(L"ModelPanel", count != 0);
    tags.Children().Clear();
    if (!count)
        return;
    auto current = trimmed(L"Model");
    auto label = (english ? L"Models · "s : L"可选模型 · "s) + std::to_wstring(count);
    text(L"ModelCount", label);
    constexpr size_t preview = 8;
    show(L"MoreModels", count > preview);
    button(L"MoreModels").Content(box_value(hstring(expandedModels ? (english ? L"Less" : L"收起")
                                                                  : (english ? L"Show all" : L"显示全部"))));
    modelTagsWidth = int(tags.ActualWidth());
    auto width = float(std::max(100, modelTagsWidth));
    C::StackPanel row{nullptr};
    float used = 0;
    for (size_t i = 0; i < count && (expandedModels || i < preview); ++i)
    {
        auto const &id = detectedModels[i];
        C::Button tag;
        tag.Style(button(L"NewChannel").Style());
        tag.MaxWidth(width);
        tag.Padding({8, 4, 8, 4});
        tag.MinHeight(28);
        auto name = note(id, 13);
        name.TextWrapping(X::TextWrapping::NoWrap);
        name.TextTrimming(X::TextTrimming::CharacterEllipsis);
        name.Foreground(tone(L"BlueBrush"));
        tag.Content(name);
        tag.Background(control<C::Border>(L"ActiveBrush").Background());
        if (id == current)
            tag.BorderBrush(tone(L"BlueBrush"));
        else
            tag.BorderThickness({0, 0, 0, 0});
        X::Automation::AutomationProperties::SetAutomationId(tag, L"ModelTag_" + std::to_wstring(i));
        X::Automation::AutomationProperties::SetName(tag, id);
        C::ToolTipService::SetToolTip(tag, box_value(hstring((english ? L"Set default · "s : L"设为默认模型 · "s) + id)));
        tag.Click([this, id](auto &&, auto &&) {
            control<C::TextBox>(L"Model").Text(id);
            if (channelError == L"model")
                channelIssue(L"");
        });
        // The button template is not applied until it is in the tree. Measure
        // the text directly and include both insets and the selection stroke.
        name.Measure({width, 60});
        auto size = std::min(width, float(std::ceil(name.DesiredSize().Width)) + 26.f);
        tag.Width(size);
        if (!row || used + size > width - 1.f)
        {
            row = C::StackPanel();
            row.Orientation(C::Orientation::Horizontal);
            row.Spacing(6);
            tags.Children().Append(row);
            used = 0;
        }
        row.Children().Append(tag);
        used += size + 6;
    }
}
void invalidateInspection()
{
    ++inspectionRevision;
    checkingProvider = false;
    show(L"InspectResult", false);
    detectedModels.clear();
    expandedModels = modelsConfirmed = false;
    button(L"CheckProvider").IsEnabled(ready && !channelSaving);
    button(L"AddChannel").IsEnabled(ready && channelEditing && !channelSaving);
    if (channelEditing && editingProvider && editingProvider.HasKey(L"models") &&
        matchesModelProtocol(pick(L"InspectProtocol")) && savedRoute(readOptions(false)) && blankCredentials())
    {
        for (auto item : editingProvider.GetNamedArray(L"models"))
            detectedModels.emplace_back(item.GetString());
    }
    drawModelTags();
    updateKeyHint();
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
    label.TextChanging([this](auto &&, auto &&) { invalidateInspection(); updateKeyHint(); });
    value.PasswordChanging([this](auto &&, auto &&) { invalidateInspection(); });
    remove.Click([this, weak = make_weak(row)](auto &&, auto &&) {
        auto rows = stack(L"HeaderRows").Children();
        uint32_t i;
        if (auto item = weak.get(); item && rows.IndexOf(item, i))
            rows.RemoveAt(i);
        button(L"AddHeader").IsEnabled(true);
        invalidateInspection();
        updateKeyHint();
    });
    list.Append(row);
    button(L"AddHeader").IsEnabled(list.Size() < 8);
    if (name.empty())
        label.Focus(X::FocusState::Keyboard);
}
void updateKeyHint()
{
    using State = CredentialStore::State;
    bool noKey = pick(L"AuthMode") == 4;
    bool stored = savedKey != State::Missing && savedRoute(readOptions(false));
    bool temporary = savedKey == State::Session;
    auto box = control<C::PasswordBox>(L"Secret");
    bool entered = !box.Password().empty();
    bool keep = stored && !entered && !noKey;
    box.PlaceholderText(noKey ? (english ? L"No key required" : L"无需密钥")
                        : keep ? L"••••••••••••••••"
                               : (english ? L"Paste the provider API key" : L"粘贴服务商的 API Key"));
    auto status = modelsConfirmed ? (english ? L"✓ Models loaded" : L"✓ 已获取模型")
                : keep ? (temporary ? (english ? L"✓ This session" : L"✓ 本次有效")
                                    : (english ? L"✓ Saved" : L"✓ 已保存"))
                       : L"";
    text(L"KeyStatus", status);
    show(L"KeyStatus", *status != 0);
    box.Padding({34, 6, *status ? (english ? 128. : 98.) : 10., 6});
    auto rows = stack(L"HeaderRows").Children();
    for (auto child : rows)
        child.as<C::Grid>().Children().GetAt(1).as<C::PasswordBox>().PlaceholderText(
            stored ? (english ? L"••••••••   On file" : L"••••••••   已配置") : (english ? L"Value" : L"请求头值"));
    wstring hint;
    if (noKey && !rows.Size())
        hint = english ? L"No API key is sent." : L"当前接口不发送 API Key。";
    else if (entered)
        hint = stored ? (english ? L"Saving replaces the previous key." : L"保存后将替换原密钥。")
                      : (english ? L"Your key will be saved in Windows Credential Manager." : L"保存后密钥将由 Windows 凭据管理器保管。");
    else if (stored)
    {
        hint = temporary ? (english ? L"Available until Outman closes." : L"凭据仅本次运行有效。")
                         : (english ? L"Saved in Windows Credential Manager." : L"已保存在 Windows 凭据管理器。");
        if (rows.Size())
            hint += english ? L" Leave all credentials blank to reuse, or replace them together."
                            : L"全部留空沿用原凭据，替换时请一并填写密钥和请求头值。";
        else
            hint += english ? L" Leave blank to keep it, or enter a replacement."
                            : L"可直接查询或保存，输入新密钥即可替换。";
    }
    else if (editingProvider && savedKey != State::Missing)
        hint = english ? L"Connection settings changed. Enter credentials again."
                       : L"连接设置已变更，请重新填写凭据。";
    else if (editingProvider)
        hint = english ? L"No saved credentials found. Enter them to query or save."
                       : L"未找到已保存的凭据，请填写后再查询或保存。";
    else
        hint = english ? L"Keys and header values are stored in Windows Credential Manager."
                       : L"密钥和请求头值由 Windows 凭据管理器保存。";
    text(L"KeyPrivacy", hint);
}
void updateProviderFields()
{
    auto ep = trimmed(L"Endpoint");
    control<C::TextBox>(L"Model").PlaceholderText(
        protocolName() == L"responses" ? (english ? L"Enter a Responses model" : L"填写 Responses 模型名")
                                        : (english ? L"Enter a Claude model" : L"填写 Claude 模型名"));
    show(L"UseCodexModel", protocolName() == L"responses" && trimmed(L"Model").empty());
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
    show(L"AdvancedPanel", advanced);
    control<C::PasswordBox>(L"Secret").IsEnabled(!channelSaving && pick(L"AuthMode") != 4);
    button(L"PasteKey").IsEnabled(pick(L"AuthMode") != 4);
    if (pick(L"AuthMode") == 4)
        control<C::PasswordBox>(L"Secret").Password(L"");
    updateKeyHint();
    control<C::FontIcon>(L"ExpandGlyph").Glyph(advanced ? L"\xE70D" : L"\xE76C");
}
void loadOptions()
{
    show(L"LocalModelHint", false);
    auto options = editingProvider && editingProvider.HasKey(L"options")
                       ? editingProvider.GetNamedObject(L"options")
                       : JsonObject();
    auto supported = providerProtocols(editingProvider);
    if (!editingProvider)
        supported = {L"anthropic", L"responses"};
    control<C::CheckBox>(L"SupportsClaude").IsChecked(
        std::find(supported.begin(), supported.end(), L"anthropic") != supported.end());
    control<C::CheckBox>(L"SupportsCodex").IsChecked(
        std::find(supported.begin(), supported.end(), L"responses") != supported.end());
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
JsonObject readOptions(bool validate = true)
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
        if (name.empty() || name.find(L',') != name.npos)
        {
            if (validate)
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
bool matchesModelProtocol(int kind)
{
    auto supported = selectedProtocols();
    return !kind || (kind == 3 && std::find(supported.begin(), supported.end(), L"responses") != supported.end()) ||
           (kind == 1 && std::find(supported.begin(), supported.end(), L"anthropic") != supported.end());
}
bool savedRoute(JsonObject const &options)
{
    return editingProvider && options && editingId == get(editingProvider, L"id") &&
           trimmed(L"Endpoint") == get(editingProvider, L"base") &&
           selectedProtocols() == providerProtocols(editingProvider) && sameOptions(options);
}
bool blankCredentials()
{
    if (!control<C::PasswordBox>(L"Secret").Password().empty())
        return false;
    for (auto child : stack(L"HeaderRows").Children())
        if (!child.as<C::Grid>().Children().GetAt(1).as<C::PasswordBox>().Password().empty())
            return false;
    return true;
}
// Keep stored secrets out of XAML. A blank form can reuse the original bundle
// only for the exact saved route, authentication mode and header layout.
std::shared_ptr<CredentialStore::SessionKey> providerSecret(JsonObject const &options, bool &reuse)
{
    auto result = std::make_shared<CredentialStore::SessionKey>();
    reuse = savedRoute(options) && blankCredentials();
    if (reuse && (pick(L"AuthMode") != 4 || !get(options, L"headerNames").empty()))
    {
        result->value = CredentialStore::read(CredentialStore::target(editingProvider), !isolatedProfile);
        if (!result->value.empty())
            return result;
        savedKey = CredentialStore::State::Missing;
        updateProviderFields();
    }
    auto rows = stack(L"HeaderRows").Children();
    for (auto child : rows)
        if (child.as<C::Grid>().Children().GetAt(1).as<C::PasswordBox>().Password().empty())
        {
            channelIssue(L"INVALID_HEADER");
            return nullptr;
        }
    if (pick(L"AuthMode") != 4)
    {
        result->value = control<C::PasswordBox>(L"Secret").Password();
        if (result->value.find_first_not_of(L" \t\r\n") == wstring::npos)
        {
            channelIssue(L"key", L"Secret");
            return nullptr;
        }
    }
    if (rows.Size())
    {
        JsonArray parts;
        parts.Append(JsonValue::CreateStringValue(result->value));
        for (auto child : rows)
            parts.Append(JsonValue::CreateStringValue(
                child.as<C::Grid>().Children().GetAt(1).as<C::PasswordBox>().Password()));
        result->clear();
        result->value = parts.Stringify();
    }
    return result;
}
wstring inspectionError(wstring const &code, bool noKey)
{
    if (code == L"INVALID_KEY" && noKey)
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
}
std::set<wstring> refreshingModels;
std::set<wstring> attemptedLists;
wstring modelListId(JsonObject const &provider)
{
    return get(provider, L"id") + L"/" + std::to_wstring((int)provider.GetNamedNumber(L"version"));
}
bool modelListPending()
{
    int index = pick(L"ComposerChannel");
    return index > 0 && index <= (int)channels.Size() &&
           refreshingModels.contains(modelListId(channels.GetAt(index - 1).GetObject()));
}
JsonObject syncModels(std::shared_ptr<ServiceHost> const &api, JsonObject const &provider, JsonObject const &result)
{
    if (!provider || !result || !result.HasKey(L"models") || !result.GetNamedArray(L"models").Size() ||
        !get(result, L"modelError").empty())
        return nullptr;
    try
    {
        JsonObject body;
        version(body, provider.GetNamedNumber(L"version"));
        body.SetNamedValue(L"models", result.GetNamedArray(L"models"));
        return api->call(L"providers/" + get(provider, L"id"), body).GetNamedObject(L"provider");
    }
    catch (hresult_error const &) { return nullptr; }
}
void applyModelList(JsonObject const &updated)
{
    if (!updated)
        return;
    auto id = modelListId(updated);
    for (uint32_t i = 0; i < channels.Size(); ++i)
    {
        if (modelListId(channels.GetAt(i).GetObject()) != id)
            continue;
        channels.SetAt(i, updated);
        if (editingProvider && modelListId(editingProvider) == id)
            editingProvider = updated;
        if (pick(L"ComposerChannel") == int(i + 1))
        {
            text(L"ModelFeedback", L"");
            show(L"ModelFeedback", false);
            auto box = control<C::ComboBox>(L"ComposerModel");
            auto previous = box.Text();
            if (box.IsDropDownOpen())
            {
                // Avoid closing the open popup while the first lookup completes.
                std::set<wstring> seen;
                for (auto item : box.Items())
                    seen.insert(wstring(unbox_value<hstring>(item)));
                for (auto model : updated.GetNamedArray(L"models"))
                    if (seen.insert(wstring(model.GetString())).second)
                        box.Items().Append(box_value(model.GetString()));
            }
            else
            {
                // Transient empty/default values must not reset reasoning or fast mode.
                updatingRoute = true;
                loadModels(i + 1);
                restoreModel(previous);
                updatingRoute = false;
            }
        }
        drawProviders();
        return;
    }
}
void modelFeedback(wstring const &message)
{
    text(L"ModelFeedback", message);
    fitComposer();
}
void refreshModelList(bool automatic)
{
    int index = pick(L"ComposerChannel");
    if (!editableRoute() || demo || modelListPending() || channelSaving || channelEditing ||
        index <= 0 || index > (int)channels.Size())
        return;
    auto provider = channels.GetAt(index - 1).GetObject();
    auto id = modelListId(provider);
    if (automatic && (attemptedLists.contains(id) ||
        (provider.HasKey(L"models") && provider.GetNamedArray(L"models").Size())))
        return;
    attemptedLists.insert(id);
    JsonObject profile, frame;
    auto options = provider.HasKey(L"options") ? JsonObject::Parse(provider.GetNamedObject(L"options").Stringify())
                                              : JsonObject();
    // Model discovery never opts the user into additional usage or balance calls.
    field(options, L"balance", L"off");
    field(options, L"quota", L"off");
    bool noKey = get(options, L"auth") == L"none";
    if (!noKey || !get(options, L"headerNames").empty())
    {
        CredentialStore::SessionKey secret;
        secret.value = CredentialStore::read(CredentialStore::target(provider), !isolatedProfile);
        if (secret.value.empty())
            return modelFeedback(english ? L"Add credentials in Settings → Providers."
                                         : L"未找到凭据，请在设置 → 模型服务商中编辑该渠道。");
        field(frame, L"key", secret.value);
    }
    else
        field(frame, L"key", L"");
    field(profile, L"base", get(provider, L"base"));
    field(profile, L"protocol", get(provider, L"protocol"));
    field(profile, L"kind", get(provider, L"protocol"));
    profile.SetNamedValue(L"options", options);
    frame.SetNamedValue(L"inspect", profile);
    auto owner = draftKey();
    refreshingModels.insert(id);
    modelFeedback(english ? L"Loading models…" : L"正在获取模型列表…");
    auto api = service;
    auto generation = connectionGeneration;
    auto q = queue;
    std::thread([=, this] {
        init_apartment();
        auto result = api->inspect(frame);
        auto updated = syncModels(api, provider, result);
        q.TryEnqueue([=, this] {
            if (api != service || generation != connectionGeneration)
                return;
            refreshingModels.erase(id);
            fitComposer();
            applyModelList(updated);
            if (draftKey() != owner || pick(L"ComposerChannel") != index || index > (int)channels.Size() ||
                modelListId(channels.GetAt(index - 1).GetObject()) != id)
                return;
            if (updated)
                return modelFeedback((english ? L"Models updated · "s : L"已更新模型 · "s) +
                                     std::to_wstring(updated.GetNamedArray(L"models").Size()));
            auto error = result ? get(result, L"modelError") : L"LOCAL_SERVICE"s;
            modelFeedback(!error.empty() ? inspectionError(error, noKey)
                : result.GetNamedArray(L"models", JsonArray()).Size()
                    ? (english ? L"Could not save the model list. Refresh to retry." : L"模型列表保存失败，请重新刷新。")
                    : (english ? L"No models returned. Enter an ID manually." : L"未返回模型，可手动输入模型 ID。"));
        });
    }).detach();
}
void inspectProvider()
{
    if (!ready || demo || checkingProvider || channelSaving || !channelEditing)
        return;
    channelIssue(L"");
    auto config = readOptions();
    if (!config)
        return;
    bool reuse = false;
    auto secret = providerSecret(config, reuse);
    if (!secret)
        return;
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
    field(frame, L"key", secret->value);
    invalidateInspection();
    checkingProvider = true;
    button(L"AddChannel").IsEnabled(false);
    button(L"CheckProvider").IsEnabled(false);
    text(L"InspectResult", english ? L"Reading provider metadata…" : L"正在读取模型和用量信息…");
    show(L"InspectResult", true);
    control<C::TextBlock>(L"InspectResult").StartBringIntoView();
    auto rev = inspectionRevision;
    bool matching = matchesModelProtocol(k);
    JsonObject destination = reuse && matching ? editingProvider : nullptr;
    auto api = service;
    auto q = queue;
    std::thread([=, this] {
        init_apartment();
        auto result = api->inspect(frame);
        auto updated = syncModels(api, destination, result);
        q.TryEnqueue([=, this] {
            if (api != service || !ready)
                return;
            applyModelList(updated);
            if (rev != inspectionRevision || !channelEditing)
                return;
            checkingProvider = false;
            button(L"AddChannel").IsEnabled(ready && !channelSaving);
            button(L"CheckProvider").IsEnabled(ready && !channelSaving);
            auto reason = [this](wstring const &code) { return inspectionError(code, pick(L"AuthMode") == 4); };
            auto count = result ? result.GetNamedArray(L"models", JsonArray()).Size() : 0;
            auto err = result ? get(result, L"modelError") : L"LOCAL_SERVICE"s;
            modelsConfirmed = err.empty() && count > 0;
            if (modelsConfirmed)
            {
                detectedModels.clear();
                for (auto v : result.GetNamedArray(L"models"))
                    detectedModels.emplace_back(v.GetString());
            }
            drawModelTags();
            updateKeyHint();
            wstring summary;
            if (err == L"FORBIDDEN" || err == L"UNSUPPORTED" || (err.empty() && !count))
            {
                summary = err == L"FORBIDDEN" ? (english ? L"Model list request denied (403)." : L"模型列表请求被拒绝（403）。")
                                              : (english ? L"No model list available." : L"未获取到模型列表。");
                summary += english ? L" You can still save this provider."
                                   : L"尚未验证对话权限，仍可保存渠道。";
            }
            else if (err.empty())
            {
                summary = (english ? L"Models returned · "s : L"已获取模型 · "s) + std::to_wstring(count);
                if (updated)
                    summary += english ? L" · Synced to new chats" : L" · 已同步至新会话";
                else if (!matching)
                    summary += english ? L" · Different protocol, preview only" : L" · 与渠道协议不同，仅供预览";
                else
                    summary += english ? L" · Save to use in new chats" : L" · 保存渠道后可在新会话选择";
            }
            else
                summary = (english ? L"Model list · "s : L"模型列表 · "s) + reason(err);
            if (result)
                for (auto key : {L"balance"s, L"quota"s})
                {
                    auto v = get(result, hstring(key)), e = get(result, hstring(key + L"Error"));
                    if (key == L"quota" && (!v.empty() || !e.empty()))
                    {
                        SYSTEMTIME now{};
                        GetLocalTime(&now);
                        wchar_t when[32]{};
                        swprintf_s(when, L"%02u/%02u %02u:%02u", now.wMonth, now.wDay, now.wHour, now.wMinute);
                        quotaSnapshot = e.empty() ? v : L""s;
                        quotaChecked = trimmed(L"ChannelName").substr(0, 40) + L"  " + when;
                    }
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
        control<C::CheckBox>(L"SupportsClaude").IsChecked(protocol != L"responses");
        control<C::CheckBox>(L"SupportsCodex").IsChecked(protocol != L"anthropic");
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
        updateKeyHint();
    });
    on(L"CheckProvider", [this] { inspectProvider(); });
    on(L"RefreshModels", [this] { refreshModelList(false); });
    control<C::ComboBox>(L"ComposerModel").DropDownOpened([this](auto &&, auto &&) { refreshModelList(true); });
    on(L"UseCodexModel", [this] {
        if (!channelEditing || channelSaving || !control<C::CheckBox>(L"SupportsCodex").IsChecked().Value() ||
            !trimmed(L"Model").empty())
            return;
        auto url = trimmed(L"ResponsesUrl");
        if (url.empty())
            url = trimmed(L"Endpoint");
        auto model = localCodexModel(url);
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
    control<C::TextBox>(L"ChannelName").TextChanged([this](auto &&, auto &&) { updateSaveLabel(); });
    control<C::TextBox>(L"Model").TextChanged([this](auto &&, auto &&) {
        drawModelTags();
        show(L"LocalModelHint", false);
        show(L"UseCodexModel", protocolName() == L"responses" && trimmed(L"Model").empty());
    });
    auto changed = [this](auto &&, auto &&) {
        show(L"LocalModelHint", false);
        invalidateInspection();
        updateProviderFields();
    };
    for (auto &opt : providerOptions)
    {
        if (opt.values.empty())
            control<C::TextBox>(opt.controlId).TextChanging(changed);
        else
            control<C::ComboBox>(opt.controlId).SelectionChanged(changed);
    }
    control<C::TextBox>(L"Endpoint").TextChanging([this](auto &&, auto &&) {
        control<C::PasswordBox>(L"Secret").Password(L"");
        clearHeaderSecrets();
    });
    control<C::TextBox>(L"Endpoint").TextChanging(changed);
    control<C::PasswordBox>(L"Secret").PasswordChanging([this](auto &&, auto &&) {
        invalidateInspection();
        if (channelError == L"key")
            channelIssue(L"");
    });
    auto protocolChanged = [this](auto &&, auto &&) {
        show(L"LocalModelHint", false);
        invalidateInspection();
        updateProviderFields();
        channelControls();
    };
    control<C::CheckBox>(L"SupportsClaude").Click(protocolChanged);
    control<C::CheckBox>(L"SupportsCodex").Click(protocolChanged);
    control<C::ComboBox>(L"InspectProtocol").SelectionChanged(changed);
    on(L"MoreModels", [this] {
        expandedModels = !expandedModels;
        drawModelTags();
    });
    stack(L"ModelTags").SizeChanged([this](auto &&, auto &&) {
        if (!detectedModels.empty() && modelTagsWidth != int(stack(L"ModelTags").ActualWidth()))
            drawModelTags();
    });
}
