RoadBend roadBend(grund_t *, const weg_t *);

// Some bridges use full panels on their running deck. Each
// arm runs from the peak of a panel to its foot on the tile boundary.
// Reverse the path and the lateral coordinate together on the other arm.
void bridgeTrussPanel(Mesh &mesh,const WaySpan &path,int piece,unsigned beam,bool detail,float half,
                      const char *bridgeName=nullptr) {
    const float front=EdgePair{1,0,0}.at(path.side)?1.f:-1.f;
    auto member=[&](Vec3 a,Vec3 b,float w) {
        const auto axis=normalize(b-a);
        const Vec3 u=normalize(cross(axis,{0,1,0}))*(w*.5f),v=cross(axis,u);
        const Vec3 c[]={u+v,v-u,(u+v)*-1,u-v};
        for(int i=0;i<4;++i) {
            const int j=(i+1)%4;
            quad(mesh,a+c[i],a+c[j],b+c[j],b+c[i],color(beam),material(Metal));
        }
    };
    const auto &bridge=rules("bridge",bridgeName?bridgeName:"");
    const auto &spec=rules("profile",bridge.get("trussProfile","runningTruss"));
    const float rim=half-spec.num("rim",.01f), rise=spec.num("rise",.4f);
    const float base=spec.num("base",.02f), rail=spec.num("railY",.06f);
    for(float side:{-front,front}) {
        if ((piece==1 && side!=front) || (piece==2 && side==front) || piece==3) continue;
        const float x=side*rim;
        const Vec3 top=path.at(0,x,rise);
        member(path.at(0,x,base),path.at(1,x,base),spec.num("chord",.03f));
        member(top,path.at(1,x,base),spec.num("diagonal",.03f));
        if (detail) {
            member(path.at(0,x,rail),path.at(1,x,rail),spec.num("rail",.01f));
            const int posts=std::clamp(spec.integer("posts",3),0,32);
            const float width=spec.num("postWidth",.006f);
            for (int j=0;j<posts;++j) {
                const float t=spec.num("postStart",.15f)+spec.num("postPitch",.3f)*float(j);
                box(mesh,path.at(t,x,spec.num("postY",.04f)),
                    {width,spec.num("postHeight",.05f),width},color(beam),material(Metal));
            }
        }
        // The two halves of a double span meet over the shared tile seam.
        // A standalone span has one crossbar between its own two peaks.
        if (front>0 && (piece==1 || piece==2 || side>0))
            member(top,path.at(0,piece==1 || piece==2 ? -side*.5f : -x,rise),spec.num("tie",.03f));
    }
}

// Reuse the exact road and rail centrelines. A ribi bend may represent
// a straight diagonal, a transition or an ordinary turn on a hub.
struct BridgeAxis {
    Vec3 center{}, along{1,0,0}, in{}, out{};
    RoadBend bend{};
    float length=1;
    float grade=0;
    bool active=false;
    Vec3 transverse() const { return cross(along,{0,1,0}); }
    RoadPose at(float x) const {
        if (bend.express) return bend.sample({},in,out,x+.5f);
        return {center+along*(x*length),along};
    }
};

BridgeAxis bridgeAxis(grund_t *layer, const weg_t *w) {
    BridgeAxis a;
    a.active=true;
    const auto geometry=wayGeometry(layer,w);
    const int bits=geometry.bits;
    const bool road=w->get_waytype()==road_wt;
    if (road && (bits&5) && (bits&10)) a.bend=roadBend(layer,w);
    if (a.bend.express) {
        a.in=geometry.outward((bits&1)?0:2)*-1.f;
        a.out=geometry.outward((bits&2)?1:3);
        auto mid=a.at(0);
        a.center=mid.position;
        a.along=mid.forward;
    } else if (w->is_close_diagonal()) {
        auto leg=wayGeometry(layer,w,1);
        a.along=leg.outward((leg.bits&1)?0:2);
    } else if (geometry.center.x!=.5f) {
        a.center=geometry.center-Vec3{.5f,0,.5f};
        a.along=geometry.outward((bits&2)?1:3);
        a.length=.70710678f;
    } else {
        a.along=(bits&5)?Vec3{0,0,1}:Vec3{1,0,0};
        Vec3 d=a.along*.5f;
        a.grade=surface(layer,.5f+d.x,.5f+d.z,true)-surface(layer,.5f-d.x,.5f-d.z,true);
    }
    return a;
}

bool bridgeTraffic(const weg_t *w) {
    if (!w || !w->get_desc()) return false;
    const auto &type=form(wayForms,w->get_desc()->get_name()).kind;
    return type.empty() || type=="way" || type=="road" || type=="highway";
}

struct BridgeSeat {
    int panel=-1, length=0;
    float base=0, rib=0, opposite=0;
    bool onDeck=false, painted=false;
    int level=0, pairedOffset=0;
};

// Sprite selectors flank the bridge. They identify the panel, whereas
// the running way supplies the elevation and width of the actual deck.
BridgeSeat bridgeSeat(const grund_t *g, bool ns, bool front, std::string_view id) {
    const auto &style=rules("span",id);
    const SpanPattern shape(style.get("panels"));
    if (!shape.length || (shape.length<3 && style.is("shape","stayed"))) return {};
    const auto origin=g->get_pos();
    auto at=[&](int along,int across,int z) -> grund_t * {
        if (z<-128 || z>127) return nullptr;
        return map->lookup(koord3d(sint16(origin.x+(ns?across:along)),
                                   sint16(origin.y+(ns?along:across)),sint8(z)));
    };
    auto ribAt=[&](int along,int across,int z,bool foreground) -> int {
        if (auto layer=at(along,across,z)) {
            for (uint8 i=0;i<2;i++) if (auto w=layer->get_weg_nr(i)) {
                if (!w->get_desc()) continue;
                const auto &part=rules("way",w->get_desc()->get_name());
                if (part.is("span",id) && part.has("bridgePart") && part.integer("piece")==(foreground?1:2))
                    return w->get_ribi_unmasked();
            }
        }
        return 0;
    };
    const auto span=shape.find(origin.z,ns,[&](int x,int z){return ribAt(x,0,z,front);});
    if (span.panel<0) return {};
    // Opposite sides may use different valid heights at their inner panels.
    // Check both directions so rotating the map preserves the pairing.
    int inward=front?-1:1, width=0;
    const int limit=std::clamp(style.integer("searchWidth",4),1,32);
    for (int step : {inward,-inward}) {
        for (int n=1;n<=limit;++n) {
            if (shape.matches(span.panel,span.level,ns,[&](int x,int z){return ribAt(x,step*n,z,!front);})) {
                width=n;
                inward=step;
                break;
            }
        }
        if (width) break;
    }
    const float direction=float(ns?-inward:inward);
    BridgeSeat seat{span.panel,shape.length,height(span.level),direction*style.num("looseOffset",.35f)};
    // Reference the foot of the entire span. Prefer a deck at the same
    // level, then successively lower and higher levels within tolerance.
    const int tolerance=std::clamp(style.integer("deckTolerance",1),0,16);
    for (int i=0;i<=2*tolerance;++i) {
        const int dz=(i%2)?-(i+1)/2:i/2;
        auto layer=at(-span.panel,inward,span.level+dz);
        if (!layer) continue;
        for (uint8 k=0;k<2;++k) {
            auto w=layer->get_weg_nr(k);
            if (!bridgeTraffic(w) || w->get_ribi_unmasked()!=(ns?5:10)) continue;
            const auto name=w->get_desc()->get_name();
            const auto &profile=form(wayForms,name);
            const bool road=w->get_waytype()==road_wt;
            const bool slab=road ? profile.piece && (rules("way",name).has("fullDeck") ||
                                                     rules("family",profile.family).has("fullDeck"))
                                 : railYardWay(name);
            const float half=slab?.5f:(road?roadDeck:trackDeck);
            seat.base=surface(layer,.5f,.5f,true);
            seat.rib=direction*(1.f-half-style.num("rim",.01f));
            seat.onDeck=true;
            if (style.is("shape","stayed")) {
                const int offset=std::clamp(style.integer("girderLevel",-2),-32,32);
                auto girder=at(0,inward,span.level+dz+offset);
                if (girder) for (uint8 j=0;j<2;++j) if (auto beam=girder->get_weg_nr(j))
                    if (beam->get_desc() && rules("way",beam->get_desc()->get_name()).has("paintedWeb"))
                        seat.painted=true;
            }
            break;
        }
        if (seat.onDeck) break;
    }
    seat.opposite=front && width ? direction*float(width)-seat.rib : seat.rib;
    seat.level=span.level;
    seat.pairedOffset=inward*width;
    return seat;
}

// Automatic columns would hang from a girder or punctuate an open arch.
// Only suppress them on the matching deck.
bool suspendedDeck(const grund_t *deck, bool stayed) {
    for (koord delta : {koord(1,0),koord(-1,0),koord(0,1),koord(0,-1)}) {
        const bool ns=delta.x!=0;
        bool aligned=false;
        for (uint8 k=0;k<2;++k) if (auto w=deck->get_weg_nr(k))
            if (w->get_ribi_unmasked()==(ns?5:10) && bridgeTraffic(w)) aligned=true;
        if (!aligned) continue;
        auto plan=map->access(deck->get_pos().get_2d()+delta);
        if (!plan) continue;
        for (unsigned i=0;i<plan->get_boden_count();++i) {
            auto part=plan->get_boden_bei(i);
            for (uint8 k=0;k<2;++k) if (auto w=part->get_weg_nr(k)) {
                if (!w->get_desc()) continue;
                const auto &member=rules("way",w->get_desc()->get_name());
                const auto id=member.get("span");
                if (id.empty() || !member.has("bridgePart") ||
                    !rules("span",id).is("shape",stayed?"stayed":"arch")) continue;
                const auto seat=bridgeSeat(part,ns,member.integer("piece")==1,id);
                // Keep independent crossings on the outside of a span.
                if (seat.onDeck && seat.rib*float(delta.x-delta.y)>0 &&
                    std::abs(seat.base-surface(deck,.5f,.5f,true))<.01f) return true;
            }
        }
    }
    return false;
}

// Scenic bridge parts occupy separate levels in the pak. Only generate
// members between levels. The road/rail renderer owns the running deck.
bool bridgeDetail(Mesh &mesh, grund_t *g, const std::string &kind, std::string_view name,
                  Vec3 p, Vec3 dir, Vec3 side, bool detail) {
    const bool pier=kind=="pier", arch=kind=="arch", girder=kind=="girder";
    if (!pier && !arch && !girder && kind!="truss") return false;
    const auto &part=rules("way",name);
    if (!part.has("bridgePart")) return false;

    // A pak can alternate actual and transparent piers in diagonal slots.
    const auto skip=part.get("skipDiagonal");
    if (pier && (skip=="even" || skip=="odd")) {
        for (uint8 i=0;i<2;i++) if (auto w=g->get_weg_nr(i)) {
            if (w->get_desc() && w->get_desc()->get_name()==name && w->calc_diagonal()) {
                const int bits=w->get_ribi_unmasked();
                if ((bits==6 || bits==12)==(skip=="even")) return true;
            }
        }
    }

    const auto profile=wayForms.find(name);
    const int piece=profile!=wayForms.end() && profile->second.piece ?
                    profile->second.piece:part.integer("piece");
    const bool tower=part.has("tower");
    const bool back=piece==2, front=piece==1, middle=piece==3;
    float gap=100, nearest=100, below=100, base=100;
    int traffic=0, lowerTraffic=0;
    bool stacked=false, supported=false, currentRoad=false;
    BridgeAxis upper,lower,through;
    float edge=trackDeck;
    auto plan=map->access(g->get_pos().get_2d());
    for (unsigned i=0;i<plan->get_boden_count();++i) {
        auto layer=plan->get_boden_bei(i);
        float dy=surface(layer,.5f,.5f,true)-p.y;
        if (dy>.08f) nearest=std::min(dy,nearest);
        if (dy<-.08f && -dy<base) {
            base=-dy;
            supported=false;
            lowerTraffic=0;
            through={};
        }
        for (uint8 k=0;k<2;++k) if (auto w=layer->get_weg_nr(k)) {
            auto desc=w->get_desc();
            if (!desc || (layer==g && desc->get_name()==name)) continue;
            const auto &type=form(wayForms,desc->get_name()).kind;
            if (type=="pier") {
                if (dy>.08f && dy<gap) {
                    gap=dy;
                    stacked=true;
                    upper=bridgeAxis(layer,w);
                }
                if (-dy==base) supported=true;
                continue;
            }
            if (!bridgeTraffic(w)) continue;
            if (dy>.08f && dy<=gap) {
                // A diagonal deck does not pass through the tile centre.
                gap=dy;
                stacked=false;
                upper=bridgeAxis(layer,w);
                if (layer->has_two_same_waytype_ways()) upper.center={};
                if (girder || pier) edge=w->get_waytype()==road_wt?roadDeck:trackDeck;
            }
            if (dy>.08f) continue;
            if (-dy<=below) {
                below=-dy;
                lower=bridgeAxis(layer,w);
                if ((!girder && !pier) || tower) edge=w->get_waytype()==road_wt?roadDeck:trackDeck;
            }
            if (layer==g) {
                currentRoad=true;
                traffic|=w->get_ribi_unmasked();
                through=lower;
            }
            if (-dy==base) {
                lowerTraffic|=w->get_ribi_unmasked();
                through=lower;
            }
        }
    }
    if (gap>99) gap=nearest<99?nearest:part.num("clearance",.45f);
    if (pier && !tower && !g->ist_karten_boden() && base<99 && !supported && !currentRoad) {
        // An elevated decorative way has no slab of its own. Continue the
        // columns down to the first occupied level instead of hanging in air.
        p.y-=base;
        gap+=base;
        traffic|=lowerTraffic;
    }
    BridgeSeat seat;
    const auto spanId=part.get("span");
    const auto &spanStyle=rules("span",spanId);
    const bool stayed=!spanId.empty() && spanStyle.is("shape","stayed");
    if (!spanId.empty() && (stayed || (arch && spanStyle.is("shape","arch")))) {
        seat=bridgeSeat(g,dir.z!=0,front,spanId);
        if (seat.panel>=0) {
            lower={};
            p.y=seat.base;
        }
    }
    const bool shaft=pier && !tower;
    const auto &path=(shaft || girder)?upper:lower;
    const Vec3 offset=path.center;
    if (path.active) {
        dir=path.along;
        side=path.transverse();
    }
    const size_t first=mesh.size();
    auto block=[&](Vec3 q,Vec3 size,unsigned rgb,Surface mat=Concrete) {
        if (!shaft && path.bend.express && size.x>.9f) {
            const int count=detail?8:4;
            for (int i=0;i<count;i++)
                box(mesh,q+Vec3{(float(i)+.5f)/float(count)-.5f,0,0},
                    {1.f/float(count),size.y,size.z},color(rgb),material(mat));
            return;
        }
        box(mesh,q,size,color(rgb),material(mat));
    };
    // Rectangular hollow section. End faces are inside the adjoining members.
    auto beam=[&](Vec3 a,Vec3 b,float width,unsigned rgb,Surface mat=Paint) {
        Vec3 d=normalize(b-a);
        Vec3 u=normalize(cross(d,std::abs(d.y)>.9f?Vec3{0,0,1}:Vec3{0,1,0}))*(width*.5f);
        Vec3 v=cross(d,u);
        Vec3 c[]={u+v,v-u,(u+v)*-1,u-v};
        for (int i=0;i<4;i++) {
            auto j=(i+1)%4;
            quad(mesh,a+c[i],a+c[j],b+c[j],b+c[i],color(rgb),material(mat));
        }
    };
    float facing=side.x+side.z;
    if (std::abs(facing)<.001f) facing=side.x;
    float sign=((facing>0)!=back)?1.f:-1.f;
    const auto &bent=rules("bent",part.get("bent","standard"));
    auto dimension=[&](std::string_view key,float fallback) {
        return part.num(key,bent.num(key,fallback));
    };
    auto tint=[&](std::string_view key,unsigned fallback) {
        return part.color(key,bent.color(key,fallback));
    };
    const unsigned stone=tint("stone",0xaaaaaa), cap=tint("cap",0xcccccc);
    if (stayed && seat.panel>=0) {
        const Vec3 foot=p+side*(seat.rib+std::copysign(spanStyle.num("groundOffset",.13f),seat.rib));
        const auto ground=map->lookup_kartenboden(koord(sint16(foot.x),sint16(foot.z)));
        const float bottom=ground && !ground->hat_wege() ?
            surface(ground,foot.x-std::floor(foot.x),foot.z-std::floor(foot.z))-p.y:0.f;
        stayedPanel(mesh,spanStyle,seat.length,seat.panel,seat.rib,bottom,seat.painted,detail,beam);
    } else if (seat.panel>=0) {
        archPanel(spanStyle,seat.length,seat.panel,seat.rib,seat.opposite,
            [&](Vec3 q,Vec3 size,unsigned rgb){block(q,size,rgb,Paint);},beam);
        if (!seat.onDeck && (seat.panel==0 || seat.panel==seat.length-1)) {
            // A freestanding display rib can stand on land without a road.
            auto ground=map->lookup_kartenboden(g->get_pos().get_2d());
            if (ground && !ground->is_water() && !ground->hat_wege()) {
                const float x=(seat.panel==0?-1.f:1.f)*(.5f-std::clamp(spanStyle.num("foot",.1f),.002f,.49f));
                const Vec3 foot=dir*x+side*seat.rib;
                const float h=p.y-surface(ground,.5f+foot.x,.5f+foot.z);
                if (h>0) block({x,-h*.5f,seat.rib},{spanStyle.num("legDepth",.15f),h+.01f,spanStyle.num("legWidth",.11f)},cap);
            }
        }
    } else if (shaft) {
        // Upper shafts start at the next level itself. Leave room for a
        // deck's underside unless the pillar carries another pillar.
        const float h=gap-(stacked?0.f:dimension("deckDepth",.065f));
        const bool portal=traffic || part.has("portal");
        if (traffic) {
            // Turn the opening with the lower traffic lane.
            dir=through.active?through.along:((traffic&5)?Vec3{0,0,1}:Vec3{1,0,0});
            side=cross(dir,{0,1,0});
            sign=EdgePair{1,0,0}.at(side)!=back?1.f:-1.f;
        }
        const bool angled=std::abs(dir.x*dir.z)>.05f;
        const Vec3 origin=traffic?through.center:offset;
        p=p+origin;
        const float axis=std::clamp(dot(offset-origin,dir),-.24f,.24f);
        // Centre the bearing and wall heads on the road/rail.
        const float spread=dimension("spread",angled?dimension("diagonalSpread",.55f):
               std::min(dimension("spreadMax",.9f),edge*2+dimension("spreadMargin",.18f)));
        const float pad=detail && !portal && !stacked && !front && !back ?
                        std::min(h*.25f,dimension("seatHeight",.02f)):0.f;
        const float thickness=std::min(h*.36f,dimension("capHeight",.06f));
        const float stem=h-pad-thickness;
        if (portal) {
            bool four=!angled && (part.has("pairedPosts") || ((traffic&5) && (traffic&10)));
            // Shift a single crosshead under the real deck centre. Only a
            // four-post bent has longitudinal ties between its two heads.
            const float rail=traffic?(angled?dimension("diagonalClear",.35f):dimension("clear",.4f)):
                angled?dimension("diagonalReach",.26f):dimension("portalHalf",edge+dimension("portalReach",.1f));
            const float length=four?dimension("portalPitch",.4f):0;
            const float head=rail*2+dimension("headMargin",.09f);
            for (int i=0;i<(four?2:1);i++) {
                float x=four?(i?length:-length):axis;
                for (float z:{-rail,rail}) {
                    if ((front || back) && z*sign<0) continue;
                    if (part.has("roundPost")) {
                        const int sides=std::clamp(bent.integer("roundSides",12),6,48);
                        const int count=detail?sides:sides/2;
                        const float radius=dimension("roundRadius",.04f);
                        auto ring=[&](int j){
                            float a=float(j)*6.2831853f/float(count);
                            return Vec3{x+std::cos(a)*radius,0,z+std::sin(a)*radius};
                        };
                        Vec3 up{0,stem,0};
                        for (int j=0;j<count;++j)
                            quad(mesh,ring(j),ring(j)+up,ring(j+1)+up,ring(j+1),color(stone),material(Concrete));
                    } else {
                        float width=dimension("postWidth",.08f);
                        block({x,stem*.5f,z},{width,stem+.006f,width},stone);
                        if (detail) {
                            const float w=width+dimension("footLip",.02f);
                            block({x,.016f,z},{w,dimension("footHeight",.036f),w},tint("foot",stone));
                        }
                    }
                    if (detail && stem>.12f) {
                        block({x,stem-.016f,z},{dimension("collarDepth",.12f),dimension("collarHeight",.034f),
                               dimension("collarWidth",.1f)},tint("collar",cap));
                        beam({x,stem-dimension("propDrop",.075f),z},
                             {x,stem,z*dimension("propRatio",.77f)},dimension("propWidth",.03f),stone,Concrete);
                    }
                }
                float wide=dimension("headDepth",.11f);
                block({x,stem+thickness*.5f,0},{wide,thickness,head},cap);
            }
            if (four) for (float z:{-rail,rail})
                block({0,h-.03f,z},{2*length-.01f,dimension("braceHeight",.05f),
                         dimension("braceWidth",.07f)},cap);
            if (part.has("stringers") && !angled && !traffic) {
                // Continue the two stringers only to another matching bent.
                // An isolated tile must not grow cantilevers into space.
                for (float end:{-.5f,.5f}) {
                    auto at=g->get_pos();
                    at.x+=int(dir.x*end*2);
                    at.y+=int(dir.z*end*2);
                    auto next=map->lookup(at);
                    if (!next) continue;
                    auto w=next->get_weg_nr(0);
                    if (!w || !w->get_desc() || name!=w->get_desc()->get_name()) continue;
                    if ((w->get_ribi_unmasked() & (dir.x!=0?10:5))==0) continue;
                    const float reach=dimension("linkLength",.45f);
                    for (float z:{-rail,rail})
                        block({end*(1.f-reach),h-.033f,z},{reach,dimension("linkHeight",.044f),
                              dimension("linkWidth",.066f)},tint("link",cap));
                }
            }
            if (part.has("lowerTie") && !traffic && h>.28f)
                block({axis,stem*dimension("tieRatio",.48f),0},
                      {dimension("postWidth",.08f),dimension("tieHeight",.034f),head},stone);
        } else if (part.has("seamPier") && (front || back) && !angled && h>0 &&
                   g->get_weg_nr(0) && ribi_t::is_single(g->get_weg_nr(0)->get_ribi_unmasked())) {
            const int bits=g->get_weg_nr(0)->get_ribi_unmasked();
            archPier(bent,bits&6?1.f:-1.f,sign,h,block,
                [&](Vec3 a,Vec3 b,Vec3 c,Vec3 d,unsigned rgb) {
                    quad(mesh,a,b,c,d,color(rgb),material(Concrete));
                });
        } else if (front || back || part.has("pairedArms")) {
            for (float s:{-1.f,1.f}) {
                if ((front || back) && s!=sign) continue;
                beam({0,0,s*dimension("armFoot",.37f)},{0,stem,s*dimension("armTop",.22f)},
                     dimension("armWidth",.11f),stone,Concrete);
                const float width=dimension("armCapWidth",.48f);
                block({0,stem+thickness*.5f,s*width*.5f},{dimension("armCapDepth",.16f),thickness,width},cap);
            }
        } else {
            const float flare=dimension("flareRatio",-1.f);
            const float straight=dimension("stemDepth",.15f);
            const float depth=angled?dimension("diagonalDepth",straight):straight;
            const float width=dimension("stemWidth",spread*dimension("stemRatio",.65f));
            block({0,stem*.5f,0},{depth,stem+.004f,width},stone);
            if (flare>=0 && flare<1) for(float s:{-.5f,.5f}) {
                Vec3 a{0,stem*flare,width*s},b{0,stem,spread*.94f*s},c{0,stem,width*s};
                Vec3 d{depth*s,0,0};
                triangle(mesh,a+d,b+d,c+d,color(stone),material(Concrete));
                triangle(mesh,a-d,c-d,b-d,color(stone),material(Concrete));
                quad(mesh,a-d,b-d,b+d,a+d,color(tint("flare",stone)),material(Concrete));
            }
            if (detail) block({0,.015f,0},{depth+dimension("plinthDepthLip",.044f),dimension("plinthHeight",.035f),
                              width+dimension("plinthWidthLip",.046f)},tint("plinth",stone));
            block({0,stem+thickness*.5f,0},{depth+dimension("capLip",.034f),thickness,dimension("capWidth",spread)},cap);
            if (pad>0) {
                const int n=std::clamp(part.integer("seatCount",bent.integer("seatCount",2)),0,16);
                const float pitch=dimension("seatPitch",.22f);
                for (int j=0;j<n;j++) block({0,h-pad*.5f,(float(j)-float(n-1)*.5f)*pitch},
                        {dimension("seatDepth",.13f),pad,dimension("seatWidth",.1f)},tint("seat",stone),Metal);
            }
        }
    } else {
        if (girder) p.y+=gap;
        else if (below<1.02f) p.y-=below;
        // A continuous run of arch tiles describes one parabolic bow.
        // Limit the neighbourhood query for very long player-built viaducts.
        const auto &profileShape=rules("profile",part.get("bridgeProfile",
                tower?"singleTower":girder?"plateGirder":arch?"shortArch":"openTruss"));
        auto measure=[&](std::string_view key,float fallback) {
            return part.num(key,profileShape.num(key,fallback));
        };
        auto countOf=[&](std::string_view key,int fallback,int limit) {
            return std::clamp(part.integer(key,profileShape.integer(key,fallback)),0,limit);
        };
        auto paint=[&](std::string_view key,unsigned fallback) {
            return part.color(key,profileShape.color(key,fallback));
        };
        const int range=countOf("searchLength",16,64);
        const int search=countOf("searchWidth",4,32);
        auto run=[&](int step,auto at,std::string_view target) {
            if (std::abs(dir.x*dir.z)>.01f) return 0;
            int length=0;
            const bool separate=rules("way",target).has("separateEnds");
            const int forward=dir.x!=0?2:4, backward=dir.x!=0?8:1;
            auto connected=[&](grund_t *layer,int bits) {
                for (uint8 i=0;i<2;i++) if (auto w=layer->get_weg_nr(i))
                    if (w->get_desc() && w->get_desc()->get_name()==target &&
                        (!separate || (w->get_ribi_unmasked()&bits))) return true;
                return false;
            };
            auto current=map->lookup(at);
            while (length<range && current && connected(current,step>0?forward:backward)) {
                at.x+=step*int(dir.x);
                at.y+=step*int(dir.z);
                current=map->lookup(at);
                if (!current || !connected(current,step>0?backward:forward)) break;
                ++length;
            }
            return length;
        };
        int left=arch?run(-1,g->get_pos(),name):0, right=arch?run(1,g->get_pos(),name):0;
        float span=1.f+float(left+right);
        const unsigned rgb=paint("beamTint",0xc0c0c0);
        const auto pair=part.get("bridgePair");
        // Junction sprites can swap sides. Match by the declared pair
        // instead of descriptor spelling and emit each cross-member once.
        bool paired=false;
        int archWidth=0;
        if (!pair.empty() && arch && front && std::abs(side.x*side.z)<.01f) {
            // A multi-track arch can span intermediate unadorned tiles.
            // Let one outer rib build the ties, and only to its own mate.
            auto at=g->get_pos();
            for (int count=1;count<=search && !archWidth;++count) {
                at.x-=int(side.x*sign);
                at.y-=int(side.z*sign);
                auto other=map->lookup(at);
                if (!other) continue;
                for (uint8 i=0;i<2;i++) if (auto w=other->get_weg_nr(i)) {
                    if (!w->get_desc()) continue;
                    std::string_view peer=w->get_desc()->get_name();
                    const auto &mate=rules("way",peer);
                    if (mate.is("bridgePair",pair) && mate.integer("piece")==2 &&
                        run(-1,at,peer)==left && run(1,at,peer)==right)
                        archWidth=count;
                }
            }
        }
        if (!pair.empty() && kind=="truss" && (back || front) && std::abs(side.x*side.z)<.01f) {
            for (float step:{-sign,sign}) {
                auto at=g->get_pos();
                at.x+=int(side.x*step);
                at.y+=int(side.z*step);
                auto other=map->lookup(at);
                if (!other) continue;
                for (uint8 i=0;i<2;i++) if (auto w=other->get_weg_nr(i)) {
                    if (!w->get_desc()) continue;
                    std::string_view peer=w->get_desc()->get_name();
                    if (rules("way",peer).is("bridgePair",pair)) {
                        sign=-step;
                        paired=true;
                    }
                }
                if (paired) break;
            }
        }
        for (float s:{-1.f,1.f}) {
            if ((back || front) && sign!=s) continue;
            // Seat each rib at the edge of the actual ribbon deck.
            // A middle bow or mast between the lanes is a single central rib.
            // Keep the two flanking ribs if a lane passes directly below.
            const bool central=middle && (tower || arch) && (!lower.active || below>=1.02f);
            if (central && s<0) continue;
            float z=central?0:(edge+measure("offset",girder?-.04f:.01f))*s;
            if (tower) {
                const float height=measure("height",.9f);
                const int stays=countOf("count",4,16);
                block({0,height*.5f+measure("base",-.045f),z},
                      {measure("depth",.075f),height,measure("width",.07f)},cap);
                const float reach=measure("reach",.48f);
                for(float x:{-reach,reach}) for(int j=0;j<(detail?stays:(stays+1)/2);++j)
                    beam({0,height-measure("tip",.085f)-float(j)*measure("pitch",.08f),z},
                         {x*(1-float(j)*measure("step",.18f)),measure("anchorY",.01f),z},
                         measure("wire",.008f),paint("cable",stone),Metal);
            } else if (girder) {
                const bool concrete=part.has("solidGirder");
                const float width=concrete?measure("concreteWidth",.12f):measure("steelWidth",.02f);
                const float y=measure("centreY",-.09f);
                block({0,y,z},{1,measure("depth",.1f),width},rgb,concrete?Concrete:Paint);
                if (!concrete) {
                    const float lo=measure("bottom",-.14f), hi=measure("top",-.05f);
                    for(float h:{lo,hi}) block({0,h,z},{1,measure("flangeHeight",.014f),measure("flangeWidth",.07f)},rgb,Paint);
                    const int count=countOf("stiffeners",6,48);
                    if (detail) for(int i=0;i<count;i++) {
                        const float x=(float(i)+.5f)/float(count)-.5f;
                        if (part.has("slantWeb")) {
                            const float d=measure("slant",.08f), side=z+s*measure("slantOffset",.017f);
                            beam({x-d,lo,side},{x+d,hi,side},measure("slantWidth",.013f),rgb);
                        } else block({x,y,z},{measure("ribDepth",.011f),hi-lo,measure("ribWidth",.057f)},rgb,Paint);
                    }
                }
            } else if (kind=="truss") {
                const float rise=measure("rise",.4f);
                block({0,.007f,z},{1,measure("chordHeight",.045f),measure("chordWidth",.05f)},rgb,Paint);
                block({0,rise,z},{1,measure("topHeight",.035f),measure("topWidth",.04f)},rgb,Paint);
                const float railY=measure("railY",.046f);
                block({0,railY,z},{1,measure("railHeight",.056f),measure("railWidth",.022f)},paint("handrail",cap));
                for(float x:{-.5f,.5f})
                    beam({x,.018f,z},{0,rise,z},measure("diagonal",.035f),rgb);
                if (detail) {
                    block({0,rise-.016f,z},{measure("jointDepth",.092f),measure("jointHeight",.059f),
                          measure("jointWidth",.046f)},rgb,Paint);
                    const int posts=countOf("posts",5,32);
                    for (int j=0;j<posts;j++) block({(float(j)-float(posts-1)*.5f)*measure("postPitch",.18f),railY,z},
                        {measure("postDepth",.008f),measure("postHeight",.059f),measure("postWidth",.028f)},
                        paint("post",stone),Metal);
                }
                if (paired && sign>0) {
                    float opposite=-1.f-z;
                    const float tie=measure("tie",.04f), lattice=measure("lattice",.02f);
                    block({0,rise,-.5f},{tie,tie,1+2*z},rgb,Paint);
                    for (float x:{-.5f,.5f}) {
                        beam({0,rise,z},{x,rise,-.5f},lattice,rgb);
                        beam({0,rise,opposite},{x,rise,-.5f},lattice,rgb);
                    }
                    const float reach=measure("floorBeamX",.43f);
                    if (detail) for (float x:{-reach,reach})
                        block({x,measure("floorBeamY",-.046f),-.5f},
                              {measure("floorBeamDepth",.045f),measure("floorBeamHeight",.036f),1+2*z},rgb,Paint);
                }
            } else {
                block({0,.012f,z},{1,measure("chordHeight",.06f),measure("chordWidth",.05f)},rgb,Paint);
                const float rise=std::min(measure("riseLimit",.8f),measure("rise",.36f)+measure("risePerTile",.05f)*span);
                const float baseY=measure("base",.035f), ribWidth=measure("ribWidth",.03f);
                const float wire=measure("hangerWidth",.01f);
                const int n=std::max(1,span>2?countOf(detail?"segments":"lodSegments",4,32):
                                                countOf(detail?"shortSegments":"shortLodSegments",8,32));
                const int spacing=countOf("barEvery",2,32);
                auto curve=[&](float x) {
                    float t=(x+.5f+float(left))/span;
                    return baseY+rise*4*t*(1-t);
                };
                for(int i=0;i<n;i++) {
                    float x=float(i)/float(n)-.5f, x1=float(i+1)/float(n)-.5f;
                    Vec3 a{x,curve(x),z}, b{x1,curve(x1),z};
                    beam(a,b,ribWidth,rgb);
                    if (i || left) {
                        bool diagonal=part.is("bracing","diagonal");
                        beam(a,{diagonal?x1:x,measure("hangerY",.022f),z},wire,paint("hangerTint",rgb));
                        if (part.is("bracing","cross")) {
                            beam(a,{x1,measure("braceY",.021f),z},measure("braceWidth",.014f),rgb);
                            if(detail) beam(b,{x,measure("braceY",.021f),z},wire,rgb);
                        }
                    }
                    if (!spacing || i%spacing) continue;
                    if (front && archWidth && a.y>measure("barStart",.36f))
                        block({x,a.y,-sign*float(archWidth)*.5f},{measure("barWidth",.025f),measure("barHeight",.025f),
                              float(archWidth)+2*std::abs(z)},rgb,Paint);
                    if (detail && !front && !back && !central && a.y>measure("tieStart",.34f))
                        block({x,a.y,z*.5f},{measure("tieWidth",.016f),measure("tieHeight",.018f),std::abs(z)},rgb,Paint);
                }
            }
        }
    }
    auto rotate=[&](Vec3 v){return dir*v.x+Vec3{0,v.y,0}+side*v.z;};
    for (size_t i=first;i<mesh.size();++i) {
        auto &v=mesh[i];
        if (!shaft && path.active) {
            const auto pose=path.at(v.p.x);
            const Vec3 normal=cross(pose.forward,{0,1,0});
            v.p=p+pose.position+normal*v.p.z+Vec3{0,v.p.y+path.grade*v.p.x,0};
            v.n=normalize(pose.forward*(v.n.x/path.length-v.n.y*path.grade)+
                          normal*v.n.z+Vec3{0,v.n.y,0});
        } else {
            v.p=p+rotate(v.p);
            v.n=rotate(v.n);
        }
    }
    return true;
}
