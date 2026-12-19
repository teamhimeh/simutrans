// Paired catenaries form a continuous crossbeam over several tracks.
// Keep the support on the isometric sprite side even when travelling in reverse.
bool overheadSupport(Mesh &mesh, std::string_view name, Vec3 p, Vec3 tangent, bool near,
                     int bits=0) {
    const auto &spec=rules("wayobject",name);
    if (!spec.has("mast")) return false;
    const bool timber=spec.has("mastWood"), paired=spec.has("mastJoined");
    const bool portal=spec.has("mastPortal"), cantilever=spec.has("mastCantilever");
    int piece=0;
    if (paired) {
        const auto it=attachments.find(name);
        if (it!=attachments.end()) piece=it->second.piece;
        if (!piece) piece=spec.integer("mastPiece",0);
        if (piece<0) return true;  // Wire only.
        // The four-way sprite carries wires only. A T's gantry is square
        // to its through track, which need not be the first connected leg.
        if (bits==15) return true;
        if ((bits&10)==10) tangent={1,0,0};
        else if ((bits&5)==5) tangent={0,0,1};
    }
    Vec3 side=cross(tangent,{0,1,0});
    if (EdgePair{1,0,0}.at(side)==0) side=side*-1.f;
    const bool front=piece==1;
    const bool middle=piece==3;
    const bool both=portal || piece==4;
    const bool lattice=!cantilever && !timber && !spec.has("mastSolid");
    const bool diagonal=std::abs(tangent.x*tangent.z)>.1f;
    const float half=diagonal?.35355f:.5f;
    const float outer=both?spec.num("portalOffset",.167f):std::min(half-.026f,spec.num("mastOffset",.375f));
    const float top=contactWire+spec.num("beamLift",cantilever?.054f:.082f);
    const unsigned mast=spec.color("mastColor",0x969894);
    const unsigned beam=spec.color("beamColor",0xb9bbbb);
    const float mastWidth=spec.num("mastWidth",.009f);
    auto point=[&](float x,float h){return p+side*x+Vec3{0,h,0};};
    auto bar=[&](float x,float y,float x1,float y1,float width,unsigned c){
        cable(mesh,point(x,y),point(x1,y1),width,color(c));
    };
    for(float s:{-1.f,1.f}) {
        if (middle || (!both && (s>0)!=front)) continue;
        const float x=s*(cantilever?spec.num("mastOffset",.153f):outer);
        const float h=top+spec.num("mastOverrun",.008f);
        // Leave the diverging route clear. Offset only the supporting leg;
        // the crossbeam still meets the neighbouring tile at its midpoint.
        const int branch=side.x>.5f ? (s>0?2:8) : (s>0?4:1);
        const bool turnout=paired && !diagonal && (bits&branch) && (bits&5) && (bits&10);
        const bool through=(bits&5)==5 || (bits&10)==10;
        const Vec3 shift=turnout ? tangent*(!through || spec.has("mastTurnoutReverse") ? -.35f:.35f) : Vec3{};
        auto leg=[&](float y){return point(x,y)+shift;};
        box(mesh,leg(h*.5f),{mastWidth,h,mastWidth},color(mast),material(timber?Bark:Metal));
        if (turnout && !cantilever) cable(mesh,leg(top),point(x,top),.007f,color(beam));
        if (near) {
            box(mesh,leg(.026f),{.020f,.047f,.020f},color(0x85827d),material(Concrete));
            box(mesh,leg(top-.01f),{.013f,.009f,.013f},color(0x535a58),material(Metal));
        }
        if (cantilever) {
            cable(mesh,leg(top),point(-s*.03f,top-.019f),.0046f,color(beam));
            cable(mesh,leg(top-.073f),point(-s*.023f,top-.021f),.0036f,color(mast));
        } else if (near)
            cable(mesh,leg(top-.079f),point(x-s*.065f,top-.014f),.004f,color(beam));
    }
    if (!cantilever) {
        const float a=both || (!front && !middle) ? -outer:-half;
        const float b=both || (front && !middle) ? outer:half;
        bar(a,top,b,top,near?.005f:.009f,beam);
        if (near && !timber) {
            bar(a,top-.021f,b,top-.021f,.004f,beam);
            if (lattice) {
                const float span=std::max(.001f,spec.num("latticeStep",.052f));
                const int n=int(std::clamp(std::ceil((b-a)/span),1.f,128.f));
                for (int i=0;i<n;++i)
                    bar(a+(b-a)*i/n,top-(i&1)*.021f,a+(b-a)*(i+1)/n,top-(!(i&1))*.021f,.0027f,beam);
            }
        }
    }
    if (near) {
        box(mesh,point(0,(top+contactWire)*.5f),{.002f,top-contactWire,.002f},color(0x434747));
        for(int i=0;i<3;++i)
            box(mesh,point(0,contactWire+.026f+i*.005f),{.009f,.003f,.009f},color(0xd6d7cb));
    }
    return true;
}
