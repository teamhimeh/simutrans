#include "../src/graphics3d/pak_bridge.h"
#include <cassert>
#include <iostream>
using namespace s3d;
using namespace s3d::pak;
static bool close(float a, float b) { return std::abs(a-b)<.0001f; }

static void art(bool ns) {
    const BridgeProjection p{128,16,.225f,ns};
    const Sprite deck(116,80,6,47), front(64,55,ns?58:6,72);
    const auto upload=[&](const Sprite &s){return Region{0,0,&s==&deck?1.f:2.f};};
    for (float end:{0.f,.225f,.45f}) {
        Mesh m;
        p.span(m,deck,front,0,end,upload);
        bool ramp=false, railing=false, fascia=false;
        for (const auto &v:m) {
            const auto &image=v.tex.z==1?deck:front;
            assert(v.mat.z==PakSprite);
            assert(v.tex.x>=-.001f && v.tex.x<=float(image.w)+.001f);
            assert(v.tex.y>=-.001f && v.tex.y<=float(image.h)+.001f);
            const float along=ns?v.p.z:v.p.x;
            if (v.tex.z==2) railing=true;
            else if (v.n.y>.3f) {
                assert(close(v.p.y,end*along));
                ramp=true;
            }
            else if (v.p.y<end*along-.001f) fascia=true;
        }
        assert(ramp && railing && fascia);
    }
    Mesh wall;
    const Sprite side(160,140,-26,-35);
    p.side(wall,side,upload(side),.75f);
    assert(wall.size()==6);
    for (const auto &v:wall) {
        const auto projected=p.project(v.p);
        assert(close(projected.x,v.tex.x+float(side.x)));
        assert(close(projected.y,v.tex.y+float(side.y)));
        assert(close(ns?v.p.x:v.p.z,.75f));
    }
    Mesh blank;
    p.span(blank,{},{},0,0,upload);
    assert(blank.empty());
    p.span(blank,{},front,0,0,upload);
    assert(blank.size()==6);
    Sprite support(60,46,34,65);
    for (int i=0;i<support.w;++i) for (int j=std::abs(i-30)/2;j<46-std::abs(i-30)/2;++j)
        support.pixel(i,j)=0xff889999;
    Mesh pillar;
    p.pillar(pillar,support,upload);
    assert(pillar.size()>=12);
    for (const auto &v:pillar) assert(v.p.y>=0 && v.p.y<=p.step);
    Mesh bent;
    p.bent(bent,support,upload(support),.5f);
    assert(!bent.empty());
    for (int i=0;i<support.w;++i) for (int j=0;j<support.h;++j) if (support.at(i,j)) {
        const Vec3 u=bent[5].p-bent[0].p,v=bent[1].p-bent[0].p;
        const Vec3 q=bent[0].p+u*((float(i)+.5f)/60)+v*((float(j)+.5f)/46);
        assert(q.y>=-.0001f && q.y<=1.0001f);
    }
}

static void ribs() {
    BridgeProjection p{64,8,.225f,true};
    BridgeRib front(4,64),back(4,64);
    assert(bridgeRibs(p,front,back,[](const Sprite &){return Region{};}).empty());
    // Overlapping sprites are assembled by their signed offset, keeping
    // the position selected by the way even across a panel seam.
    BridgeRib offset(3,64);
    Sprite cell(1,1,-1,32);
    cell.pixel(0,0)=0xff404040;
    offset.add(p,cell,0,0,true);
    assert(offset.image.at(32,48)==0xff404040);
    for(int x=0;x<offset.image.w;++x) offset.image.pixel(x,29)=0xff999999;
    assert(offset.baseline()==29);
    for (int x=0;x<128;++x) {
        const int h=front.floor+40-std::abs(x-64)/3;
        for (int y=h-3;y<=h+3;++y)
            front.image.pixel(x,y)=back.image.pixel(x,y)=0xffaabbcc;
        if (x>=60 && x<=68)
            for (int y=h;y<h+24;++y) front.image.pixel(x,y)=0xff778899;
    }
    bool sampled=false;
    auto m=bridgeRibs(p,front,back,[&](const Sprite &s){
        sampled=true;
        assert(!s.at(64,front.floor+60));
        assert(s.at(64,front.floor+40));
        return Region{};
    });
    assert(sampled && !m.empty());
    bool brace=false,nearSide=false,farSide=false;
    for (size_t i=0;i<m.size();i+=3) {
        if (m[i].mat.z!=Metal) continue;
        for (size_t j=i+1;j<i+3;++j)
            if (std::abs(m[i].p.x-m[j].p.x)>.99f) brace=true;
    }
    for (const auto &v:m) {
        if (v.mat.z==PakSprite && close(v.p.x,0)) nearSide=true;
        if (v.mat.z==PakSprite && close(v.p.x,1)) farSide=true;
    }
    assert(brace && nearSide && farSide);
}
int main() {
    art(true);
    art(false);
    ribs();
    std::cout<<"Bridge deck, ramp, foreground, pier and paired sprite panels passed.\n";
}
