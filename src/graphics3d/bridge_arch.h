#pragma once
#include "display_rules.h"
#include "math.h"
#include <array>
#include <charconv>
#include <string_view>

namespace s3d {
// Each comma-separated panel describes a relative elevation, optionally
// followed by an alternative after '/'. F/R are facing dead ends, T is a
// through connection. With no prefix any connection on the span axis fits.
// No stack of sloped sprite selectors is assumed by the engine.
struct SpanPattern {
    struct Panel {
        int level[2]{};
        int count = 1;
        char connection = 0;
    };
    std::array<Panel,64> panels;
    int length = 0;

    explicit SpanPattern(std::string_view pattern) {
        size_t n = 0;
        auto parse = [&](int &height) {
            if (pattern.empty()) return false;
            const auto first=pattern.data();
            const auto result=std::from_chars(first,first+pattern.size(),height);
            if (result.ec!=std::errc{} || height < -32 || height > 32) return false;
            pattern.remove_prefix(size_t(result.ptr-first));
            return true;
        };
        while (!pattern.empty()) {
            if (n==panels.size()) return;
            auto &part=panels[n++];
            const char c=pattern.front();
            if (c=='F' || c=='R' || c=='T') {
                part.connection=c;
                pattern.remove_prefix(1);
            }
            if (!parse(part.level[0])) return;
            if (!pattern.empty() && pattern.front()=='/') {
                pattern.remove_prefix(1);
                if (!parse(part.level[1])) return;
                part.count=2;
            }
            if (pattern.empty()) break;
            if (pattern.front()!=',' || pattern.size()==1) return;
            pattern.remove_prefix(1);
        }
        if (n>=2) length=int(n);
    }

    // read(offset, level) returns the connection mask for the requested
    // part on the requested layer, or zero when it is absent.
    template<class Read>
    bool matches(int panel,int level,bool ns,Read read) const {
        if (panel<0 || panel>=length) return false;
        const int forward=ns?4:2, reverse=ns?1:8, axis=forward|reverse;
        for (int i=0;i<length;++i) {
            const auto &part=panels[size_t(i)];
            const int mask=part.connection=='F'?forward:part.connection=='R'?reverse:
                           part.connection=='T'?axis:0;
            bool matched=false;
            for (int j=0;j<part.count && !matched;++j) {
                const int bits=read(i-panel,level+part.level[j]);
                matched=mask?bits==mask:bits && !(bits & ~axis);
            }
            if (!matched) return false;
        }
        return true;
    }

    struct Match {
        int panel=-1, level=0;
    };
    template<class Read>
    Match find(int z,bool ns,Read read) const {
        for (int i=0;i<length;++i) {
            const auto &part=panels[size_t(i)];
            for (int j=0;j<part.count;++j) {
                int base=z-part.level[j];
                if (matches(i,base,ns,read)) return {i,base};
            }
        }
        return {};
    }
};

// A facing pair of dead ends draws a single flared support at the seam.
// The depth is divided between the tiles to avoid duplicate geometry.
template<class Block, class Face>
void archPier(const DisplayRule &style,float end,float side,float height,Block block,Face face) {
    const float depth=std::clamp(style.num("depth",.2f),.01f,1.f);
    const float x=end*(.5f-depth*.5f);
    const float baseRatio=std::clamp(style.num("baseRatio",.25f),.01f,.97f);
    const float base=height*baseRatio;
    const float shoulder=height*std::clamp(style.num("shoulderRatio",.9f),baseRatio+.01f,.99f);
    const float footWidth=style.num("footWidth",.75f);
    const float headWidth=style.num("headWidth",.4f);
    const float webWidth=style.num("webWidth",.3f);
    const float head=side*style.num("headOffset",.4f);
    const unsigned stone=style.color("stone",0xaaaaaa);
    block({x,base*.5f,side*(footWidth-1.f)*.5f},{depth,base,footWidth},stone);
    block({x,(height+shoulder)*.5f,head},
          {depth,height-shoulder,headWidth},style.color("cap",stone));
    // Inclined web with horizontal bearing and footing contacts.
    Vec3 bottom{x,base,side*(footWidth-.5f-webWidth*.5f)}, top{x,shoulder,head};
    const Vec3 a{depth*.5f,0,0}, b{0,0,webWidth*.5f};
    const Vec3 corners[]={a+b,b-a,(a+b)*-1,a-b};
    for (int i=0;i<4;++i) {
        const Vec3 u=corners[i], v=corners[(i+1)%4];
        face(bottom+u,top+u,top+v,bottom+v,stone);
    }
}

// Local coordinates are relative to this panel's centre on the deck.
// Keep the same rib and crossbar stations on both sides of LOD boundaries.
template<class Block, class Beam>
void archPanel(const DisplayRule &style,int length,int panel,float rib,float opposite,Block block,Beam beam) {
    if (length<2 || panel<0 || panel>=length) return;
    const unsigned tint=style.color("tint",0xdddddd);
    const float foot=std::clamp(style.num("foot",.1f),.002f,.49f);
    const float base=style.num("base",.05f), rise=style.num("rise",1.f);
    auto point=[&](float u) {
        const float x=std::clamp(float(panel)+u,foot,float(length)-foot);
        const float t=(x-foot)/(float(length)-2*foot);
        return Vec3{x-float(panel)-.5f,base+4.f*rise*t*(1.f-t),rib};
    };
    block({0,style.num("chordY",0.f),rib},
          {1,style.num("chordHeight",.06f),style.num("chordWidth",.06f)},tint);
    if (panel==0 || panel==length-1)
        block({panel==0?foot-.5f:.5f-foot,style.num("footY",.02f),rib},
              {2*foot,style.num("footHeight",.1f),style.num("footWidth",.12f)},tint);
    const int segments=std::clamp(style.integer("segments",4),1,32);
    const float width=style.num("ribWidth",.05f);
    const int interval=std::clamp(style.integer("hangerEvery",2),0,32);
    const float slope=style.num("hangerSlope",0.f);
    const float wire=style.num("hangerWidth",.01f);
    const float hangerY=style.num("hangerY",.03f);
    const float threshold=style.num("hangerStart",.1f);
    for (int i=0;i<segments;++i) {
        Vec3 a=point(float(i)/float(segments)), b=point(float(i+1)/float(segments));
        if (a.x==b.x) continue;
        const Vec3 lap=normalize(b-a)*.003f;
        beam(a-lap,b+lap,width,tint);
        if (interval && a.y>threshold && !(i%interval)) {
            beam(a,{a.x-slope*a.y,hangerY,rib},wire,tint);
            if (slope!=0.f) beam(a,{a.x+slope*a.y,hangerY,rib},wire,tint);
        }
    }
    // Only the foreground rib owns transverse members.
    if (rib!=opposite) {
        const int bars=std::clamp(style.integer("bars",length),0,128);
        const float start=std::clamp(style.num("barInset",.5f),foot,float(length)*.5f-.01f);
        const float step=bars>1?(float(length)-2*start)/float(bars-1):0.f;
        for (int k=0;k<bars;++k) {
            const float u=(bars==1 ? float(length)*.5f : start+step*float(k))-float(panel);
            if (u<0 || u>=1) continue;
            Vec3 a=point(u);
            block({a.x,a.y,(rib+opposite)*.5f},
                  {style.num("barWidth",.04f),style.num("barHeight",.04f),std::abs(opposite-rib)},tint);
        }
    }
}
} // namespace s3d
