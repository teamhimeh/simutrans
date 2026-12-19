// Included by sim3d.cc. Read the live way state so a signal or reservation
// changes on the same frame as its convoy, independently of scenery refresh.
void wayOverlays(grund_t *g, int roadPreview) {
    const bool reservations = schiene_t::show_reservations;
    const bool roads = strasse_t::show_masked_ribi;
    // OTRP previews are independent of the permanent display toggle. They
    // also exist on dummy bridge / tunnel grounds with no way built yet.
    const bool preview = roadPreview >= 0;
    if (!preview && ((!reservations && !strasse_t::show_reservations && !roads) || !g->hat_wege()))
        return;

    // A crossing or street-running tram can have two ways. Collect directions
    // before drawing so a signal takes precedence over a coincident road arrow.
    int roadDirs = preview ? roadPreview : 0, signDirs = 0, proceedDirs = 0, stopDirs = 0;
    FLAGGED_PIXVAL tint = 0;
    for (uint8 i = 0; i < 2; ++i) {
        auto way = g->get_weg_nr(i);
        if (!way)
            continue;

        // Reuse the native reservation test (including road intersection
        // quadrants) and the seven combinations of road access restrictions.
        const auto outline = way->get_outline_colour();
        if ((outline & OUTLINE_FLAG) && (!tint || PIXVAL(outline) == color_idx_to_rgb(COL_RED)))
            tint = outline;

        if (roads && !preview && way->get_waytype() == road_wt) {
            auto road = static_cast<strasse_t *>(way);
            if (road->shows_ribi_arrow())
                roadDirs |= road->get_ribi();
        }
        if (!reservations)
            continue;

        signal_t *signal = nullptr;
        if (way->has_signal()) {
            for (uint8 j = 0; j < g->get_top(); ++j) {
                auto obj = g->obj_bei(j);
                if (!obj || obj->get_typ() != obj_t::signal)
                    continue;
                auto candidate = static_cast<signal_t *>(obj);
                // Distinguish both legs of a closed diagonal, even when the
                // waytypes on the two legs are identical.
                if (candidate->get_desc() && candidate->get_weg_here() == way) {
                    signal = candidate;
                    break;
                }
            }
        }
        if (!signal) {
            if (way->get_ribi_maske())
                signDirs |= way->get_ribi();
            continue;
        }

        // A signal faces the approach side. Point along the exit, including
        // on bends. A two-way signal leaves the reverse direction clear.
        int controlled = way->get_ribi();
        if (signal->get_two_ways()) {
            proceedDirs |= controlled & signal->get_dir();
            controlled &= ~signal->get_dir();
        }
        if (signal->get_state() == roadsign_t::STATE_RED)
            stopDirs |= controlled;
        else
            proceedDirs |= controlled;
    }

    if (tint)
        overlayTile(g, overlayColor(PIXVAL(tint)), .48f);
    for (int dir = 1; dir <= ribi_t::west; dir <<= 1) {
        if (stopDirs & dir)
            overlayArrow(g, dir, overlayColor(color_idx_to_rgb(COL_ORANGE + 2)));
        else if (proceedDirs & dir)
            overlayArrow(g, dir, overlayColor(color_idx_to_rgb(COL_GREEN + 2)));
        else if (signDirs & dir)
            overlayArrow(g, dir, overlayColor(color_idx_to_rgb(COL_BLUE + 2)));
        else if (roadDirs & dir) {
            // RibiArrow colours follow map directions even as the camera turns.
            const unsigned rgb = dir == ribi_t::north ? 0xff9000
                                 : dir == ribi_t::east ? 0x00ffff
                                 : dir == ribi_t::south ? 0xff00ff
                                                        : 0xffff00;
            overlayArrow(g, dir, color(rgb));
            if (preview)
                ++overlays.previewArrows;
            else
                ++overlays.roadArrows;
        }
    }
}
