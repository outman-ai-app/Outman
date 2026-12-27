// This editor owns one provider ID until cancelled. A lost reply must never
// cause a second provider to be created when the user retries.
bool channelSaving = false, channelEditing = false, channelTemporary = false;
wstring editingId, channelError, presetName;
JsonObject editingProvider{nullptr};
CredentialStore::State savedKey = CredentialStore::State::Missing;
void checkStoredKey()
{
    savedKey = editingProvider ? CredentialStore::state(CredentialStore::target(editingProvider), !isolatedProfile)
                               : CredentialStore::State::Missing;
}

void revealChannel()
{
    if (!channelEditing || page != L"Options" || pref != L"Pref4")
        return;
    control<C::ScrollViewer>(L"ChannelScroll").ChangeView(nullptr, 0., nullptr, true);
}
void channelIssue(wstring code, hstring focus = {})
{
    channelError = code;
    show(L"ChannelIssue", !code.empty() && code != L"INVALID_ENDPOINT");
    show(L"EndpointIssue", code == L"INVALID_ENDPOINT");
    if (code.empty())
        return;
    static const std::map<wstring, std::pair<wstring, wstring>> messages{
        {L"CROSS_ORIGIN",
         {L"所有接口必须与服务地址使用相同协议、域名和端口。",
          L"Use the same scheme, host and port for all endpoints."}},
        {L"INVALID_HEADER", {L"请求头缺少名称、值或使用了保留名称。", L"Check header names and values."}},
        {L"QUOTA_URL", {L"请填写套餐额度接口地址。", L"Enter a quota URL."}},
        {L"name", {L"请填写渠道名称。", L"Enter a channel name."}},
        {L"model", {L"请填写有效的模型 ID，最多 100 个字符。", L"Enter a valid model ID (up to 100 characters)."}},
        {L"key", {L"请填写 API 密钥。", L"Enter the API key."}},
        {L"INVALID_ENDPOINT",
         {L"请填写 HTTPS 地址，不含账号、参数或片段。本机测试可用 http://127.0.0.1。",
          L"Use HTTPS without credentials, query or fragment. Local tests can use http://127.0.0.1."}},
        {L"interrupted",
         {L"连接中断，已保留表单。未保存的密钥和请求头值已清空。",
          L"Draft kept. Unsaved keys and header values were cleared."}},
        {L"STALE_VERSION",
         {L"该渠道已更改。请取消编辑并重新打开渠道。",
          L"This channel changed. Cancel and reopen the editor."}}};
    auto it = messages.find(code);
    text(code == L"INVALID_ENDPOINT" ? L"EndpointIssue" : L"ChannelIssue",
         it == messages.end() ? (english ? L"Could not save. Check the settings and try again."
                                         : L"保存失败，请检查渠道配置后重试。")
                              : (english ? it->second.second : it->second.first));
    if (!focus.empty() && page == L"Options" && pref == L"Pref4")
    {
        control<C::Control>(focus).Focus(X::FocusState::Keyboard);
        control<X::FrameworkElement>(focus).StartBringIntoView();
    }
}
void updateSaveLabel()
{
    auto save = button(L"AddChannel");
    auto label = channelSaving ? (english ? L"Saving…"s : L"保存中…"s)
               : editingProvider ? (english ? L"Save changes"s : L"保存修改"s)
                                 : (english ? L"Add"s : L"添加"s);
    if (!channelSaving && !editingProvider && !presetName.empty() && trimmed(L"ChannelName") == presetName &&
        presetName.size() <= 12 && pageSize > 0)
        label += L" " + presetName;
    save.Content(box_value(hstring(label)));
    X::Automation::AutomationProperties::SetName(save, label);
    C::ToolTipService::SetToolTip(save, box_value(hstring(label)));
}
void channelControls()
{
    auto combo = control<C::ComboBox>(L"ComposerChannel");
    combo.IsEnabled(editableRoute());
    stack(L"CatalogCards").IsHitTestVisible(!channelEditing && ready);
    show(L"CatalogSection", !demo);
    show(L"NewChannel", !channelEditing);
    button(L"NewChannel").IsEnabled(ready);
    show(L"ChannelEditor", channelEditing);
    show(L"ProviderOverlay", channelEditing && pref == L"Pref4");
    stack(L"ProviderSection").IsHitTestVisible(!channelEditing);
    control<C::ScrollViewer>(L"Settings").IsEnabled(pref != L"Pref4" || !channelEditing);
    button(L"CheckProvider").IsEnabled(ready && !checkingProvider && !channelSaving);
    text(L"EditorHeading", editingProvider ? (english ? L"Edit provider" : L"编辑服务商")
                                           : (english ? L"Add provider" : L"添加服务商"));
    updateProviderFields();
    if (channelEditing && !detectedModels.empty())
        drawModelTags();
    button(L"AddChannel").IsEnabled(channelEditing && !channelSaving && !checkingProvider && ready);
    text(L"ChannelTitle", editingProvider ? get(editingProvider, L"name")
                          : !presetName.empty() ? presetName
                          : (english ? L"Custom endpoint"s : L"本机反代或自定义地址"s));
    text(L"ChannelFeedback",
         selected ? (channelTemporary ? (english ? L"Saved for new sessions. Key available until exit."
                                                  : L"渠道已保存，可在新会话中使用。密钥仅在本次运行中可用。")
                                      : (english ? L"Saved for new sessions. Current session unchanged."
                                                 : L"渠道已保存，可在新会话中使用。当前会话保持原设置。"))
         : channelTemporary
             ? (english ? L"Channel selected. The key is available only until you close this app."
                        : L"渠道已选中，密钥仅在本次运行中可用。")
             : (english ? L"Channel saved and selected." : L"渠道已保存并选中。"));
    updateSaveLabel();
    channelIssue(channelError);
}
void channelBusy(bool saving)
{
    channelSaving = saving;
    control<C::ScrollViewer>(L"ChannelScroll").IsEnabled(!saving);
    button(L"CloseChannel").IsEnabled(!saving);
    for (auto id : {L"ChannelName", L"Model", L"Endpoint", L"Secret", L"CancelChannel"})
        control<C::Control>(id).IsEnabled(!saving);
    channelControls();
}
void channelForm(bool open, bool edit = false, int requested = 0)
{
    auto index = requested ? requested : control<C::ComboBox>(L"ComposerChannel").SelectedIndex();
    if (edit && (index <= 0 || index > (int)channels.Size()))
        return;
    editingProvider = edit ? channels.GetAt(index - 1).GetObject() : nullptr;
    text(L"ChannelProtocolsLabel", english ? L"Supported API interfaces" : L"支持的接口协议");
    checkStoredKey();
    editingId = edit ? get(editingProvider, L"id") : open ? randomHex() : L""s;
    presetName.clear();
    presetId.clear();
    show(L"ImportPanel", false);
    control<C::TextBox>(L"ImportLink").Text(L"");
    channelEditing = open;
    channelError.clear();
    show(L"ChannelFeedback", false);
    control<C::PasswordBox>(L"Secret").Password(L"");
    auto fill = [&](hstring id, hstring property) {
        control<C::TextBox>(id).Text(edit ? get(editingProvider, property) : L""s);
    };
    fill(L"ChannelName", L"name");
    fill(L"Model", L"model");
    fill(L"Endpoint", L"base");
    loadOptions();
    channelControls();
    drawProviders();
    if (page != L"Options" || pref != L"Pref4")
        return;
    if (open)
    {
        control<C::TextBox>(L"ChannelName").Focus(X::FocusState::Keyboard);
        revealChannel();
    }
    else
        button(L"NewChannel").Focus(X::FocusState::Programmatic);
}
void acceptChannel(JsonObject provider, std::shared_ptr<CredentialStore::SessionKey> const &secret, bool reuse)
{
    auto previousTarget = editingProvider ? CredentialStore::target(editingProvider) : L""s;
    auto box = control<C::PasswordBox>(L"Secret");
    invalidateInspection();
    auto target = CredentialStore::target(provider);
    attemptedLists.erase(modelListId(provider));
    if (reuse && previousTarget == target)
        channelTemporary = savedKey == CredentialStore::State::Session;
    else
        channelTemporary = !secret->value.empty() && !CredentialStore::save(target, std::move(secret->value), !isolatedProfile);
    // Earlier versions may still be used by existing tasks. Session keys expire at exit.
    box.Password(L"");
    rememberRoute();
    uint32_t i = 0;
    while (i < channels.Size() && get(channels.GetAt(i).GetObject(), L"id") != editingId)
        ++i;
    if (i == channels.Size())
        channels.Append(provider);
    else
        channels.SetAt(i, provider);
    loadChannels(channels);
    if (!selected)
        control<C::ComboBox>(L"ComposerChannel").SelectedIndex(i + 1);
    else if (!draftRoutes.contains(L"new/" + activeProjectId()))
        draftRoutes[L"new/" + activeProjectId()] = {get(provider, L"id"), get(provider, L"model"), provider.GetNamedNumber(L"version")};
    channelForm(false);
    show(L"ChannelFeedback", true);
    if (page == L"Options" && pref == L"Pref4")
        control<C::TextBlock>(L"ChannelFeedback").StartBringIntoView();
}
bool sameOptions(JsonObject options)
{
    auto old = editingProvider.HasKey(L"options") ? editingProvider.GetNamedObject(L"options") : JsonObject();
    for (auto &opt : providerOptions)
    {
        auto before = get(old, opt.key);
        if (before.empty() && !opt.values.empty())
            before = opt.values.front();
        if (before != get(options, opt.key))
            return false;
    }
    return get(old, L"headerNames") == get(options, L"headerNames");
}
void saveChannel()
{
    if (!ready || demo || checkingProvider || channelSaving || !channelEditing)
        return;
    auto name = trimmed(L"ChannelName"), model = trimmed(L"Model"), endpoint = trimmed(L"Endpoint");
    if (name.empty())
        return channelIssue(L"name", L"ChannelName");
    if (!model.empty() && !codexModel::valid(to_string(hstring(model))))
        return channelIssue(L"model", L"Model");
    if (endpoint.empty() || endpoint.find_first_of(L" \t\r\n?#\\") != endpoint.npos)
        return channelIssue(L"INVALID_ENDPOINT", L"Endpoint");
    try
    {
        winrt::Windows::Foundation::Uri uri{hstring(endpoint)};
        if (uri.Host().empty() || !uri.UserName().empty() || !uri.Password().empty() ||
            !(uri.SchemeName() == L"https" || (uri.SchemeName() == L"http" && uri.Host() == L"127.0.0.1")))
            return channelIssue(L"INVALID_ENDPOINT", L"Endpoint");
    }
    catch (hresult_error const &)
    {
        return channelIssue(L"INVALID_ENDPOINT", L"Endpoint");
    }
    auto options = readOptions();
    if (!options)
        return;
    bool reuse = false;
    auto secret = providerSecret(options, reuse);
    if (!secret)
        return;
    auto protocols = selectedProtocols();
    if (protocols.empty())
        return channelIssue(L"CHANNEL_UNAVAILABLE");
    auto protocol = protocolName();
    JsonArray suggestions;
    auto kind = pick(L"InspectProtocol");
    if (matchesModelProtocol(kind))
        for (auto const &modelId : detectedModels)
            suggestions.Append(JsonValue::CreateStringValue(modelId));
    if (reuse && !suggestions.Size() && editingProvider.HasKey(L"models"))
        suggestions = editingProvider.GetNamedArray(L"models");
    channelIssue(L"");
    // Rotating just the key must not invalidate tasks pinned to this version.
    bool unchanged = editingProvider && name == get(editingProvider, L"name") && model == get(editingProvider, L"model") &&
        endpoint == get(editingProvider, L"base") && providerProtocols(editingProvider) == protocols &&
        sameOptions(options);
    bool replaceList = suggestions.Size() || (unchanged && !reuse && editingProvider.HasKey(L"models"));
    if (unchanged && !replaceList)
        return acceptChannel(editingProvider, secret, reuse);
    channelBusy(true);
    auto api = service;
    auto generation = connectionGeneration;
    auto id = editingId;
    wstring catalogId;
    for (auto item : catalogItems)
        if (get(item.GetObject(), L"id") == presetId && get(item.GetObject(), L"baseURL") == endpoint)
            catalogId = presetId;
    auto revision = editingProvider ? editingProvider.GetNamedNumber(L"version") : 0;
    auto q = queue;
    std::thread([=, this] {
        init_apartment();
        JsonObject saved{nullptr};
        wstring error;
        try
        {
            JsonObject body;
            version(body, revision);
            if (replaceList)
                body.SetNamedValue(L"models", suggestions);
            if (!unchanged)
            {
                if (!catalogId.empty())
                    field(body, L"catalogId", catalogId);
                field(body, L"name", name);
                field(body, L"base", endpoint);
                field(body, L"model", model);
                field(body, L"protocol", protocol);
                body.SetNamedValue(L"protocols", protocolArray(protocols));
                body.SetNamedValue(L"options", options);
            }
            saved = api->call(L"providers/" + id, body).GetNamedObject(L"provider");
        }
        catch (hresult_error const &e)
        {
            error = e.message();
        }
        q.TryEnqueue([=, this] {
            if (generation != connectionGeneration || api != service || !ready)
                return;
            channelBusy(false);
            if (saved)
                acceptChannel(saved, secret, reuse);
            else
                channelIssue(error.empty() ? L"failed" : error,
                             error == L"INVALID_ENDPOINT" ? L"Endpoint" : L"ChannelName");
        });
    }).detach();
}
