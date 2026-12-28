// Included from streets.h inside s3d. A tile has one section per connected
// edge. Connections use the simulation's N/E/S/W order, including both legs
// when OTRP puts two independent diagonal tracks on one tile.
struct RailJoins {
    // Each entry holds the actual switch routes on the opposite side of
    // one tile edge. The same information drives vehicles, rails and decks.
    int neighbor[4] = {};
    // At a straight-to-diagonal seam both tiles store the transverse
    // edge of the corner, plus one. A straight can turn at either end.
    int turn[4] = {};
    float inset[4] = {};
    int gradeEdge = 0; // Shared tram approach to a ramp, edge plus one.
    bool transition() const {
        return turn[0] || turn[1] || turn[2] || turn[3] ||
               inset[0]>0 || inset[1]>0 || inset[2]>0 || inset[3]>0;
    }
    bool trimmed(int k) const { return inset[k]>0 || inset[(k+1)%4]>0; }
    RoadBend hairpin(int k) const {
        RoadBend bend{true};
        for (int edge:{k,(k+1)%4}) {
            bend.inset[edge]=inset[edge];
            if (diagonal(edge,k,false)) bend.diagonalEdges|=1<<edge;
        }
        return bend;
    }
    bool diagonal(int edge,int corner,bool native) const {
        if (turn[edge]) return false; // The far end of a terminal has no through route.
        if (!neighbor[edge]) return native;
        return (neighbor[edge] & (1<<((corner+2)%4)))!=0;
    }
};
struct RailTile {
    WaySpan arm[4];
    RailJoins joins{};
};

struct RailStyle {
    float gauge, bed, end, pitch;
    unsigned ballast, tie;
    Surface ties, surface;
    bool embedded, paved, ladder, yellow;
    // Resolved once per tile, valid for the current rules revision.
    const PathSection *bedShape=nullptr, *head=nullptr, *farHead=nullptr, *closeHead=nullptr;
    float web=.00056f, webDrop=.0016f;
    unsigned webTone=0x705141;
    float tieWidth=.0082f, shoulder=.046f, slabPitch=.1667f, ladderPitch=.065f;
    bool bufferStop=false;

    float bedHeight() const { return embedded ? roadSurface : paved ? .037f : .029f; }
};

inline RailStyle railStyle(std::string_view id, bool narrow, bool street, bool tram, unsigned colorHint) {
    const auto &r=rules("way",id);
    const auto &dim=rules("profile",narrow?"narrow":"rail");
    const bool wood=narrow || r.is("ties","wood"), steel=r.is("ties","steel");
    const auto &finish=rules("profile",wood?"timber":"concrete");
    const bool paved=(tram && !r.has("openTram")) || r.has("railSlab");
    const auto mat=r.get("railSurface");
    const Surface surface=mat=="grass" ? Grass : mat=="pavers" ? Pavers :
                          mat=="asphalt" ? Asphalt : paved ? Concrete : Gravel;
    unsigned ballast=r.color("ballast",finish.color("ballast",0x868585));
    if (paved) ballast=r.color("pavedTone",0xaaa59d);
    const auto tie=r.color("tieCoating",r.color(wood?"timberTone":"tieTone",finish.color("tieTone",0xb9b7ad)));
    // Preserve clearance around the web, then ensure the bed always
    // extends beyond each sleeper. Bad input must not yield zero pitch.
    const float gauge=std::clamp(r.num("gauge",dim.num("gauge",narrow?.015f:.020f)),.005f,.10f);
    const float end=std::clamp(r.num("tieEnd",dim.num("tieEnd",narrow?.037f:.047f)),gauge+.005f,.15f);
    const float bed=std::clamp(r.num("bed",dim.num("bed",narrow?.051f:.068f)),end,.18f);
    const float pitch=std::clamp(r.num("tiePitch",finish.num("tiePitch",.023f)),.005f,.50f);
    RailStyle s{gauge,bed,end,pitch,colorHint?colorHint:ballast,tie,
                wood?Bark:steel?Metal:Concrete,surface,street,paved,r.has("ladder"),r.has("railYellow")};
    auto name=r.get("headShape",dim.get("headShape"));
    s.bedShape=pathSection(r.get("bedShape",dim.get("bedShape")));
    if ((s.head=pathSection(name))) {
        const auto &head=rules("section",name);
        s.farHead=pathSection(name,"far");
        if (!s.farHead) s.farHead=s.head;
        s.closeHead=pathSection(name,"close");
        s.web=std::clamp(head.num("web",s.web),.0001f,.004f);
        s.webDrop=std::clamp(head.num("webDrop",s.webDrop),0.f,.005f);
        s.webTone=head.color("webTone",s.webTone);
    }
    s.tieWidth=std::clamp(r.num("tieWidth",.0082f),.001f,pitch);
    s.shoulder=std::clamp(r.num("bedShoulder",paved?.008f:.046f),.001f,.15f);
    s.slabPitch=std::clamp(r.num("slabPitch",s.slabPitch),.005f,1.f);
    s.ladderPitch=std::clamp(r.num("ladderPitch",s.ladderPitch),.005f,.50f);
    s.bufferStop=r.has("bufferStop");
    return s;
}

// Pair index for adjacent edges k and k+1. The two through lines are
// encoded separately. A T sprite is a pair of turnouts, never a rail ending
// dead against a perpendicular rail. See weg_t::select_switch_image().
inline int railRoutes(int bits, int frame, std::string_view name) {
    int routes = ((bits&5)==5 ? 16 : 0) | ((bits&10)==10 ? 32 : 0);
    int bends = 0;
    for (int k=0;k<4;k++) {
        const int pair=(1<<k)|(1<<((k+1)%4));
        if ((bits&pair)==pair) bends |= 1<<k;
    }
    if (!routes || !bends) return routes|bends;
    if (frame>=16 && frame<26)
        return routes | (bends & (frame<21 ? 5 : 10));
    if (frame>=26 && frame<36) {
        // Extended Y turnout, or a three-way switch whose trunk is the
        // non-through arm of the T shape encoded in the image number.
        const int trunk[] = {1,0,3,2};
        const int shape = (frame-26)%5;
        if (bits!=15) return bends;
        if (shape<4) {
            const int t=trunk[shape];
            return ((t&1)?32:16) | (1<<t) | (1<<((t+3)%4));
        }
    }
    // Some four-way images depict two independent straight lines.
    if (bits==15 && rules("way",name).has("crossingOnly")) return routes;
    return routes|bends;
}

inline float railArm(std::string_view name) {
    // The same control arm is used by the rails and the rolling stock.
    return std::clamp(rules("way",name).num("bendArm",.2357f),.05f,.45f);
}

using RailBend = PathBend;

inline Vec3 railAxis(int edge) {
    const Vec3 axis[]={{0,0,-1},{1,0,0},{0,0,1},{-1,0,0}};
    return axis[edge];
}

struct RailTransition : DiagonalCurve {
    using DiagonalCurve::DiagonalCurve;

    template<class Func>
    void sections(bool straight,bool reverse,int count,Func visit) const {
        Vec3 previous,side;
        for (int i=0;i<=count;i++) {
            const int n=reverse ? count-i : i;
            const float u=float(n)/float(count);
            const float t=straight ? split*u : split+(1-split)*u;
            const auto p=path.sample(t);
            const auto position=seam+p.position;
            const auto normal=cross(p.forward,{0,1,0})*(reverse?-1.f:1.f);
            if (i) visit(WaySpan{previous,position,side,normal},i-1);
            previous=position;
            side=normal;
        }
    }
};

// Fittings and overhead wires are placed from the centre of the way out
// to each connected edge. On the corner the two arms share one midpoint.
inline WaySpan railFittingSpan(const RailTile &tile,int bits,int edge,float start=0,float end=1) {
    const bool straight=bits==5 || bits==10 || bits==(1<<edge);
    const int corner=(bits&(1<<((edge+1)%4))) ? edge : (edge+3)%4;
    if (!straight && tile.joins.trimmed(corner)) {
        const int other=corner==edge ? (edge+1)%4 : corner;
        const auto bend=tile.joins.hairpin(corner);
        const auto in=railAxis(other)*-1,out=railAxis(edge);
        const auto center=tile.arm[edge].b-out*.5f;
        const auto a=bend.sample(center,in,out,.5f+.5f*start);
        const auto b=bend.sample(center,in,out,.5f+.5f*end);
        return {a.position,b.position,cross(a.forward,{0,1,0}),cross(b.forward,{0,1,0})};
    }
    int entry=edge;
    if (!straight && !tile.joins.turn[entry])
        entry=tile.joins.turn[(edge+1)%4] ? (edge+1)%4 : (edge+3)%4;
    const int turn=tile.joins.turn[entry];
    if (!turn) return tile.arm[edge];
    const RailTransition curve(tile.arm[entry].b,railAxis(entry)*(straight?1.f:-1.f),railAxis(turn-1));
    const float split=RailTransition::split;
    const bool reverse=!straight && edge==entry;
    auto at=[&](float t) {
        if (straight) return curve.path.sample(t*split);
        const float u=reverse ? .5f-.5f*t : .5f+.5f*t;
        return curve.path.sample(split+(1-split)*u);
    };
    const auto a=at(start),b=at(end);
    const Vec3 up{0,reverse?-1.f:1.f,0};
    return {curve.seam+a.position,curve.seam+b.position,cross(a.forward,up),cross(b.forward,up)};
}

// An unchanged half uses one span for all 'count' steps. Supply both
// the start step and span length so truss panels keep their phase.
template<class Func>
inline void railStraightSections(const RailTile &tile,int k,int count,Func visit) {
    for (int edge:{k,k+2}) {
        const auto &a=tile.arm[edge];
        const bool reverse=edge==k;
        const int turn=tile.joins.turn[edge];
        if (!turn) {
            visit(reverse ? WaySpan{a.b,a.a,a.endSide*-1,a.side*-1} : a,reverse?0:count,count);
            continue;
        }
        const RailTransition curve(a.b,railAxis(edge),railAxis(turn-1));
        curve.sections(true,reverse,count,[&](const WaySpan &p,int i) {
            visit(p,reverse?i:i+count,1);
        });
    }
}

// A ladder of facing turnouts shares a 45-degree tangent on the
// crossover, without changing the tangent of either through track. The
// switch frame, not just the presence of a perpendicular leg, decides.
inline RailBend railCurve(Vec3 a,Vec3 b,Vec3 in,Vec3 out,float arm,bool start45,bool end45) {
    const auto chord=(b-a)*(1.f/3.f);
    return {a,b,a+(start45?chord:in*arm), b-(end45?chord:out*arm)};
}

inline RailBend railCorner(const RailTile &tile,int k,float arm) {
    const int j=(k+1)%4;
    const auto &a=tile.arm[k], &b=tile.arm[j];
    const bool native=dot(a.side,b.side)<-.999f;
    return railCurve(a.b,b.b,railAxis(k)*-1,railAxis(j),arm,
                     tile.joins.diagonal(k,k,native),tile.joins.diagonal(j,k,native));
}

// In a four-way slip there may be two separate crossovers. Their rails
// retain independent tangents even though their centres meet on the edge.
inline Vec3 railCornerSide(const RailTile &tile,int k,int edge) {
    const int j=(k+1)%4;
    if (tile.joins.neighbor[edge] && tile.joins.diagonal(edge,k,false)) {
        const Vec3 chord=normalize(tile.arm[edge].b-tile.arm[edge==k?j:k].b);
        return cross(chord,{0,1,0});
    }
    return tile.arm[edge].endSide;
}

template<class Func>
inline void railCornerSections(const RailTile &tile,int k,float arm,int count,Func visit) {
    const int j=(k+1)%4;
    for (int edge:{k,j}) if (int turn=tile.joins.turn[edge]) {
        const RailTransition curve(tile.arm[edge].b,railAxis(edge)*-1,railAxis(turn-1));
        curve.sections(false,edge==j,count,visit);
        return;
    }
    if (tile.joins.trimmed(k)) {
        const auto bend=tile.joins.hairpin(k);
        const auto in=railAxis(k)*-1,out=railAxis(j);
        const auto center=tile.arm[k].b+in*.5f;
        auto previous=bend.sample(center,in,out,0);
        for (int n=0;n<count;n++) {
            const auto next=bend.sample(center,in,out,float(n+1)/float(count));
            visit(WaySpan{previous.position,next.position,cross(previous.forward,{0,1,0}),
                          cross(next.forward,{0,1,0})},n);
            previous=next;
        }
        return;
    }
    const auto bend=railCorner(tile,k,arm);
    Vec3 previous=bend.a,side=railCornerSide(tile,k,k)*-1;
    for(int n=0;n<count;n++) {
        const auto next=bend.sample(float(n+1)/count);
        const auto normal=n+1==count ? railCornerSide(tile,k,j) : cross(next.forward,{0,1,0});
        visit(WaySpan{previous,next.position,side,normal},n);
        previous=next.position;
        side=normal;
    }
}

template<class Sample>
inline RoadPose railCarAlong(Sample sample,float t,float length,float distance) {
    const RoadPose axis=sample(t);
    if (length<=0) return axis;
    // A rigid car rides on two bogies. Fit the body to their chord, easing
    // back to the exact common pose where a neighbouring tile takes over.
    const float half=std::min(length*.34f,.24f);
    const float dt=half/distance;
    const auto onTrack=[&](float u) {
        const float at=std::clamp(u,0.f,1.f);
        const auto p=sample(at);
        return p.position+p.forward*((u-at)*distance);
    };
    const Vec3 rear=onTrack(t-dt),front=onTrack(t+dt);
    float blend=std::min(1.f,std::min(t,1-t)/dt);
    blend=blend*blend*(3-2*blend);
    return {axis.position+((rear-axis.position)+(front-axis.position))*(.5f*blend),
            normalize(axis.forward*(1-blend)+normalize(front-rear)*blend)};
}

inline RoadPose railCarPose(const RailBend &bend,float t,float length,float distance) {
    return railCarAlong([&](float u){return bend.sample(u);},t,length,distance);
}

inline RoadPose railTransitionPose(const RailTransition &curve,float t,float length,bool reverse) {
    // Bogies can straddle the tile boundary without a second blend.
    auto pose=railCarPose(curve.path,t,length,1.15f);
    pose.position=pose.position+curve.seam;
    if (reverse) pose.forward=pose.forward*-1;
    return pose;
}

inline RoadPose railStraightPose(Vec3 position,Vec3 center,Vec3 heading,int turn,float length) {
    const float progress=dot(position-center,heading);
    const Vec3 in=progress<0 ? heading*-1 : heading;
    const RailTransition curve(center+in*.5f,in,railAxis(turn-1));
    const float t=std::min(1.f,std::abs(progress)*2)*RailTransition::split;
    return railTransitionPose(curve,t,length,progress<0);
}

inline RoadPose railBendPose(Vec3 position, Vec3 center, Vec3 heading, Vec3 exit,
                             bool diagonal, std::string_view name, float length=0,
                             const RailJoins &joins={}) {
    const auto entry=heading-exit;
    if (dot(entry,entry)!=1 || dot(exit,exit)!=1 || dot(entry,exit)!=0)
        return {position, heading};
    auto index=[](Vec3 v) {return v.z<0 ? 0 : v.x>0 ? 1 : v.z>0 ? 2 : 3;};
    const int i=index(entry*-1), j=index(exit), k=(i+1)%4==j?i:j;
    const bool start45=joins.diagonal(i,k,diagonal),end45=joins.diagonal(j,k,diagonal);
    const Vec3 a=center-entry*.5f, b=center+exit*.5f;
    const float t=std::clamp(dot(position-a,b-a)*2,0.f,1.f);
    if (joins.trimmed(k)) {
        const auto bend=joins.hairpin(k);
        auto sample=[&](float u){return bend.sample({},entry,exit,u);};
        // A fillet advances at constant speed. Estimate its length over
        // a short chord in local coordinates for the two bogies.
        const auto chord=sample(.55f).position-sample(.45f).position;
        auto pose=railCarAlong(sample,t,length,10*std::sqrt(dot(chord,chord)));
        pose.position=pose.position+center;
        return pose;
    }
    if (start45 && end45) return {position,normalize(heading)};
    if (joins.turn[i] || joins.turn[j]) {
        const bool reverse=joins.turn[j]!=0;
        const RailTransition curve=reverse ? RailTransition(b,exit*-1,entry*-1) :
                                             RailTransition(a,entry,exit);
        const float split=RailTransition::split;
        return railTransitionPose(curve,split+(1-split)*(reverse?1-t:t),length,reverse);
    }
    const float arm=railArm(name);
    const auto bend=railCurve(a,b,entry,exit,arm,start45,end45);
    return railCarPose(bend,t,length,.7071f+.24f*arm);
}

inline void railBed(Mesh &m,const WaySpan &p,const RailStyle &s,bool detail) {
    if (s.embedded) return;
    if (s.bedShape) {
        s.bedShape->emit(m,p,0,1,0,0);
        return;
    }
    const float h=s.bedHeight();
    p.flat(m,0,s.bed*2,h,s.ballast,s.surface);
    for(float sign:{-1.f,1.f}) {
        const float outer=s.bed+s.shoulder;
        if (sign>0) p.band(m,s.bed,outer,h,-.001f,s.ballast,s.surface);
        else p.band(m,-outer,-s.bed,-.001f,h,s.ballast,s.surface);
        if (!detail) continue;
        if (s.yellow) p.flat(m,sign*(s.bed-.005f),.0045f,h+.0005f,0xf1bd47,Paint);
        if (!s.paved) p.flat(m,sign*s.gauge,.011f,h+.0003f,0x605046,Gravel);
        if (s.ladder) {
            const float x=sign*s.gauge;
            p.flat(m,x,.014f,.033f,0xbfc0b5,Concrete);
            p.band(m,x-.007f,x-.007f,.029f,.033f,0x777670,Concrete);
            p.band(m,x+.007f,x+.007f,.033f,.029f,0x777670,Concrete);
        }
    }
}

// The perimeter follows the outer shoulder of each actual route. A
// quadrant without a connecting curve closes against the through bed,
// leaving the grass visible instead of filling the entire triangle.
template<class Func>
inline void railJunctionOutline(const RailTile &tile,int bits,int routes,float arm,bool detail,
                                Func visit) {
    auto outer=[&](int edge) {
        int before=(edge+3)%4;
        bool right=(routes&(1<<edge)) && tile.joins.diagonal(edge,edge,false);
        bool left=(routes&(1<<before)) && tile.joins.diagonal(edge,before,false);
        return right==left ? tile.arm[edge].endSide : railCornerSide(tile,right?edge:before,edge);
    };
    for(int k=0;k<4;k++) if(bits&(1<<k)) {
        int j=(k+1)%4;
        while (!(bits&(1<<j))) j=(j+1)%4;
        const auto &a=tile.arm[k], &b=tile.arm[j];
        Vec3 base=a.b,side=outer(k);
        visit(k,j,a.a,base,side*-1,base,side,true);
        auto connect=[&](Vec3 p,Vec3 next) {
            visit(k,j,a.a,base,side,p,next,false);
            base=p;
            side=next;
        };
        if (routes&(1<<k)) {
            const auto bend=railCorner(tile,k,arm);
            const int steps=detail?6:3;
            for(int i=1;i<steps;i++) {
                const auto pose=bend.sample(float(i)/steps);
                connect(pose.position,cross({0,1,0},pose.forward));
            }
        } else if (j==(k+1)%4) {
            connect(a.a,a.side-b.side);
        }
        connect(b.b,outer(j)*-1);
    }
}

inline void railJunctionBed(Mesh &m,const RailTile &tile,int bits,const RailStyle &s,
                            int routes,float arm,bool detail) {
    if (s.embedded) return;
    const float h=s.bedHeight(),toe=s.bed+s.shoulder;
    const auto c=color(s.ballast), mat=material(s.surface);
    railJunctionOutline(tile,bits,routes,arm,detail,
        [&](int,int,Vec3 center,Vec3 a,Vec3 sideA,Vec3 b,Vec3 sideB,bool open) {
            const auto first=a+sideA*s.bed+Vec3{0,h,0},last=b+sideB*s.bed+Vec3{0,h,0};
            triangle(m,center+Vec3{0,h,0},last,first,c,mat);
            if (!open) quad(m,first,last,b+sideB*toe-Vec3{0,.001f,0},
                            a+sideA*toe-Vec3{0,.001f,0},c,mat);
        });
}

inline void railTies(Mesh &m,const WaySpan &p,const RailStyle &s,bool closeUp,bool turnout,
                     const WaySpan *clipA=nullptr,const WaySpan *clipB=nullptr) {
    if(s.embedded) return;
    const float length=std::hypot(p.b.x-p.a.x,p.b.z-p.a.z);
    if (length<.009f) return;
    const float pitch=s.paved?s.slabPitch:s.ladder?s.ladderPitch:s.pitch;
    int count=int(std::round(length/pitch));
    for(int i=0;i<count;i++) {
        const float t=(i+.5f)/count;
        if (s.paved) {
            if(s.surface==Concrete)
                p.flat(m,0,s.bed*2,.0375f,0x6e6d68,Plain,t-.001f/length,t+.001f/length);
            continue;
        }
        const float d=.5f*s.tieWidth/length, end=turnout?s.end+.011f:s.end;
        if (s.ladder) {
            p.flat(m,0,2*s.gauge,.031f,0x656867,Metal,t-d*.5f,t+d*.5f);
            continue;
        }
        // Clip diverging sleepers against the long stock-rail sleepers.
        // Both legs share the latter while the tracks are close together.
        float inner=end;
        for (const auto *main : {clipA,clipB}) if (main) {
            const float d0=std::abs(dot(p.at(t,0,0)-main->a,main->side));
            const float projection=std::abs(dot(p.side,main->side));
            if (projection>.1f) inner=std::min(inner,(d0-end-.002f)/projection);
        }
        if (inner<.004f-end) continue;
        p.flat(m,(inner-end)*.5f,inner+end,.033f,s.tie,s.ties,t-d,t+d);
        if (!closeUp) continue;
        for(float sign:{-1.f,1.f}) {
            const float u=t+sign*d;
            quad(m,p.at(u,-end,.029f),p.at(u,inner,.029f),p.at(u,inner,.033f),
                 p.at(u,-end,.033f),color(s.tie)*.81f,material(s.ties));
            const float x=sign<0?-end:inner;
            p.band(m,x,x,.029f,.033f,s.tie,s.ties,t-d,t+d);
            if (sign*s.gauge+.005f>inner) continue;
            p.flat(m,sign*s.gauge,.011f,.0336f,0x453c34,Metal,t-d,t+d);
            // Two spring clips share a footprint with the underlying plate.
            for(float off:{-.0043f,.0043f})
                p.flat(m,sign*s.gauge+off,.0017f,.035f,0x886f50,Metal,t-d*.5f,t+d*.5f);
        }
    }
}

inline void railHeads(Mesh &m,const WaySpan &path,const RailStyle &s,bool detail,bool closeUp) {
    for(float x:{-s.gauge,s.gauge}) {
        if(detail) {
            if(s.embedded || s.paved) {
                path.flat(m,x,.009f,s.bedHeight()+.0004f,0x302e2b,Metal);
                // Recessed flangeway beside the tread.
                path.flat(m,x*.80f,.0019f,.040f,0x776a5d,Metal);
            }
            const float foot=s.embedded || s.paved ? s.bedHeight() : .033f;
            path.flat(m,x,.006f,foot+.0009f,0x695345,Metal);
            const float top=closeUp && s.closeHead ? railSurface-s.webDrop : railSurface;
            for(float sign:{-1.f,1.f})
                path.band(m,x+sign*s.web,x+sign*s.web,foot,top,s.webTone,Metal);
            if (closeUp && s.closeHead) s.closeHead->emit(m,path,0,1,x,railSurface);
        }
        if (auto head=detail?s.head:s.farHead) head->emit(m,path,0,1,x,railSurface);
        else path.flat(m,x,detail?.0029f:.0046f,railSurface,0xb5b3ab,Metal);
    }
}

inline void railSection(Mesh &m,const WaySpan &p,const RailStyle &s,bool detail,bool closeUp,
                        bool junction=false,bool sleepers=true) {
    if (!junction) railBed(m,p,s,detail);
    if (detail && sleepers) railTies(m,p,s,closeUp,junction);
    railHeads(m,p,s,detail,closeUp);
}

inline void trackSpan(Mesh &mesh,const WaySpan &path,bool narrow,bool street,bool slab,
                      std::string_view name,bool detail,bool closeUp) {
    railSection(mesh,path,railStyle(name,narrow,street,slab,0),detail,closeUp);
}

// Approach to an actual divergence. The throw rod and motor are outside
// the running rails; blades start on the inside of the stock rail.
inline void railPoints(Mesh &m,const RailTile &tile,const RailStyle &s,int routes,int bits,
                       float arm,bool closeUp) {
    for(int k=0;k<4;k++) if(bits&(1<<k)) {
        const auto &path=tile.arm[k];
        const bool through=routes & ((k&1)?32:16);
        // Independent 45-degree crossings have no common straight switch
        // approach, so never place a tie fan or a motor across their rails.
        const int prev=(k+3)%4;
        const bool left=(routes&(1<<prev)) && !tile.joins.diagonal(k,prev,false);
        const bool right=(routes&(1<<k)) && !tile.joins.diagonal(k,k,false);
        if (!through && left && right) {
            // Only a genuine split needs a shared straight approach. A
            // single curved branch keeps its own sleepers to the boundary.
            const WaySpan entry{path.at(1-arm*.98f,0,0),path.b,path.side,path.endSide};
            railTies(m,entry,s,closeUp,true);
        }
        if (int(left)+int(right)+int(through)<2) continue;
        for(float side:{-1.f,1.f}) {
            if (!(side<0?left:right)) continue;
            const float stock=side*s.gauge;
            auto tip=[&](float t,float x) { return path.at(t,stock-side*x,.0416f); };
            quad(m,tip(.97f,.0015f),tip(.97f,.002f),tip(.84f,.0095f),tip(.84f,.007f),
                 color(0xaba293),material(Metal));
            if (through) {
                // A diamond's nose is offset further down the stock rail
                // for a larger turnout radius or wider gauge.
                const float nose=1-2*(arm*.78f)*(s.gauge/.020f);
                path.flat(m,-stock+side*.005f,.0023f,.0412f,0x71645a,Metal,
                          nose-.084f,nose+.084f);
                path.flat(m,stock+side*.0045f,.002f,.0407f,0x77604c,Metal,
                          nose-.051f,nose+.051f);
            }
        }
        if (s.embedded) continue;
        const float sign=right?-1.f:1.f, motor=sign*(s.end+.03f);
        path.flat(m,motor*.5f,std::abs(motor)+.002f,.038f,0x504a44,Metal,.908f,.916f);
        if(closeUp) {
            const Vec3 along=path.b-path.a;
            box(m,path.at(.912f,motor,.035f),
                {.026f+.019f*std::abs(along.x),.022f,.026f+.019f*std::abs(along.z)},
                color(0x42423f),material(Metal));
            path.flat(m,motor,.017f,.0465f,0x99988f,Metal,.887f,.937f);
            path.flat(m,motor,.017f,.047f,0xe1af34,Paint,.896f,.904f);
        } else path.flat(m,motor,.024f,.046f,0x5c5b55,Metal,.884f,.94f);
    }
}

inline void trackTile(Mesh &m,const RailTile &tile,int bits,bool narrow,bool street,bool tram,
                      std::string_view name,bool detail,bool closeUp,int switchImage,
                      unsigned ballast=0) {
    // Even at a distance keep the configured gauge and ballast width.
    const RailStyle s=railStyle(name,narrow,street,tram,ballast);
    const int routes=railRoutes(bits,switchImage,name);
    if (!routes) {
        for (int k=0;k<4;k++) if (bits&(1<<k)) {
            if (const int turn=tile.joins.turn[k]) {
                const RailTransition curve(tile.arm[k].b,railAxis(k),railAxis(turn-1));
                curve.sections(true,false,closeUp?8:detail?6:3,[&](const WaySpan &part,int) {
                    railSection(m,part,s,detail,closeUp);
                });
                continue;
            }
            railSection(m,tile.arm[k],s,detail,closeUp);
            if (detail && s.bufferStop) {
                const auto &p=tile.arm[k];
                const float w=s.end;
                for (float sign:{-1.f,1.f})
                    p.band(m,sign*s.gauge,sign*s.gauge,.094f,.039f,0x514b42,Metal,.045f,.165f);
                quad(m,p.at(.045f,-w,.076f),p.at(.045f,w,.076f),
                     p.at(.045f,w,.096f),p.at(.045f,-w,.096f),
                     color(0x913e2a),material(Metal));
                p.flat(m,0,w*2,.096f,0xc3b3a0,Metal,.025f,.045f);
            }
        }
        return;
    }
    const bool junction=(routes&(routes-1))!=0;
    if (junction) {
        railJunctionBed(m,tile,bits,s,routes,railArm(name),detail);
        if (detail) railPoints(m,tile,s,routes,bits,railArm(name),closeUp);
    }
    for(int i=0;i<6;i++) if(routes&(1<<i)) {
        int k=i%4, j=(k+(i<4?1:2))%4;
        const auto &a=tile.arm[k], &b=tile.arm[j];
        const WaySpan span{a.b,b.b,a.endSide*-1,b.endSide};
        const bool native=dot(a.side,b.side)<-.999f;
        const bool start45=i<4 && tile.joins.diagonal(k,k,native);
        const bool end45=i<4 && tile.joins.diagonal(j,k,native);
        if (start45 && end45 && !junction && !tile.joins.trimmed(k)) {
            railSection(m,{span.a,span.b,railCornerSide(tile,k,k)*-1,railCornerSide(tile,k,j)},
                        s,detail,closeUp);
            continue;
        }
        // On grades, keep the central sample if the halves differ in slope.
        if (i>=4) {
            if (tile.joins.turn[k] || tile.joins.turn[j]) {
                railStraightSections(tile,k,closeUp?8:detail?6:3,[&](const WaySpan &part,int,int) {
                    railSection(m,part,s,detail,closeUp);
                });
            } else if (std::abs(a.b.y+b.b.y-2*a.a.y)>.0001f) {
                railSection(m,a,s,detail,closeUp,junction);
                railSection(m,b,s,detail,closeUp,junction);
            } else railSection(m,span,s,detail,closeUp,junction);
            if ((routes&48)==48 && detail) {
                for(float sign:{-1.f,1.f}) {
                    // Guard rails keep wheels clear of the crossing nose.
                    span.flat(m,sign*(s.gauge-.005f),.0023f,.0412f,0x71645a,Metal,.418f,.582f);
                    if (closeUp)
                        span.flat(m,sign*(s.gauge+.007f),.0025f,.0404f,0x685746,Metal,.305f,.365f);
                }
            }
            continue;
        }
        const float arm=railArm(name);
        // Use the same sections as the road around a tight tram turn.
        const int count=tile.joins.trimmed(k) ? (detail?16:8) : closeUp?12:detail?8:3;
        railCornerSections(tile,k,arm,count,[&](const WaySpan &part,int n) {
            auto shared=[&](int end) {
                const int prev=(end+3)%4,adjacent=(1<<end)|(1<<prev);
                return (routes&((end&1)?32:16)) || ((routes&adjacent)==adjacent &&
                    !tile.joins.diagonal(end,end,false) && !tile.joins.diagonal(end,prev,false));
            };
            const int skip=closeUp?2:1;
            const bool ties=(start45 || !shared(k) || n>=skip) && (end45 || !shared(j) || n<count-skip);
            if (junction && detail && ties)
                railTies(m,part,s,closeUp,true,
                         (routes&((k&1)?32:16)) ? &a : nullptr,
                         (routes&((j&1)?32:16)) ? &b : nullptr);
            railSection(m,part,s,detail,closeUp,junction,!junction);
        });
    }
}
