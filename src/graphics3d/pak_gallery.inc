// Gallery and map share descriptors, palette and texture cache. Only the
// selected entry needs a model or decoded source images.
bool drawPreview(Mesh &, int, int, int, int, float, float);

class PakGallery : public gui_component_t {
    enum Kind {
        All, Running, Modeled, Partial, Generated, Train, Bus, Truck, Tram, Narrow, Monorail,
        Maglev, Ship, Plane, Residential, Commercial, Industrial, Factory, Station, Depot,
        Attraction, Civic, Other, Count
    };
    static constexpr const char *names[] = {
        "すべて", "運行中", "3Dモデルあり", "一部のみ3D", "pak画像から生成", "鉄道", "バス",
        "トラック", "路面電車", "狭軌", "モノレール", "リニア", "船", "航空機",
        "住宅", "商業", "工業", "産業施設", "駅・停留所", "車庫", "観光地・記念碑", "市役所・本社", "その他"
    };
    // Clockwise around the model, starting at the nose (+Z). The native
    // sequence in the pak is S, W, SW, SE, N, E, NE, NW.
    static constexpr ribi_t::dir directions[] = {
        ribi_t::dir_southeast, ribi_t::dir_south, ribi_t::dir_southwest, ribi_t::dir_west,
        ribi_t::dir_northwest, ribi_t::dir_north, ribi_t::dir_northeast, ribi_t::dir_east
    };
    static constexpr const char *compass[] = {"南東", "南", "南西", "西", "北西", "北", "北東", "東"};
    struct Entry {
        const vehicle_desc_t *desc;
        const building_desc_t *building;
        Kind kind;
        int rank; // leading, another car of a running convoy, unused
        std::string name, search;
        Kind coverage = Generated;
        std::vector<uint8> modelLayouts = {};
        const char *id() const { return building ? building->get_name() : desc->get_name(); }
        int layouts() const { return building ? building->get_all_layouts() : 1; }
        bool hasModel(int index) const {
            return coverage==Modeled || (coverage==Partial &&
                std::binary_search(modelLayouts.begin(),modelLayouts.end(),index));
        }
    };
    const bool buildings;
    std::vector<Entry> entries;
    std::vector<const Entry *> matches;
    std::vector<Kind> groups;
    gui_combobox_t *selector;
    unsigned generation = 0;
    int modeled = 0, partial = 0, layout = 0;
    bool compare = false;
    scrollbar_t scroll{scrollbar_t::vertical};
    int selection = 0, sources = 0;
    float yaw = 60, pitch = 19, startYaw = 0, startPitch = 0;
    Mesh model;
    const Entry *shown = nullptr;
    int shownPage = 0;
    const vehicle_desc_t *unavailable = nullptr;
    std::string title;
    bool fourViews = false;
    uint16_t palette = 0;
    std::vector<PIXVAL> strip;

    static Kind kindOf(const vehicle_desc_t *d) {
        switch (d->get_waytype()) {
        case track_wt: return Train;
        case road_wt: return d->get_freight_type() && !d->get_freight_type()->get_index() ? Bus : Truck;
        case tram_wt: return Tram;
        case narrowgauge_wt: return Narrow;
        case monorail_wt: return Monorail;
        case maglev_wt: return Maglev;
        case water_wt: return Ship;
        case air_wt: return Plane;
        default: return Other;
        }
    }
    static Kind kindOf(const building_desc_t *d) {
        switch (d->get_type()) {
        case building_desc_t::city_res: return Residential;
        case building_desc_t::city_com: return Commercial;
        case building_desc_t::city_ind: return Industrial;
        case building_desc_t::factory: return Factory;
        case building_desc_t::depot: return Depot;
        case building_desc_t::generic_stop: case building_desc_t::generic_extension:
        case building_desc_t::dock: case building_desc_t::flat_dock: return Station;
        case building_desc_t::attraction_city: case building_desc_t::attraction_land:
        case building_desc_t::monument: return Attraction;
        case building_desc_t::townhall: case building_desc_t::headquarters: return Civic;
        default: return Other;
        }
    }
    static std::string folded(std::string text) {
        for (char &c : text)
            if (c >= 'A' && c <= 'Z') c += 'a'-'A';
        return text;
    }
    static bool onMap(convoihandle_t c) {
        return c.is_bound() && !c->in_depot() && !c->is_shipped() && c->get_vehicle_count() &&
               map->lookup(c->front()->get_pos());
    }
    int heading() const { return LINESPACE + 6; }
    int row() const { return LINESPACE + 4; }
    int imageHeight() const { return std::clamp(size.h/5, 44, 68); }
    int listWidth() const { return std::clamp(size.w*34/100, 174, 265); }
    int bodyHeight() const { return size.h - 3*heading() - imageHeight(); }
    int imageY() const { return size.h - heading() - imageHeight(); }
    int rows() const { return std::max(1, (bodyHeight()-4)/row()); }
    void syncScroll() {
        scroll.set_pos({listWidth()-D_SCROLLBAR_WIDTH, heading()});
        scroll.set_size({D_SCROLLBAR_WIDTH, bodyHeight()});
        scroll.set_knob(rows(), int(matches.size()));
        const int top = scroll.get_knob_offset();
        scroll.set_knob_offset(std::clamp(top, selection-rows()+1, selection));
    }
    const Entry *current() const { return matches.empty() ? nullptr : matches[size_t(selection)]; }
    int pageStart() const { return layout/8*8; }
    int columns() const { return buildings ? std::clamp(current()->layouts()-pageStart(),1,8) : 8; }
    void select(int index) {
        selection = index;
        layout = current() && !current()->modelLayouts.empty() ? current()->modelLayouts.front() : 0;
        compare = false;
    }
    Kind group() const {
        const int i = selector->get_selection();
        return size_t(i)<groups.size() ? groups[size_t(i)] : All;
    }
    // Do descriptor lookups once on open or reload, never per rendered
    // frame. The availability filters disappear if there are no matches.
    void indexModels() {
        generation = pakModelGeneration;
        shown = nullptr;
        bool available[Count] = {true};
        modeled = partial = 0;
        for (auto &e : entries) {
            e.modelLayouts.clear();
            if (pakHasModel(e.id())) e.coverage = Modeled;
            else {
                if (e.building) for (int i=0; i<e.layouts(); ++i)
                    if (galleryBuildingModel(e.building,i)) e.modelLayouts.push_back(uint8(i));
                e.coverage = e.modelLayouts.empty() ? Generated :
                             int(e.modelLayouts.size())==e.layouts() ? Modeled : Partial;
            }
            if (e.coverage==Modeled) ++modeled;
            if (e.coverage==Partial) ++partial;
            if (e.rank<2) available[Running] = true;
            available[e.kind] = true;
            available[e.coverage] = true;
        }
        std::vector<Kind> next;
        for (int k=0; k<Count; ++k) if (available[k]) next.push_back(Kind(k));
        if (groups == next) return;
        const auto previous = group();
        groups.swap(next);
        selector->clear_elements();
        int index = 0;
        for (size_t i=0; i<groups.size(); ++i) {
            if (groups[i]==previous) index = int(i);
            selector->new_component<gui_scrolled_list_t::const_text_scrollitem_t>(
                names[groups[i]],SYSCOL_TEXT);
        }
        selector->set_selection(index);
    }
    static PIXVAL rgb(unsigned c) {
        return PIXVAL(((c>>8)&0xf800) | ((c>>5)&0x07e0) | ((c>>3)&0x001f));
    }
    // Compose at a common scale so the ends and profiles can be compared.
    // Using decoded pixels avoids changing the simulation's 2D zoom level.
    void thumbnails(const Entry &item) {
        const auto *d = item.desc;
        const int player = map->get_active_player_nr();
        const auto ramps = display_get_player_ramps(player);
        if (shown == &item && palette == ramps && shownPage == pageStart()) return;
        shown = &item;
        shownPage = pageStart();
        title = item.name;
        if (!buildings && title != item.id()) title += std::string("    /    ") + item.id();
        palette = ramps;
        sources = 0;
        std::array<pak::Sprite,8> images;
        image_id ids[8];
        fourViews = !buildings;
        const int w = size.w, h = imageHeight(), count = columns();
        float scale = 4.f;
        // Stations can have 112 layouts. Decode only the visible page.
        for (int i=0; i<count; ++i) {
            auto &image = images[size_t(i)];
            if (buildings) {
                image = galleryBuildingImage(item.building,shownPage+i);
            } else {
                auto id = d->get_image_id(directions[i], nullptr);
                if (id == IMG_EMPTY) id = d->get_image_id(directions[i], d->get_freight_type());
                ids[i] = id;
                if (id == IMG_EMPTY || (i>=4 && id!=ids[i-4])) fourViews = false;
                image = pakImage(id, player);
            }
            if (image.empty()) continue;
            ++sources;
            scale = std::min({scale, float(w/count-8)/float(image.w), float(h-8)/float(image.h)});
        }
        constexpr unsigned background = 0x263e4b;
        strip.assign(size_t(w)*size_t(h), rgb(background));
        for (int i=0; i<count; ++i) {
            const auto &s = images[size_t(i)];
            if (s.empty()) continue;
            const int sw = std::max(1,int(std::round(float(s.w)*scale)));
            const int sh = std::max(1,int(std::round(float(s.h)*scale)));
            const int x = (2*i+1)*w/(2*count)-sw/2, y = (h-sh)/2;
            for (int v=0; v<sh; ++v) for (int u=0; u<sw; ++u) {
                const unsigned p = s.at((2*u+1)*s.w/(2*sw), (2*v+1)*s.h/(2*sh));
                const unsigned a = p >> 24;
                auto blend = [&](unsigned shift) {
                    return ((((p>>shift)&255)*a + ((background>>shift)&255)*(255-a))/255) << shift;
                };
                strip[size_t((y+v)*w+x+u)] = rgb(blend(16) | blend(8) | blend(0));
            }
        }
    }
public:
    // Clicking the list or model releases keyboard focus from the search box.
    PakGallery(gui_combobox_t *typeSelector, bool showBuildings) :
        gui_component_t(true), buildings(showBuildings), selector(typeSelector) {
        auto add = [&](const vehicle_desc_t *v, const building_desc_t *b, int rank) {
            const auto id = b ? b->get_name() : v->get_name();
            std::string name = pakText(translator::translate(id),b!=nullptr);
            // A city building's translation is often a full paragraph. Put
            // the stable ID first so it remains visible even in a narrow list.
            if (b && name!=id) name = pakText(id)+"   "+name;
            entries.push_back({v,b,b ? kindOf(b) : kindOf(v),rank,name,folded(b ? name : name+'\n'+id)});
        };
        if (buildings) {
            for (const auto &record : hausbauer_t::get_desc_table())
                if (record.value) add(nullptr,record.value,2);
        } else {
            // One row per descriptor. Never retain a pointer into a live convoy.
            std::unordered_map<const vehicle_desc_t *,int> running;
            for (auto c : map->convoys()) if (onMap(c)) {
                for (uint16 i=0; i<c->get_vehicle_count(); ++i) {
                    auto d = c->get_vehikel(i)->get_desc();
                    if (!i) running[d] = 0;
                    else running.emplace(d,1);
                }
            }
            for (const auto &record : vehicle_builder_t::get_desc_table()) {
                const auto d = record.value;
                if (!d || d == vehicle_desc_t::any_vehicle) continue;
                const auto live = running.find(d);
                add(d,nullptr,live == running.end() ? 2 : live->second);
            }
        }
        std::sort(entries.begin(),entries.end(),[](const Entry &a, const Entry &b) {
            return std::tie(a.rank,a.kind,a.search) < std::tie(b.rank,b.kind,b.search);
        });
        scroll.set_scroll_amount(1);
        filter("");
    }
    scr_size get_min_size() const override { return {510, 174 + 3*heading()}; }
    void set_size(scr_size s) override {
        gui_component_t::set_size(s);
        shown = nullptr;
        syncScroll();
    }
    bool modelsChanged() const { return generation!=pakModelGeneration || groups.empty(); }
    void filter(const char *query, bool keepSelection = false) {
        const Entry *previous = keepSelection ? current() : nullptr;
        if (modelsChanged()) indexModels();
        const auto kind = group();
        const auto key = folded(query);
        matches.clear();
        selection = 0;
        compare = false;
        for (const auto &e : entries) {
            if (kind!=All && kind!=e.kind && !(kind==Running && e.rank<2) && kind!=e.coverage) continue;
            if (!key.empty() && e.search.find(key)==std::string::npos) continue;
            if (&e==previous) selection = int(matches.size());
            matches.push_back(&e);
        }
        if (!previous || current()!=previous) select(selection);
        if (size.h) syncScroll();
    }
    bool isBuilding() const { return buildings; }
    bool selectDescriptor(const char *name, int observedLayout) {
        for (size_t i=0; i<matches.size(); ++i) {
            if (std::strcmp(matches[i]->id(),name)) continue;
            select(int(i));
            if (buildings) layout = std::clamp(observedLayout,0,current()->layouts()-1);
            syncScroll();
            return true;
        }
        return false;
    }
    const char *id() const { return current() ? current()->id() : nullptr; }
    bool canCompare() const { return current() && current()->hasModel(layout); }
    bool comparing() const { return compare; }
    void toggleCompare() { if (canCompare()) compare = !compare; }
    bool canFollow() const { return current() && current()->rank < 2 && current()->desc != unavailable; }
    bool follow() {
        if (!canFollow()) return false;
        // The convoy may have been sold or reformed since opening the list.
        // Recheck membership before handing off to the normal follow camera.
        auto track = [&](convoihandle_t c) {
            stopFollowing();
            map->get_viewport()->set_follow_convoi(c);
            updateFollow(0.f);
            constexpr float radians = .01745329252f;
            camera.yaw += 126.f * radians;
            camera.pitch = -18.f * radians;
            followCamera.distance = current()->kind == Plane || current()->kind == Ship ? 3.8f : 1.55f;
            followCamera.apply(camera);
            return true;
        };
        convoihandle_t fallback;
        for (auto c : map->convoys()) if (onMap(c)) {
            for (uint16 i=0; i<c->get_vehicle_count(); ++i) {
                if (c->get_vehikel(i)->get_desc() != current()->desc) continue;
                if (!i || current()->rank != 0) return track(c);
                fallback = c;
                break;
            }
        }
        if (fallback.is_bound()) return track(fallback);
        unavailable = current()->desc;
        return false;
    }
    void step(int delta) {
        const int count = int(matches.size());
        if (!count) return;
        select((selection + count + delta) % count);
        syncScroll();
    }
    bool multipleLayouts() const { return current() && current()->layouts()>1; }
    void stepLayout(int delta) {
        if (!multipleLayouts()) return;
        const int count = current()->layouts();
        layout = (layout + count + delta) % count;
        compare = false;
    }
    void rotate(int degrees) { yaw = std::fmod(yaw + float(degrees) + 360.f,360.f); }
    bool infowin_event(const event_t *ev) override {
        if (!active() || !current()) return false;
        const int x = ev->cx, y = ev->cy;
        if (x<0 || x>=size.w || y<0 || y>=size.h) return false;
        if (y >= imageY()) {
            if (buildings && (IS_WHEELUP(ev) || IS_WHEELDOWN(ev)))
                stepLayout(IS_WHEELUP(ev) ? -1 : 1);
            else if (!IS_LEFTCLICK(ev)) return false;
            else if (buildings) stepLayout(pageStart()+x*columns()/size.w-layout);
            else {
                yaw = float(x*8/size.w*45);
                pitch = 30;
            }
            return true;
        }
        if (y < heading() || y >= heading()+bodyHeight()) return false;
        if (x < listWidth()) {
            if (scroll.getroffen(x,y) || IS_WHEELUP(ev) || IS_WHEELDOWN(ev)) {
                event_t e = *ev;
                e.move_origin(scroll.get_pos());
                return scroll.infowin_event(&e);
            }
            if (IS_LEFTCLICK(ev)) {
                const int index = (y-heading()-2)/row();
                const int next = scroll.get_knob_offset()+index;
                if (index < rows() && next < int(matches.size()) && next!=selection) {
                    select(next);
                }
                return true;
            }
        } else if (IS_LEFTCLICK(ev)) {
            startYaw = yaw;
            startPitch = pitch;
            return true;
        } else if (IS_LEFTDRAG(ev)) {
            yaw = std::fmod(startYaw - .65f*float(ev->mx-x), 360.f);
            if (yaw < 0) yaw += 360.f;
            pitch = std::clamp(startPitch + .5f*float(ev->my-y), -25.f, 88.f);
            return true;
        }
        return false;
    }
    const char *get_accessibility_role() const override { return buildings ? "building-gallery" : "vehicle-gallery"; }
    const char *get_accessibility_text() const override { return current() ? current()->name.c_str() : ""; }
    void add_accessibility_properties(accessibility_property_collector_t &out) const override {
        out.add("choice_count", int(matches.size()));
        out.add("filter", names[group()]);
        out.add("total_count", int(entries.size()));
        out.add("model_count", modeled);
        out.add("partial_count", partial);
        out.add("layout", layout);
        out.add("layouts", current() ? current()->layouts() : 0);
        out.add("columns", current() ? columns() : 0);
        out.add("model_generation", int(generation));
        out.add("has_model", canCompare());
        out.add("comparing", comparing());
        out.add("catalog_index", current() ? int(current()-entries.data()) : -1);
        // A generated stop can start with metal posts or a concrete platform.
        const bool hasPakPixels = std::any_of(model.begin(),model.end(),
            [](const auto &v) { return v.mat.z==float(PakSprite); });
        out.add("preview_source", !current() || model.empty() ? "" : hasPakPixels ? "pak画像" : "3Dモデル");
        out.add("selection", current() ? selection : -1);
        out.add("in_service", canFollow());
        out.add("descriptor", id() ? id() : "");
        out.add("yaw", int(yaw));
        out.add("pitch", int(pitch));
        out.add("source_count", current() ? sources : 0);
        out.add("source_y", imageY()+imageHeight()/2);
        out.add("first_row", scroll.get_knob_offset());
        out.add("row_height", row());
        out.add("first_row_y", heading()+2+row()/2);
    }
    void draw(scr_coord offset) override {
        if (!active() || !map) return;
        const auto p = offset + pos;
        const int x = p.x, y = p.y, w = size.w, h = bodyHeight(), left = listWidth();
        const int top = y+heading(), right = x+left+D_H_SPACE, width = w-left-D_H_SPACE;
        const auto *item = current();
        char summary[128];
        const auto align = ALIGN_LEFT | ALIGN_CENTER_V;
        std::snprintf(summary,sizeof summary,"%d / %d 種類",item ? selection+1 : 0,int(matches.size()));
        display_proportional_ellipsis_rgb({x,y,left,heading()},summary,align,SYSCOL_TEXT,true);
        if (!preferModels)
            std::snprintf(summary,sizeof summary,"画像のみ・F9で3D優先");
        else if (partial)
            std::snprintf(summary,sizeof summary,"全配置3D %d / %d   一部 %d",modeled,int(entries.size()),partial);
        else std::snprintf(summary,sizeof summary,"3D対応  %d / %d",modeled,int(entries.size()));
        const int meter = std::min(width*2/3,proportional_string_width(summary)+4);
        display_proportional_ellipsis_rgb({x+w-meter,y,meter,heading()-2},summary,
            ALIGN_RIGHT | ALIGN_CENTER_V,SYSCOL_TEXT,true);
        display_fillbox_wh_clip_rgb(x+w-meter,top-2,meter,2,rgb(0x94b9ca),true);
        if (partial) {
            const int filled = std::max(1,meter*(modeled+partial)/int(entries.size()));
            display_fillbox_wh_clip_rgb(x+w-meter,top-2,filled,2,rgb(0xc58420),true);
        }
        if (modeled) {
            const int filled = std::max(1,meter*modeled/int(entries.size()));
            display_fillbox_wh_clip_rgb(x+w-meter,top-2,filled,2,rgb(0x057664),true);
        }
        if (!item) {
            display_proportional_ellipsis_rgb({p,size}, buildings ? "該当する建物がありません" : "該当する車両がありません",
                ALIGN_CENTER_H | ALIGN_CENTER_V, SYSCOL_TEXT,true);
            return;
        }
        thumbnails(*item);
        display_proportional_ellipsis_rgb({right,y,width-meter-8,heading()},title.c_str(),
                                          align,SYSCOL_TEXT,true);

        // Virtual rows keep layout and paint work bounded even for large paks.
        const int content = left-D_SCROLLBAR_WIDTH;
        const int sourceWidth = std::min(content/2,proportional_string_width("3Dモデル")+6);
        display_img_stretch(gui_theme_t::listbox, {x,top,content,h});
        for (int i=0; i<rows(); ++i) {
            const int index = scroll.get_knob_offset()+i;
            if (index >= int(matches.size())) break;
            const auto e = matches[size_t(index)];
            const int sy = top+2+i*row();
            const bool selected = index == selection;
            if (selected) display_fillbox_wh_clip_rgb(x+2,sy,content-4,row(),SYSCOL_LIST_BACKGROUND_SELECTED_F,true);
            if (e->rank<2 && e->desc!=unavailable)
                display_fillbox_wh_clip_rgb(x+4,sy+3,3,row()-6,rgb(0x0aba9d),true);
            display_proportional_ellipsis_rgb({x+10,sy,content-sourceWidth-14,row()},e->name.c_str(),align,
                selected ? SYSCOL_LIST_TEXT_SELECTED_FOCUS : SYSCOL_TEXT,true);
            const auto color = e->coverage==Modeled ? 0x006957u : e->coverage==Partial ? 0x925906u : 0x596b7cu;
            display_proportional_ellipsis_rgb({x+content-sourceWidth-4,sy,sourceWidth,row()},
                e->coverage==Modeled ? "3Dモデル" : e->coverage==Partial ? "一部3D" : "pak画像",
                ALIGN_RIGHT | ALIGN_CENTER_V, selected ? SYSCOL_LIST_TEXT_SELECTED_FOCUS : rgb(color),true);
        }
        scroll.draw(p);
        model.clear();
        if (buildings) {
            galleryBuildingPreview(model,item->building,layout,compare);
        } else if (compare) {
            // Bypass the optional 3D asset for this preview only. The map,
            // heading and active player's original sprite palette are unchanged.
            const float length = item->kind==Ship || item->kind==Plane ? 0.f : modelLength(item->desc);
            pakVehicle(model,item->desc,nullptr,{0,0,0},0,length,false);
        } else {
            vehicleModel(model,item->desc,{0,0,0},0);
        }
        constexpr float degrees = .01745329252f;
        if (!drawPreview(model,right,top,width,h,yaw*degrees,pitch*degrees)) {
            display_fillbox_wh_clip_rgb(right,top,width,h,rgb(0x192e38),true);
            display_proportional_ellipsis_rgb({right,top,width,h}, "表示できる画像がありません",
                ALIGN_CENTER_H | ALIGN_CENTER_V,rgb(0xffffff),true);
        }
        if (buildings) {
            const auto dims = item->building->get_size(uint8(layout));
            std::snprintf(summary,sizeof summary,"%s   %d×%d タイル   %d配置",
                          names[item->kind],int(dims.x),int(dims.y),item->layouts());
        } else std::snprintf(summary,sizeof summary,"%s%s   %d km/h",canFollow() ? "運行中   " : "",
                             names[item->kind],int(item->desc->get_topspeed()));
        display_proportional_ellipsis_rgb({x,top+h,left,heading()},summary,align,SYSCOL_TEXT,true);
        std::snprintf(summary,sizeof summary,"%s　ドラッグで回転　%s%s",
                      compare ? "pak画像で比較中" : canCompare() ? "3Dモデル" : "pak画像から生成",
                      buildings ? "下の画像で配置を選択" : "元画像を選んで向きを比較",fourViews ? "（4方向）" : "");
        display_proportional_ellipsis_rgb({right,top+h,width,heading()},summary,align,SYSCOL_TEXT,true);

        const int sy = y+imageY(), sh = imageHeight();
        display_array_wh(x,sy,w,sh,strip.data());
        const int count = columns(), nearest = buildings ? layout-pageStart() : int((yaw+22.5f)/45) % 8;
        for (int i=0; i<count; ++i) {
            const int bx = x+i*w/count, bw = (i+1)*w/count-i*w/count;
            const bool selected = i == nearest;
            display_fillbox_wh_clip_rgb(bx,sy+sh,bw,heading(),rgb(selected ? 0x106f73 : 0x192e38),true);
            if (selected) display_fillbox_wh_clip_rgb(bx,sy,bw,2,rgb(0x45e5cc),true);
            if (i) display_vline_wh_clip_rgb(bx,sy,sh+heading(),rgb(0x415a66),true);
            if (buildings) {
                const int index = pageStart()+i;
                std::snprintf(summary,sizeof summary,"配置 %d%s",index,item->hasModel(index) ? "  3D" : "");
            }
            display_proportional_ellipsis_rgb({bx,sy+sh,bw,heading()},buildings ? summary : compass[i],
                ALIGN_CENTER_H | ALIGN_CENTER_V,rgb(selected ? 0xffffff : 0xc4d6df),true);
        }
    }
};

class PakGalleryFrame : public gui_frame_t, private action_listener_t {
    class TypeSelector : public gui_combobox_t {
        scr_size get_min_size() const override {
            auto s = gui_combobox_t::get_min_size();
            s.w = std::max(134,s.w+D_ARROW_LEFT_WIDTH+D_ARROW_RIGHT_WIDTH);
            return s;
        }
        scr_size get_max_size() const override { return get_min_size(); }
    };
    bool restorePhoto = photo;
    gui_combobox_t *type;
    gui_textinput_t *search;
    char query[128] = {};
    std::string last;
    PakGallery *gallery;
    button_t *clear, *copy, *prev, *next, *left, *right, *compare;
    button_t *follow = nullptr, *prevLayout = nullptr, *nextLayout = nullptr;
    double copiedUntil = 0;
    button_t *button(const char *label, bool wide = true) {
        auto b = new_component<button_t>();
        b->init(wide ? button_t::roundbox | button_t::flexible : button_t::roundbox,label);
        b->set_no_translate(true);
        b->add_listener(this);
        return b;
    }
public:
    explicit PakGalleryFrame(bool buildings) : gui_frame_t(buildings ? "建物図鑑" : "乗り物図鑑") {
        set_table_layout(1,0);
        add_table(5,1);
        type = new_component<TypeSelector>();
        type->add_listener(this);
        new_component<gui_label_t>("名前・IDで検索");
        search = new_component<gui_textinput_t>();
        search->set_text(query,sizeof query);
        clear = button("クリア",false);
        copy = button("IDをコピー",false);
        copy->set_tooltip("選択した項目の内部IDをクリップボードにコピーします");
        end_table();
        gallery = new_component<PakGallery>(type,buildings);
        add_table(buildings ? 7 : 6,1)->set_force_equal_columns(true);
        prev = button(buildings ? "前の建物" : "前の車両");
        next = button(buildings ? "次の建物" : "次の車両");
        left = button("左回転");
        right = button("右回転");
        compare = button("pak画像で比較");
        compare->set_tooltip("選択中の3Dモデルとpak画像から生成した形状を見比べます");
        if (buildings) {
            prevLayout = button("前の配置");
            nextLayout = button("次の配置");
        } else follow = button("追跡");
        end_table();
        reset_min_windowsize();
        set_windowsize({std::min(750,display_get_width()-24),std::min(474,display_get_height()-72)});
        photo = false;
    }
    ~PakGalleryFrame() override { if (restorePhoto) photo = true; }
    bool isBuilding() const { return gallery->isBuilding(); }
    bool selectDescriptor(const char *id, int layout) {
        // A previous search or type filter may exclude the clicked object.
        query[0] = 0;
        last.clear();
        search->set_text(query,sizeof query);
        type->set_selection(0);
        gallery->filter(query);
        return gallery->selectDescriptor(id,layout);
    }
    void draw(scr_coord p, scr_size s) override {
        if (last != query || gallery->modelsChanged()) {
            gallery->filter(query,last==query);
            last = query;
        }
        clear->enable(*query);
        copy->enable(gallery->id()!=nullptr);
        copy->set_text(now()<copiedUntil ? "コピー済み" : "IDをコピー");
        compare->enable(gallery->canCompare());
        compare->set_text(gallery->comparing() ? "3Dモデルに戻す" : "pak画像で比較");
        if (follow) follow->enable(gallery->canFollow());
        else {
            prevLayout->enable(gallery->multipleLayouts());
            nextLayout->enable(gallery->multipleLayouts());
        }
        gui_frame_t::draw(p,s);
    }
    bool action_triggered(gui_action_creator_t *sender, value_t) override {
        if (!active()) return false;
        if (sender == type) gallery->filter(query);
        else if (sender == clear) {
            query[0] = 0;
            search->set_text(query,sizeof query);
        } else if (sender == copy) {
            if (const char *id = gallery->id(); id && SDL_SetClipboardText(id)) copiedUntil = now()+1.5;
        } else if (sender == prev || sender == next) gallery->step(sender == next ? 1 : -1);
        else if (sender == prevLayout || sender == nextLayout) gallery->stepLayout(sender == nextLayout ? 1 : -1);
        else if (sender == left || sender == right) gallery->rotate(sender == right ? 45 : -45);
        else if (sender == compare) gallery->toggleCompare();
        else if (sender == follow) {
            if (gallery->follow()) destroy_win(this);
        } else return false;
        return true;
    }
};

// Both galleries share one window slot.
const ptrdiff_t galleryMagic = reinterpret_cast<ptrdiff_t>(&galleryMagic);

bool pakBuildingGalleryOpen() {
    auto frame = dynamic_cast<PakGalleryFrame *>(win_get_magic(galleryMagic));
    return frame && frame->isBuilding();
}

bool setPakGallery(bool visible, bool buildings = false) {
    if (!visible) {
        destroy_win(galleryMagic);
        return true;
    }
    if (!pakSprites || !active() || !map) return false;
    if (auto current = win_get_magic(galleryMagic)) {
        if (buildings == pakBuildingGalleryOpen()) {
            top_win(current);
            return true;
        }
        destroy_win(current);
    }
    looking = dragLook = false;
    SDL_SetWindowRelativeMouseMode(window,false);
    auto frame = new PakGalleryFrame(buildings);
    const auto size = frame->get_windowsize();
    create_win((display_get_width()-size.w)/2, (display_get_height()-size.h)/2,
               frame,w_info,galleryMagic,true);
    return win_get_magic(galleryMagic) != nullptr;
}
