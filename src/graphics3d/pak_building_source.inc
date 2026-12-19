// The game supplies a *tile*, but the mesh belongs to the entire lot.
// Assemble each orientation once, in the painter's order of the 2D view.
pak::Sprite pakBuildingView(const building_desc_t *desc, uint8 index, int season,
                            int player, int raster, std::string_view mode={}) {
    if (raster < 4 || raster > 1024 || index >= desc->get_all_layouts()) return {};
    const auto dims = desc->get_size(index);
    if (dims.x < 1 || dims.y < 1 || (dims.x + dims.y)*raster > 2*pak::buildings::Layers::limit)
        return {};
    pak::buildings::Layers layers;
    for (int row = 0; row < dims.x + dims.y - 1; ++row) {
        for (int x = std::max(0, row - dims.y + 1); x <= std::min(row, dims.x - 1); ++x) {
            const int z = row - x;
            const auto *part = desc->get_tile(index, sint16(x), sint16(z));
            if (!part || !part->get_seasons())
                continue;
            const uint8 s =
                season >= 0 && season < part->get_seasons() ? uint8(season) : uint8(0);
            for (uint16 h = 0; mode!="foreground" && h <= pak::buildings::Layers::limit / raster; ++h) {
                const auto id = part->get_background(0, h, s);
                if (id == IMG_EMPTY)
                    break;
                if (!layers.add(pakImage(id, player), raster, dims.y, x, z, h))
                    return {};
            }
            const auto front = part->get_foreground(0, s);
            if (mode!="background" && front != IMG_EMPTY &&
                !layers.add(pakImage(front, player), raster, dims.y, x, z, 0))
                return {};
        }
    }
    return layers.compose();
}

Mesh pakBuildingMesh(const building_tile_desc_t *tile, int season, int player, int raster,
                     const pak::Upload &upload) {
    if (!tile || !tile->get_desc() || raster < 4 || raster > 1024)
        return {};
    const auto *desc = tile->get_desc();
    const uint8 layout = tile->get_layout();
    const auto size = desc->get_size(layout);
    if (size.x < 1 || size.y < 1 || (size.x + size.y) * raster > 2 * pak::buildings::Layers::limit)
        return {};
    pak::buildings::Views views;
    const pak::Reconstruction spec("building","building",desc->get_name());
    const auto mask=spec.views(15);
    for (int q = 0; q < 4; ++q) {
        // gebaeude_t::rotate90 decrements the layout number. In 8-layout
        // city buildings, the high bit selects a different set of four.
        // Station layout bits can encode platform ends, slopes etc.
        if (q && (desc->get_type() == building_desc_t::generic_stop ||
                  (desc->get_all_layouts() > 4 && !desc->is_city_building())))
            break;
        const auto index = uint8((layout & ~3) + ((layout + 4 - q) & 3));
        if (!(mask&(1u<<q)) || index >= desc->get_all_layouts())
            continue;
        views[size_t(q)] = pakBuildingView(desc,index,season,player,raster,spec.get("spriteLayers"));
    }
    return pak::buildings::reconstruct(views, raster, size.x, size.y, upload,desc->get_name());
}
