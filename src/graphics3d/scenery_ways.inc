#include "way_furniture.inc"
#include "bridge_decor.inc"
#include "scenery_edges.inc"

void deckPier(Mesh &m, const grund_t *g, Vec3 p, Vec3 side, float half, bool force=false, bool portal=false) {
    auto ground=map->lookup_kartenboden(g->get_pos().get_2d());
    if (!ground || ground==g) return;
    // An upper floor rests on the nearest lower deck, never on pillars
    // running through all the intervening floors.
    auto plan=map->access(g->get_pos().get_2d());
    for (int i=0; i<plan->get_boden_count(); ++i) {
        auto lower=plan->get_boden_bei(i);
        if (lower->get_hoehe() < g->get_hoehe() && lower->get_hoehe() > ground->get_hoehe())
            ground=lower;
    }
    for (int i=0; i<2; ++i) if (auto w=ground->get_weg_nr(i); w && w->get_desc()) {
        const auto name=w->get_desc()->get_name();
        if (form(wayForms,name).kind=="pier") return;
        const std::string_view girder=name;
        if (rules("way",girder).has("stayCarrier") &&
            suspendedDeck(g,true)) return;
    }
    std::string_view id;
    if (g->ist_bruecke()) {
        if (auto b=g->find<bruecke_t>(); b && b->get_desc())
            id=rules("bridge",b->get_desc()->get_name()).get("pierProfile");
    }
    for (int k=0;k<2 && id.empty();++k) {
        if (auto w=g->get_weg_nr(k); w && w->get_desc())
            id=rules("way",w->get_desc()->get_name()).get("pierProfile");
    }
    const auto &style=rules("deckPier",id.empty()?"standard":id);
    const int interval=style.integer("interval");
    const float bottom=surface(ground,.5f,.5f,true);
    const float top=p.y-style.num("deckDepth");
    if (interval<=0 || top-bottom<style.num("minHeight")) return;
    const int x=g->get_pos().x, z=g->get_pos().y;
    // Count along the dominant axis. x+z never changes on one diagonal!
    bool diagonal=std::abs(side.x*side.z)>.05f;
    if (!force && (diagonal?x:x+z)%interval) return;
    if (!diagonal && !wayForms.empty() && suspendedDeck(g,false)) return;
    const size_t first=m.size();
    Vec3 origin{p.x,bottom,p.z};
    Vec3 transverse=normalize(side);
    int traffic=0;
    BridgeAxis lower;
    for (int i=0;i<2;i++) if (auto w=ground->get_weg_nr(i); bridgeTraffic(w)) {
        traffic|=w->get_ribi_unmasked();
        if (!lower.active) lower=bridgeAxis(ground,w);
    }
    DeckPier pier{top-bottom,half};
    pier.traffic=traffic!=0;
    pier.portal=portal || style.has("portal");
    if (pier.traffic || pier.portal) {
        // Project the upper centre onto the lower crossing's normal to
        // keep the opening clear even at bends and on stacked decks.
        if (lower.active) {
            origin=Vec3{x+.5f,bottom,z+.5f}+lower.center;
            transverse=lower.transverse();
            pier.raised=!ground->ist_karten_boden();
        }
        pier.corners=(traffic&5) && (traffic&10) && std::abs(transverse.x*transverse.z)<.01f;
        pier.shift=dot(p-origin,cross({0,1,0},transverse));
        pier.across=dot(p-origin,transverse);
    }
    pier.build(m,style);
    const Vec3 axis=cross({0,1,0},transverse);
    auto rotate=[&](Vec3 v) { return axis*v.x+Vec3{0,v.y,0}+transverse*v.z; };
    for (size_t i=first;i<m.size();++i) {
        auto &v=m[i];
        v.p=origin+rotate(v.p);
        v.n=rotate(v.n);
    }
}

bool decorativeWay(Mesh &mesh, grund_t *g, const Structure &form, const WayGeometry &geometry,
                   Vec3 center, const weg_t *way, bool detail) {
    const auto &kind=form.kind;
    const int layer=form.paving(geometry.bits,geometry.center.x!=.5f);
    if (kind.empty() || (kind=="way" && layer<0) || kind=="road" || kind=="highway" || kind=="stream" ||
        kind=="canal" || kind=="channel" || kind=="basin") return false;
    const bool ns=(geometry.bits & 5)!=0;
    const Vec3 dir=ns ? Vec3{0,0,1} : Vec3{1,0,0};
    const Vec3 side=cross(dir,{0,1,0});
    const std::string_view name=way->get_desc()->get_name();
    const auto &variant=rules("way",name);
    Vec3 p{float(g->get_pos().x)+.5f,surface(g,.5f,.5f,true),float(g->get_pos().y)+.5f};
    if (bridgeDetail(mesh,g,kind,name,p,dir,side,detail)) return true;
    const auto &style=rules("scenery",kind);
    const float floorHeight=variant.num("floor",style.num("floor"));
    PartFrame frame;
    frame.origin=p;
    frame.east=!ns;
    frame.height=crossingHeight;
    frame.tint=form.sides.tint;
    frame.detail=detail;
    frame.elevated=raisedWay(g);
    auto parts=[&](std::string_view key) {
        drawParts(mesh,variant.get("partsShape",style.get(key)),variant,frame);
    };
    // Decorative ways can be full tiles even at a dead end or a bend.
    // Use the background selected by the way unless paving is authored.
    const auto tile=pakSprites && layer<0 && form.spriteTile ? pakTile(way->get_image(),false) : nullptr;
    const float inset=tile ? std::clamp(variant.num("spriteTileInset"),0.f,.45f) : 0;
    auto slab=[&](float u,float v,float y,unsigned rgb,Surface mat=Concrete) {
        auto point=[&](float x,float z) {
            return Vec3{g->get_pos().x+x,surface(g,x,z,true)+y,g->get_pos().y+z};
        };
        const size_t start=mesh.size();
        const bool partial=variant.has("partial") || rules("family",form.family).has("partial") || kind=="roadmark";
        quad(mesh,point(u,u),point(u,v),point(v,v),point(v,u),color(rgb),
             material(layer>=0 ? (partial?PakDecal:PakPaving) : mat));
        if (layer>=0 || tile) for (size_t i=start;i<mesh.size();++i) {
            auto &v=mesh[i];
            const float x=v.p.x-g->get_pos().x, z=v.p.z-g->get_pos().y;
            if (tile) {
                v.mat=material(PakSprite);
                v.c={1,1,1};
                v.tex=tile->uv(inset+x*(1-2*inset),inset+z*(1-2*inset));
            } else v.tex={x,float(layer),z};
        }
    };
    if (kind=="empty" || kind=="shade") return true;
    if (kind=="screen") {
        // Some packs encode concrete side walls as tram ways. The road
        // underneath already has its own pavement and markings.
        for (int k=0;k<4;++k) if (geometry.bits&(1<<k)) {
            auto end=WayGeometry::edge(k);
            const auto normal=cross(geometry.outward(k),{0,1,0});
            const float sign=EdgePair{1,-1}.at(normal)*(form.piece==1?1.f:-1.f);
            end={g->get_pos().x+end.x,surface(g,end.x,end.z,true),g->get_pos().y+end.z};
            guardSection(mesh,{center,end,normal,normal},sign,style.num("offset"),Parapet,form.tone,detail,true,roadSurface);
        }
        return true;
    }
    if (layer>=0 && (kind=="way" || kind=="roadmark")) {
        // The centre, taxiway curves and paint are one continuous ground
        // sprite. Only the three-dimensional lights belong above that plane.
        // Keep authored paint clear of the underlying asphalt as well.
        slab(0,1,roadSurface+(kind=="roadmark"?.003f:0.f),form.tone,PakPaving);
        if (detail && variant.has("edgeLights")) parts("lightShape");
        return true;
    }
    if (kind=="parts" || kind=="frame") {
        bool suspended=variant.has("frameSupport");
        if (!suspended && layer>=0) slab(0,1,floorHeight,form.tone,PakPaving);
        parts(suspended?"suspendedShape":"partsShape");
        return true;
    }
    if (kind=="pier") {
        auto above=map->access(g->get_pos().get_2d());
        frame.height=style.num("height");
        for (int i=0; i<above->get_boden_count(); ++i) {
            auto other=above->get_boden_bei(i);
            const float gap=surface(other,.5f,.5f,true)-p.y;
            if (gap>style.num("minGap")) { frame.height=gap-style.num("capClearance"); break; }
        }
        parts(variant.has("portalPier")?"portalShape":"partsShape");
        return true;
    }
    if (kind=="roof") {
        // Face the two halves of a paired shelter towards opposite sides.
        const bool half=rules("family",form.family).has("halfRoof");
        if (half) {
            const Vec3 outside=side*(EdgePair{1,-1}.at(side)*(form.piece==1?1.f:-1.f));
            frame.sign=ns?outside.x:outside.z;
        }
        frame.width=variant.num("roofWidth",style.num("width",1));
        parts(half?"halfShape":"partsShape");
        return true;
    }
    if (kind=="retaining" || kind=="noise" || kind=="fence" || kind=="median") {
        scenicEdge(mesh,g,geometry,center,kind,name,detail);
        return true;
    }
    if (kind=="garden") {
        // These are whole-tile mosaics. Do not leave a border between tiles.
        const unsigned rgb[]={variant.color("flower",form.tone),variant.color("flower2"),variant.color("flower3")};
        if (tile || layer>=0 || !rgb[1]) slab(0,1,floorHeight,form.tone?form.tone:rgb[0],Blooms);
        else for (int i=0;i<3;i++)
            strip(mesh,g,0,(i+.5f)/3,1,(i+.5f)/3,1.f/3,floorHeight,color(rgb[i]),Blooms);
        return true;
    }
    if (kind=="roadmark" && roadOverlay(mesh,p,geometry.bits,name,detail)) return true;
    if (kind=="ballast" || kind=="apron" || kind=="roadmark") {
        slab(0,1,floorHeight,form.tone?form.tone:style.color("tone"),
             kind=="ballast"?Gravel:Asphalt);
        if (layer<0 && (kind=="roadmark" || variant.has("taxiLine")))
            strip(mesh,g,ns?.5f:0,ns?0:.5f,ns?.5f:1,ns?1:.5f,.009f,.027f,
                  color(style.color("stripe")),Paint);
        return true;
    }
    if (kind=="walk" || kind=="yard" || kind=="square" || kind=="treesquare" || kind=="parking" ||
        kind=="underpass" || kind=="passage" || kind=="plaza") {
        const bool brick=variant.has("pavers");
        const auto tint=variant.color("walkTint",style.color(brick?"brickTint":"walkTint"));
        slab(0,1,floorHeight,form.tone?form.tone:tint,brick?Pavers:Concrete);
        if (kind=="parking" && layer<0) {
            for (int i=-1;i<=1;++i) {
                float x=.5f+i*style.num("markSpacing");
                strip(mesh,g,x,style.num("markStart"),x,style.num("markEnd"),style.num("markWidth"),
                      floorHeight+.001f,color(style.color("markColor")),Paint);
            }
        } else if (kind=="treesquare" || variant.has("plantTrees")) {
            if (layer<0 || kind=="treesquare") {
                frame.east=false;
                parts("planterShape");
            }
            if (kind=="treesquare") asset(mesh,"","@tree",p+Vec3{0,style.num("treeHeight"),0});
            else if (variant.has("promenade") && !env_t::hide_trees) {
                const float offset=style.num("treeOffset"), scale=style.num("treeScale",1);
                for (float s:{-offset,offset})
                    asset(mesh,"","@tree",p+Vec3{s,floorHeight+.001f,s},{scale,style.num("treeStretch",1),scale});
            }
        } else parts("partsShape");
        return true;
    }
    return false;
}

// Track and guideway fittings follow the same joins as the rails. In
// particular, a current collector rail does not require a catenary mast.
#include "way_fittings.inc"
