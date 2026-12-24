static constexpr auto codeproxyEndpoint = L"https://codeproxy.dev/v1";
JsonArray catalogItems;
bool catalogLoading = false, catalogFailed = false;
int catalogColumns = 0;
int providerColumns()
{
    auto width = stack(L"CatalogCards").ActualWidth();
    return width >= 750 ? 3 : width >= 524 ? 2 : 1;
}
C::Button providerCard(JsonObject item)
{
    auto name = get(item, L"name"), address = get(item, L"baseURL");
    auto card = tile(L"Provider_" + get(item, L"id"), name, L"", [this, name, address] {
        if (!ready || channelEditing || channelSaving)
            return;
        channelForm(true);
        control<C::TextBox>(L"ChannelName").Text(name);
        control<C::TextBox>(L"Endpoint").Text(address);
        presetName = name;
        if (address == codeproxyEndpoint)
            control<C::ComboBox>(L"ChannelProtocol").SelectedIndex(1);
        channelControls();
        control<C::PasswordBox>(L"Secret").Focus(X::FocusState::Keyboard);
        revealChannel();
    });
    card.ClearValue(C::Control::BackgroundProperty());
    card.ClearValue(C::Control::BorderBrushProperty());
    card.BorderThickness({0, 0, 0, 0});
    card.Padding({9, 10, 9, 10});
    card.MinHeight(62);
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
    bool codeproxy = get(item, L"id") == L"codeproxy" && address == codeproxyEndpoint;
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
    auto summary = note(description, 13, true);
    summary.MaxLines(2);
    summary.TextTrimming(X::TextTrimming::CharacterEllipsis);
    copy.Children().Append(summary);
    C::Grid::SetColumn(copy, 1);
    row.Children().Append(copy);
    card.Content(row);
    auto hint = name + L" · " + address;
    X::Automation::AutomationProperties::SetName(card, hint);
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
    auto countText = std::to_wstring(catalogItems.Size());
    button(L"AllProviders")
        .Content(box_value(hstring(allProviders
                                       ? (english ? L"Back"s : L"返回"s)
                                       : (english ? L"All · " + countText : L"全部 " + countText + L" 个"))));
    auto cards = stack(L"CatalogCards").Children();
    cards.Clear();
    catalogColumns = providerColumns();
    for (wstring group : {L"official", L"partner", L"common", L"coding"})
    {
        int columns = group == L"partner" && catalogColumns == 3 ? 2 : catalogColumns;
        int count = 0;
        for (auto value : catalogItems)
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
        for (auto value : catalogItems)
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

        auto title = note(group == L"official" ? (english ? L"Outman official channels" : L"Outman 官方渠道")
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
            drawProviders();
        });
    }).detach();
}
