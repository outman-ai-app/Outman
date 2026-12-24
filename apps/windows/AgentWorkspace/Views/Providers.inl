JsonArray catalogItems;
bool catalogLoading = false, catalogFailed = false;
int catalogColumns = 0;
int providerColumns()
{
    auto width = stack(L"CatalogCards").ActualWidth();
    return width >= 690 ? 3 : width >= 455 ? 2 : 1;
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
        channelControls();
        control<C::TextBox>(L"Model").Focus(X::FocusState::Keyboard);
        revealChannel();
    });
    card.Padding({12, 10, 12, 10});
    card.MinHeight(62);
    C::Grid row;
    row.ColumnSpacing(10);
    C::ColumnDefinition first;
    first.Width({1, X::GridUnitType::Auto});
    row.ColumnDefinitions().Append(first);
    row.ColumnDefinitions().Append(C::ColumnDefinition());
    C::Border logo;
    logo.Width(36);
    logo.Height(36);
    logo.CornerRadius({10, 10, 10, 10});
    logo.Background(control<C::Border>(L"ActiveBrush").Background());
    auto letters = get(item, L"icon");
    auto label = note(letters.empty() ? L"+" : letters, 14);
    label.Foreground(tone(L"BlueBrush"));
    label.FontWeight(control<C::TextBlock>(L"Title").FontWeight());
    label.HorizontalAlignment(X::HorizontalAlignment::Center);
    label.VerticalAlignment(X::VerticalAlignment::Center);
    C::Viewbox fit;
    fit.StretchDirection(C::StretchDirection::DownOnly);
    fit.Margin({4, 4, 4, 4});
    fit.Child(label);
    logo.Child(fit);
    row.Children().Append(logo);
    C::StackPanel copy;
    copy.VerticalAlignment(X::VerticalAlignment::Center);
    copy.Spacing(2);
    auto line = [](C::TextBlock v) {
        v.TextWrapping(X::TextWrapping::NoWrap);
        v.TextTrimming(X::TextTrimming::CharacterEllipsis);
        return v;
    };
    C::Grid top;
    top.ColumnDefinitions().Append(C::ColumnDefinition());
    top.Children().Append(line(note(name, 15)));
    auto badge = get(item, L"badge");
    if (!badge.empty())
    {
        C::ColumnDefinition last;
        last.Width({1, X::GridUnitType::Auto});
        top.ColumnDefinitions().Append(last);
        auto tag = line(note(badge, 12));
        tag.MaxWidth(78);
        tag.Margin({6, 0, 0, 0});
        tag.VerticalAlignment(X::VerticalAlignment::Center);
        tag.Foreground(tone(L"BlueBrush"));
        C::Grid::SetColumn(tag, 1);
        top.Children().Append(tag);
    }
    copy.Children().Append(top);
    auto description = get(item, L"description");
    copy.Children().Append(line(note(description.empty() ? address.substr(8) : description, 12, true)));
    C::Grid::SetColumn(copy, 1);
    row.Children().Append(copy);
    card.Content(row);
    auto hint = name + L" · " + address;
    X::Automation::AutomationProperties::SetName(card, hint);
    C::ToolTipService::SetToolTip(card, box_value(hstring(hint)));
    return card;
}
void drawProviders()
{
    show(L"CatalogSection", !demo && !channelEditing);
    if (demo || pref != L"Pref2")
        return;
    text(L"CatalogTitle", english ? L"Model providers" : L"模型服务商");
    text(L"CatalogSubtitle", english ? L"Choose a provider to fill in its name and address."
                                    : L"选择服务商，自动填入名称和接口地址。");
    auto refresh = button(L"ReloadProviders");
    refresh.Content(box_value(english ? L"Refresh" : L"刷新目录"));
    refresh.IsEnabled(ready && !catalogLoading);
    text(L"CatalogHint", catalogFailed ? (english ? L"Cannot load providers. Refresh to retry." : L"目录读取失败，请刷新重试。")
                          : catalogLoading ? (english ? L"Loading…" : L"正在读取目录…")
                          : !catalogItems.Size() ? (english ? L"No providers available. Add a custom channel below." : L"暂无可用服务商，可在下方手动添加渠道。")
                                                 : L"");
    show(L"CatalogHint", catalogFailed || catalogLoading || !catalogItems.Size());
    auto cards = stack(L"CatalogCards").Children();
    cards.Clear();
    catalogColumns = providerColumns();
    for (wstring group : {L"partner", L"common", L"coding"})
    {
        int columns = group == L"partner" && catalogColumns == 3 ? 2 : catalogColumns;
        C::Grid grid;
        grid.ColumnSpacing(10);
        grid.RowSpacing(8);
        for (int i = 0; i < columns; ++i)
            grid.ColumnDefinitions().Append(C::ColumnDefinition());
        int index = 0;
        for (auto value : catalogItems)
        {
            auto item = value.GetObject();
            if (get(item, L"category") != group)
                continue;
            auto card = providerCard(item);
            if (index % columns == 0)
                grid.RowDefinitions().Append(C::RowDefinition());
            C::Grid::SetColumn(card, index % columns);
            C::Grid::SetRow(card, index / columns);
            grid.Children().Append(card);
            ++index;
        }
        if (!index)
            continue;
        auto title = note(group == L"partner" ? (english ? L"Partners" : L"合作伙伴")
                        : group == L"common" ? (english ? L"Common" : L"常用")
                                             : (english ? L"Coding plans" : L"编程套餐"), 15);
        title.Margin({0, 9, 0, 2});
        cards.Append(title);
        cards.Append(grid);
    }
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
        catch (hresult_error const &) {}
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
