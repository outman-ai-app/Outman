static constexpr auto codeproxyEndpoint = L"https://codeproxy.dev/v1";
JsonArray catalogItems;
bool catalogLoading = false, catalogFailed = false;
int catalogColumns = 0;
int providerColumns()
{
    auto width = stack(L"CatalogCards").ActualWidth();
    return width >= 750 ? 3 : width >= 524 ? 2 : 1;
}
wstring presetId;
bool linkedProfile(JsonObject const &p, JsonObject const &card)
{
    return get(p, L"catalogId") == get(card, L"id") && get(p, L"base") == get(card, L"baseURL");
}
bool offerCodeProxy()
{
    for (auto entry : catalogItems)
    {
        auto card = entry.GetObject();
        if (get(card, L"id") != L"codeproxy" || get(card, L"baseURL") != codeproxyEndpoint ||
            get(card, L"category") != L"official")
            continue;
        for (auto saved : channels)
            if (linkedProfile(saved.GetObject(), card))
                return false;
        return true;
    }
    return false;
}
void editSavedChannel(wstring const &id)
{
    if (!ready || channelEditing || channelSaving)
        return;
    for (uint32_t i = 0; i < channels.Size(); ++i)
        if (get(channels.GetAt(i).GetObject(), L"id") == id)
            return channelForm(true, true, int(i + 1));
}
void addPreset(wstring const &name, wstring const &address, wstring const &id)
{
    if (!ready || channelEditing || channelSaving)
        return;
    channelForm(true);
    control<C::TextBox>(L"ChannelName").Text(name);
    control<C::TextBox>(L"Endpoint").Text(address);
    presetName = name;
    presetId = id;
    if (address == codeproxyEndpoint)
    {
        control<C::CheckBox>(L"SupportsClaude").IsChecked(false);
        control<C::CheckBox>(L"SupportsCodex").IsChecked(true);
    }
    channelControls();
    control<C::PasswordBox>(L"Secret").Focus(X::FocusState::Keyboard);
    revealChannel();
}
C::Button providerCard(JsonObject item)
{
    auto name = get(item, L"name"), address = get(item, L"baseURL");
    auto id = get(item, L"id");
    bool saved = get(item, L"category") == L"saved";
    std::vector<JsonObject> matches;
    if (!saved)
    {
        for (auto value : channels)
            if (linkedProfile(value.GetObject(), item))
                matches.push_back(value.GetObject());
    }
    auto target = saved ? id : matches.size() == 1 ? get(matches.front(), L"id") : L""s;
    auto card = tile((saved ? L"EditSaved_" : L"Provider_") + id, name, L"",
                     [this, target, name, address, id, multiple = matches.size() > 1] {
        if (!target.empty())
            editSavedChannel(target);
        else if (!multiple)
            addPreset(name, address, id);
    });
    if (matches.size() > 1)
    {
        C::MenuFlyout menu;
        for (auto const &profile : matches)
        {
            C::MenuFlyoutItem option;
            auto supported = providerProtocols(profile);
            auto agentName = supported.size() > 1
                                 ? L"Codex + Claude Code"s
                                 : get(profile, L"protocol") == L"responses" ? L"Codex"s : L"Claude Code"s;
            option.Text(get(profile, L"name") + L" · " + agentName + L" · " + get(profile, L"model"));
            option.Click([this, key = get(profile, L"id")](auto &&, auto &&) { editSavedChannel(key); });
            menu.Items().Append(option);
        }
        card.Flyout(menu);
    }
    card.Style(button(L"NewChannel").Style());
    card.ClearValue(C::Control::BackgroundProperty());
    card.ClearValue(C::Control::BorderBrushProperty());
    card.Padding({13, 12, 13, 12});
    card.MinHeight(72);
    C::Grid row;
    row.ColumnSpacing(10);
    C::ColumnDefinition first;
    first.Width({1, X::GridUnitType::Auto});
    row.ColumnDefinitions().Append(first);
    row.ColumnDefinitions().Append(C::ColumnDefinition());
    C::Border logo;
    logo.Width(40);
    logo.Height(40);
    logo.CornerRadius({10, 10, 10, 10});
    bool codeproxy = (!saved && id == L"codeproxy") && address == codeproxyEndpoint;
    if (codeproxy)
    {
        C::Image image;
        image.Source(control<C::Image>(L"ChannelLogo").Source());
        logo.Background(control<C::Border>(L"ChannelMark").Background());
        logo.Child(image);
    }
    else
    {
        logo.Background(control<C::Border>(L"ProviderMark").Background());
        auto letters = get(item, L"icon");
        auto label = note(letters.empty() ? L"+" : letters, 14);
        label.Foreground(tone(L"ProviderInk"));
        label.FontWeight(control<C::TextBlock>(L"Title").FontWeight());
        label.HorizontalAlignment(X::HorizontalAlignment::Center);
        label.VerticalAlignment(X::VerticalAlignment::Center);
        C::Viewbox fit;
        fit.StretchDirection(C::StretchDirection::DownOnly);
        fit.Margin({4, 4, 4, 4});
        fit.Child(label);
        logo.Child(fit);
    }
    row.Children().Append(logo);
    C::StackPanel copy;
    copy.VerticalAlignment(X::VerticalAlignment::Center);
    copy.Spacing(4);
    auto line = [](C::TextBlock v) {
        v.TextWrapping(X::TextWrapping::NoWrap);
        v.TextTrimming(X::TextTrimming::CharacterEllipsis);
        return v;
    };
    C::Grid top;
    top.ColumnDefinitions().Append(C::ColumnDefinition());
    top.Children().Append(line(note(name, 15)));
    auto badge = get(item, L"badge");
    if (badge.empty())
        badge = codeproxy ? (english ? L"Pay as you go" : L"支持按量付费")
                          : (english ? L"Quick setup" : L"一键预填");
    {
        C::ColumnDefinition last;
        last.Width({1, X::GridUnitType::Auto});
        top.ColumnDefinitions().Append(last);
        auto tag = line(note(badge, 12));
        tag.MaxWidth(94);
        tag.VerticalAlignment(X::VerticalAlignment::Center);
        tag.Foreground(tone(L"BlueBrush"));
        C::Border pill;
        pill.Background(control<C::Border>(L"ActiveBrush").Background());
        pill.Padding({7, 2, 7, 2});
        pill.Margin({6, 0, 0, 0});
        pill.CornerRadius({6, 6, 6, 6});
        pill.VerticalAlignment(X::VerticalAlignment::Top);
        pill.Child(tag);
        C::Grid::SetColumn(pill, 1);
        top.Children().Append(pill);
    }
    copy.Children().Append(top);
    auto description = get(item, L"description");
    if (description.empty())
        description = codeproxy ? (english ? L"One API for GPT and Claude"s : L"统一接入 GPT 和 Claude 模型"s)
                                : (english ? L"Model API at "s : L"模型接入服务  ·  "s) +
                                      address.substr(8, address.find(L'/', 8) - 8);
    if (!matches.empty())
    {
        description += english ? L"  ·  Edit" : L"  ·  编辑";
        if (matches.size() == 1 && get(matches.front(), L"name") != name)
            description += L" " + get(matches.front(), L"name");
    }
    auto summary = note(description, 13, true);
    summary.MaxLines(2);
    summary.TextTrimming(X::TextTrimming::CharacterEllipsis);
    copy.Children().Append(summary);
    C::Grid::SetColumn(copy, 1);
    row.Children().Append(copy);
    card.Content(row);
    auto hint = name + L" · " + address;
    if (matches.size() == 1)
        hint = (english ? L"Edit "s : L"编辑 "s) + get(matches.front(), L"name");
    X::Automation::AutomationProperties::SetName(card, saved ? (english ? L"Edit "s : L"编辑 "s) + name : hint);
    X::Automation::AutomationProperties::SetHelpText(card, description + L" · " + badge);
    C::ToolTipService::SetToolTip(card, box_value(hstring(hint + L"\n" + description + L" · " + badge)));
    return card;
}
void drawProviders()
{
    show(L"CatalogSection", !demo);
    if (pref != L"Pref4")
        return;
    text(L"CatalogTitle", english ? L"Model providers" : L"模型服务商");
    text(L"CatalogSubtitle",
         demo ? (english ? L"Start in local mode to set up providers." : L"在本机模式下可添加和管理服务商。")
         : channelEditing ? (english ? L"Check the API address before entering your key."
                                     : L"填写密钥前，请先核对服务商的接口地址。")
                          : (english ? L"Choose a provider for Codex or Claude Code."
                                     : L"为 Codex 或 Claude Code 选择服务商，也可以添加自定义接口。"));
    if (demo || channelEditing)
        return;
    auto refresh = button(L"ReloadProviders");
    refresh.IsEnabled(ready && !catalogLoading);
    text(L"CatalogHint", catalogFailed          ? (english ? L"Cannot load providers. Refresh to retry."
                                                           : L"目录读取失败，请刷新重试。")
                         : catalogLoading       ? (english ? L"Loading…" : L"正在读取目录…")
                         : !catalogItems.Size() ? (english ? L"No providers available. Add a custom provider."
                                                           : L"暂无可用服务商，可手动添加服务商。")
                                                : L"");
    show(L"CatalogHint", catalogFailed || catalogLoading || !catalogItems.Size());
    auto query = allProviders ? trimmed(L"ProviderSearch") : L""s;
    auto matches = [&](JsonObject item) {
        auto value = get(item, L"name") + L" " + get(item, L"baseURL");
        return query.empty() || StrStrIW(value.c_str(), query.c_str()) != nullptr;
    };
    show(L"ProviderSearch", allProviders);
    show(L"MissingProvider", pageSize > 0);
    JsonArray entries;
    for (auto value : catalogItems)
        entries.Append(value);
    for (auto value : channels)
    {
        auto p = value.GetObject();
        bool represented = false;
        for (auto entry : catalogItems)
            if (linkedProfile(p, entry.GetObject()) && get(entry.GetObject(), L"category") == L"official")
                represented = true;
        if (represented)
            continue;
        auto count = p.HasKey(L"models") ? p.GetNamedArray(L"models").Size() : 0;
        auto supported = providerProtocols(p);
        auto info = supported.size() > 1
                        ? L"Codex + Claude Code"s
                        : get(p, L"protocol") == L"responses" ? L"Codex"s : L"Claude Code"s;
        if (!get(p, L"model").empty())
            info += L" · " + get(p, L"model");
        if (count)
            info += L" · " + std::to_wstring(count) + (english ? L" models" : L" 个模型");
        JsonObject item;
        field(item, L"id", get(p, L"id"));
        field(item, L"name", get(p, L"name"));
        field(item, L"baseURL", get(p, L"base"));
        field(item, L"category", L"saved");
        field(item, L"icon", supported.size() > 1 ? L"AI" : get(p, L"protocol") == L"responses" ? L"CX" : L"CC");
        field(item, L"description", info);
        field(item, L"badge", english ? L"Edit" : L"编辑");
        entries.Append(item);
    }
    auto countText = std::to_wstring(entries.Size());
    button(L"AllProviders")
        .Content(box_value(hstring(allProviders
                                       ? (english ? L"Back"s : L"返回"s)
                                       : (english ? L"All · " + countText : L"全部 " + countText + L" 个"))));
    auto cards = stack(L"CatalogCards").Children();
    cards.Clear();
    catalogColumns = providerColumns();
    for (wstring group : {L"official", L"partner", L"common", L"coding", L"saved"})
    {
        int columns = (group == L"partner" || group == L"saved") && catalogColumns == 3 ? 2 : catalogColumns;
        int count = 0;
        for (auto value : entries)
            if (matches(value.GetObject()) && get(value.GetObject(), L"category") == group)
                ++count;
        if (!count)
            continue;
        columns = std::min(columns, count);
        C::Grid grid;
        grid.ColumnSpacing(16);
        grid.RowSpacing(8);
        for (int i = 0; i < columns; ++i)
            grid.ColumnDefinitions().Append(C::ColumnDefinition());
        int index = 0;
        for (auto value : entries)
        {
            auto item = value.GetObject();
            if (!matches(item) || get(item, L"category") != group)
                continue;
            auto card = providerCard(item);
            if (index % columns == 0)
                grid.RowDefinitions().Append(C::RowDefinition());
            C::Grid::SetColumn(card, index % columns);
            C::Grid::SetRow(card, index / columns);
            grid.Children().Append(card);
            ++index;
        }

        auto title = note(group == L"saved" ? (english ? L"Third-party providers" : L"第三方服务商")
                          : group == L"official" ? (english ? L"Outman official channels" : L"Outman 官方渠道")
                          : group == L"partner"  ? (english ? L"Partners" : L"合作伙伴")
                          : group == L"common" ? (english ? L"Common" : L"常用")
                                               : (english ? L"Coding plans" : L"编程套餐"),
                          15);
        title.Margin({0, cards.Size() ? 17. : 5., 0, 0});
        cards.Append(title);
        if (count == 1)
        {
            C::Grid single;
            C::ColumnDefinition lead;
            lead.MaxWidth(408);
            lead.Width({1, X::GridUnitType::Star});
            single.ColumnDefinitions().Append(lead);
            single.Children().Append(grid);
            cards.Append(single);
        }
        else
            cards.Append(grid);
    }
    if (!query.empty() && !cards.Size())
        cards.Append(note(english ? L"No results" : L"没有匹配的服务商", 14, true));
}
void reloadProviders()
{
    if (demo || !ready || catalogLoading)
        return;
    catalogLoading = true;
    catalogFailed = false;
    drawProviders();
    auto api = service;
    auto q = queue;
    auto generation = connectionGeneration;
    std::thread([=, this] {
        init_apartment();
        JsonArray items{nullptr};
        try
        {
            items = api->call(L"catalog").GetNamedArray(L"catalogs");
        }
        catch (hresult_error const &)
        {
        }
        q.TryEnqueue([=, this] {
            if (api != service || generation != connectionGeneration)
                return;
            catalogLoading = false;
            catalogFailed = !items;
            catalogItems = items ? items : JsonArray();
            syncSetupOption();
            drawProviders();
        });
    }).detach();
}
