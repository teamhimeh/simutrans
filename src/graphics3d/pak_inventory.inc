// Several legacy translations put a whole paragraph after a title.
// A stray backslash before a multibyte letter can also leave orphaned
// continuation bytes. Clean display text only, never the lookup key.
std::string pakText(const char *raw, bool titleOnly=false) {
    std::string text;
    if (!raw) return text;
    text.reserve(std::strlen(raw));
    while (*raw) {
        const auto start = raw;
        const auto cp = SDL_StepUTF8(&raw,nullptr);
        if (titleOnly && (cp=='\n' || cp=='\r') && !text.empty()) break;
        if (cp==SDL_INVALID_UNICODE_CODEPOINT) text += "\xef\xbf\xbd";
        else if (cp<32 || cp==127) text += ' ';
        else text.append(start,size_t(raw-start));
    }
    return text;
}

// The registry includes every loaded add-on, even when no instance is
// placed in this world. Keep the order stable across runs for comparison.
bool writePakInventory(const std::filesystem::path &file) {
    // An F9 comparison must not erase the recorded migration progress.
    const auto &registered = hiddenModels ? hiddenModels->mappings : assets;
    std::map<std::string, int> vehicles;
    std::map<std::string, const building_desc_t *> buildings;
    for (const auto &record : vehicle_builder_t::get_desc_table()) {
        const auto *d = record.value;
        if (d && d != vehicle_desc_t::any_vehicle)
            vehicles.emplace(d->get_name(), d->get_length());
    }
    for (const auto &record : hausbauer_t::get_desc_table()) {
        if (const auto *d = record.value)
            buildings.emplace(d->get_name(), d);
    }

    // Keep each cell on one line. Force spreadsheet formula prefixes and
    // quoted input to be literal text, including the Japanese fullwidth forms.
    auto cell = [](std::string text) {
        const auto i = text.find_first_not_of(' ');
        if (i != std::string::npos &&
            (std::strchr("=+-@\"", text[i]) || text.compare(i, 3, "＝") == 0 ||
             text.compare(i, 3, "＋") == 0 || text.compare(i, 3, "－") == 0 ||
             text.compare(i, 3, "＠") == 0))
            text.insert(0, 1, '\'');
        return text;
    };

    std::ostringstream tsv;
    tsv << "\xEF\xBB\xBF"
           "種別\t内部ID\t表示名\t3D対応状態\tレイアウト数\t幅（タイル）\t奥行き（タイル）\t車両長"
           "（タイル）\r\n";
    auto heading = [&](const char *kind, const std::string &id, int layouts) {
        int matched = 0;
        const bool exact = registered.count(id);
        if (!exact)
            for (int i = 0; i < layouts; ++i) {
                const auto key = "@layout/" + std::to_string(i) + "/" + id;
                matched += int(registered.count(key));
            }
        const char *status = !preferModels && !hiddenModels ? "未判定"
                             : exact                        ? "ID完全一致"
                             : layouts && matched==layouts  ? "全レイアウト対応"
                             : matched                      ? "部分レイアウトのみ"
                                                            : "画像のみ";
        tsv << kind << '\t' << cell(pakText(id.c_str())) << '\t'
            << cell(pakText(translator::translate(id.c_str()),layouts>0))
            << '\t' << status << '\t';
    };
    for (const auto &[id, length] : vehicles) {
        heading("車両", id, 0);
        tsv << "\t\t\t" << double(length) / CARUNITS_PER_TILE << "\r\n";
    }
    for (const auto &[id, d] : buildings) {
        const int layouts = d->get_all_layouts();
        const auto size = d->get_size();
        heading("建物", id, layouts);
        tsv << layouts << '\t' << size.x << '\t' << size.y << "\t\r\n";
    }

    // Exclusive creation is also safe if another export chose the same
    // name after the caller checked for an available path.
    const auto data = tsv.str();
    FILE *output = dr_fopen(file.u8string().c_str(), "wbx");
    if (!output)
        return false;
    const bool written = std::fwrite(data.data(), 1, data.size(), output) == data.size();
    return std::fclose(output) == 0 && written;
}
