// This editor owns one provider ID until cancelled. A lost reply must never
// cause a second provider to be created when the user retries.
bool channelSaving = false, channelEditing = false, channelTemporary = false;
bool testingChat = false;
void testSelectedChat()
{
    auto i = control<C::ComboBox>(L"Channel").SelectedIndex();
    if (demo || testingChat || channelEditing || !ready || i <= 0 || i > (int)channels.Size())
        return;
    auto p = channels.GetAt(i - 1).GetObject();
    auto api = service;
    if (!responseTest::confirm(hwnd, p, english) || api != service || !ready ||
        i != control<C::ComboBox>(L"Channel").SelectedIndex() || i > (int)channels.Size() ||
        channels.GetAt(i - 1).GetObject().Stringify() != p.Stringify())
        return;
    testingChat = true;
    channelControls();
    show(L"ChannelFeedback", false);
    show(L"TestChatResult", true);
    text(L"TestChatResult", english ? L"Waiting for a reply…" : L"正在等待模型回复…");
    auto q = queue;
    std::thread([=, this] {
        init_apartment();
        auto index = responseTest::index(responseTest::send(api, p, !isolatedProfile));
        q.TryEnqueue([=, this] {
            testingChat = false;
            channelControls();
            auto selectedIndex = control<C::ComboBox>(L"Channel").SelectedIndex();
            if (api != service || selectedIndex != i || i > (int)channels.Size() ||
                get(channels.GetAt(i - 1).GetObject(), L"id") != get(p, L"id"))
                return;
            auto &result = responseTest::outcomes[index];
            text(L"TestChatResult", english ? result.en : result.zh);
            show(L"TestChatResult", true);
        });
    }).detach();
}
wstring editingId, channelError, presetName;
JsonObject editingProvider{nullptr};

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
        {L"model", {L"请填写模型名称。", L"Enter a model name."}},
        {L"key", {L"请填写 API 密钥。", L"Enter the API key."}},
        {L"INVALID_ENDPOINT",
         {L"请填写 HTTPS 地址，不含账号、参数或片段。本机测试可用 http://127.0.0.1。",
          L"Use HTTPS without credentials, query or fragment. Local tests can use http://127.0.0.1."}},
        {L"interrupted",
         {L"连接中断，已保留表单。重新连接后请再次输入密钥。",
          L"Your draft is intact. Reconnect and re-enter the key."}},
        {L"CHANNEL_IN_USE",
         {L"已有任务使用该渠道。如需更改配置，请添加新渠道。",
          L"Existing tasks use this channel. Add a new channel to change its settings."}},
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
bool protocolConfirmed()
{
    return presetName.empty() || control<C::CheckBox>(L"ConfirmProtocol").IsChecked().Value();
}
void channelControls()
{
    auto combo = control<C::ComboBox>(L"Channel");
    combo.IsEnabled(ready && !testingChat);
    auto selectedIndex = combo.SelectedIndex();
    show(L"TestChatPanel", !demo && !channelEditing && selectedIndex > 0 && selectedIndex <= (int)channels.Size() &&
                              get(channels.GetAt(selectedIndex - 1).GetObject(), L"protocol") == L"responses");
    button(L"TestChat").IsEnabled(ready && !testingChat);
    stack(L"CatalogCards").IsHitTestVisible(!channelEditing && ready && !testingChat);
    show(L"CatalogSection", !demo);
    show(L"ChannelChoice", true);
    show(L"NewChannel", !channelEditing);
    show(L"EditChannel", !channelEditing && combo.SelectedIndex() > 0);
    button(L"EditChannel").IsEnabled(ready && !testingChat);
    button(L"NewChannel").IsEnabled(ready && !testingChat);
    show(L"ChannelEditor", channelEditing);
    show(L"ProviderOverlay", channelEditing && pref == L"Pref4");
    stack(L"ProviderSection").IsHitTestVisible(!channelEditing);
    control<C::ScrollViewer>(L"Settings").IsEnabled(pref != L"Pref4" || !channelEditing);
    button(L"CheckProvider").IsEnabled(ready && !checkingProvider && !channelSaving);
    text(L"EditorHeading", editingProvider ? (english ? L"Edit provider" : L"编辑服务商")
                                           : (english ? L"Add provider" : L"添加服务商"));
    updateProviderFields();
    button(L"AddChannel").IsEnabled(channelEditing && !channelSaving && ready && protocolConfirmed());
    text(L"ChannelTitle", editingProvider ? (english ? L"Edit channel" : L"编辑渠道")
                                          : (english ? L"Custom endpoint" : L"本机反代或自定义地址"));
    show(L"ConfirmProtocol", !presetName.empty());
    if (!presetName.empty())
    {
        text(L"ChannelTitle", presetName);
        control<C::CheckBox>(L"ConfirmProtocol")
            .Content(
                box_value(hstring((english ? L"Verified support for "s : L"已确认此地址支持 "s) +
                                  (pick(L"ChannelProtocol") ? L"OpenAI Responses" : L"Anthropic Messages"))));
    }
    text(L"ChannelFeedback",
         channelTemporary
             ? (english ? L"Channel selected. The key is available only until you close this app."
                        : L"渠道已选中，密钥仅在本次运行中可用。")
             : (english ? L"Channel saved and selected." : L"渠道已保存并选中。"));
    button(L"AddChannel")
        .Content(box_value(hstring(channelSaving     ? (english ? L"Saving…" : L"保存中…")
                                   : editingProvider ? (english ? L"Save" : L"保存")
                                                     : (english ? L"Add" : L"添加"))));
    channelIssue(channelError);
}
void channelBusy(bool saving)
{
    channelSaving = saving;
    control<C::ScrollViewer>(L"ChannelScroll").IsEnabled(!saving);
    button(L"CloseChannel").IsEnabled(!saving);
    for (auto id : {L"ChannelName", L"Model", L"Endpoint", L"Secret", L"ConfirmProtocol", L"CancelChannel"})
        control<C::Control>(id).IsEnabled(!saving);
    auto save = button(L"AddChannel");
    save.Content(box_value(saving ? hstring(english ? L"Saving…" : L"保存中…")
                                  : X::Automation::AutomationProperties::GetName(save)));
    channelControls();
}
void channelForm(bool open, bool edit = false)
{
    auto index = control<C::ComboBox>(L"Channel").SelectedIndex();
    if (edit && (index <= 0 || index > (int)channels.Size()))
        return;
    editingProvider = edit ? channels.GetAt(index - 1).GetObject() : nullptr;
    editingId = edit ? get(editingProvider, L"id") : open ? randomHex() : L""s;
    presetName.clear();
    show(L"ImportPanel", false);
    control<C::TextBox>(L"ImportLink").Text(L"");
    control<C::CheckBox>(L"ConfirmProtocol").IsChecked(false);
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
void acceptChannel(JsonObject provider)
{
    auto previousTarget = editingProvider ? CredentialStore::target(editingProvider) : L""s;
    auto box = control<C::PasswordBox>(L"Secret");
    invalidateInspection();
    auto target = CredentialStore::target(provider);
    auto secret = providerSecret();
    channelTemporary = !secret.empty() && !CredentialStore::save(target, std::move(secret), !isolatedProfile);
    if (!previousTarget.empty() && previousTarget != target)
        CredentialStore::forgetSessionKey(previousTarget);
    box.Password(L"");
    uint32_t i = 0;
    while (i < channels.Size() && get(channels.GetAt(i).GetObject(), L"id") != editingId)
        ++i;
    if (i == channels.Size())
        channels.Append(provider);
    else
        channels.SetAt(i, provider);
    loadChannels(channels);
    control<C::ComboBox>(L"Channel").SelectedIndex(i + 1);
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
    if (!ready || demo || channelSaving || !channelEditing || !protocolConfirmed())
        return;
    auto name = trimmed(L"ChannelName"), model = trimmed(L"Model"), endpoint = trimmed(L"Endpoint");
    if (name.empty())
        return channelIssue(L"name", L"ChannelName");
    if (model.empty())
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
    if (pick(L"AuthMode") != 4 && providerSecret().empty())
        return channelIssue(L"key", L"Secret");
    auto protocol = protocolName();
    invalidateInspection();

    channelIssue(L"");
    // Rotating just the key must not invalidate tasks pinned to this version.
    if (editingProvider && name == get(editingProvider, L"name") && model == get(editingProvider, L"model") &&
        endpoint == get(editingProvider, L"base") && get(editingProvider, L"protocol") == protocol &&
        sameOptions(options))
        return acceptChannel(editingProvider);
    channelBusy(true);
    auto api = service;
    auto generation = connectionGeneration;
    auto id = editingId;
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
            field(body, L"name", name);
            field(body, L"base", endpoint);
            field(body, L"model", model);
            field(body, L"protocol", protocol);
            body.SetNamedValue(L"options", options);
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
                acceptChannel(saved);
            else
                channelIssue(error.empty() ? L"failed" : error,
                             error == L"INVALID_ENDPOINT" ? L"Endpoint" : L"ChannelName");
        });
    }).detach();
}
