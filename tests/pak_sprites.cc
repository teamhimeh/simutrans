#include "../src/graphics3d/pak_atlas.h"
#include "../src/graphics3d/pak_rle.h"
#include "../src/graphics3d/pak_scenery.h"
#include "../src/graphics3d/pak_stop.h"
#include "../src/graphics3d/pak_ways.h"
#include "../src/graphics3d/road_deck.h"
#include <cassert>
#include <iostream>

using namespace s3d;
using namespace s3d::pak;

static void rows() {
    Palette colors{};
    colors[2] = 0x123456;
    colors[16] = 0x57656f;
    colors[30] = 0x0101ff;
    const uint16_t special = 0x8020 + 16*31 + 15;
    const uint16_t runs[] = {
        1, 2, 0x7c00, 0x8002, 0x8000, 0x8001, special, 0,
        0, 0, 0,
        0, 3, 0x03e0, 0x001f, 0x801e, 120, 0, 0
    };
    auto s = decode(runs,std::size(runs),4,3,-12,41,colors);
    assert(s.w==4 && s.h==3 && s.x==-12 && s.y==41);
    assert(s.at(-1,0)==0 && s.at(0,0)==0 && s.at(4,2)==0);
    assert(s.at(1,0)==0xffff0000 && s.at(2,0)==0xff123456);
    assert(s.at(3,0)==0x8057656f && s.at(3,1)==0);
    assert(s.at(0,2)==0xff00ff00 && s.at(1,2)==0xff0000ff && s.at(2,2)==0xff0101ff);
    assert(decodePixel(0x8020+31*31,colors) == 0x08000000);
    assert(decodePixel(0x8020+1054*31+30,colors) == 0xf8ffffff);
    assert(decodePixel(0x801f,colors)==0);
    for (size_t n=0; n<std::size(runs); ++n)
        assert(decode(runs,n,4,3,0,0,colors).empty());
    assert(decode(runs,std::size(runs),3,3,0,0,colors).empty());
    assert(decode(runs,std::size(runs),4097,1,0,0,colors).empty());
    assert(decode(nullptr,100,4,3,0,0,colors).empty());
}

static void atlas() {
    Atlas atlas;
    Sprite sample(3,2);
    sample.pixel(0,0)=0x808040ff;
    sample.pixel(2,1)=0xffff5500;
    auto rect = atlas.reserve(sample);
    int levels = 0;
    Atlas::fill(rect,sample,[&](int level,int width,int height,const Atlas::Texel *pixels) {
        assert(level==levels++ && width==rect.w>>level && height==rect.h>>level);
        const Atlas::Texel a{64,32,128,128}, b{255,85,0,255};
        assert(pixels[0]==a && pixels[width*height-1]==b);
    });
    assert(levels==Atlas::levels);
    std::vector<Atlas::Rect> allocated{rect};
    for(int i=1;i<250;++i) {
        Sprite s(1+(i*113)%257,1+(i*157)%329);
        auto r = atlas.reserve(s,192);
        assert(r.contentW<=192 && r.contentH<=192);
        assert((r.x|r.y|r.w|r.h)%Atlas::border==0);
        assert(r.x+r.w<=Atlas::side && r.y+r.h<=Atlas::side);
        for (auto &old:allocated) {
            assert(old.layer!=r.layer || r.x>=old.x+old.w || r.y>=old.y+old.h ||
                   old.x>=r.x+r.w || old.y>=r.y+r.h);
        }
        allocated.push_back(r);
        auto end = r.region(s).uv(float(s.w),float(s.h));
        assert(end.x<1 && end.y<1 && end.z==r.layer);
        assert(std::abs(end.x*Atlas::side-r.x-Atlas::border-r.contentW)<.001f);
    }
    assert(atlas.pages.size()>1);
    // Light maps are adjacent, aligned at every mip level, and never
    // change the layer selected by an ordinary sampler2DArray lookup.
    Sprite windows(790,10);
    windows.pixel(0,0)=0xff57656f;
    windows.pixel(789,9)=0xff575757;
    auto pair=atlas.reserve(windows,900,true);
    auto uv=pair.region(windows).uv(0,0);
    assert(std::round(uv.z)==pair.layer);
    assert((uv.z-std::round(uv.z))*2*Atlas::side==pair.w);
    assert(pair.x+2*pair.w<=Atlas::side);
    assert(nightPixel(0xff57656f)==0xffd3c380 && nightPixel(0xff575757)==0);
    assert(nightPixel(0x807f9bf1)==0x8080c3d3);
    Atlas::fill(pair,windows,[&](int l,int w,int h,const Atlas::Texel *p) {
        if (l==0) assert(p[w*h-1][3]==0);
    },true);
}

static void surfaces() {
    Sprite diamond(8,4,0,4);
    diamond.pixel(4,0)=0xff123456;
    diamond.pixel(0,2)=0xff010203;
    diamond.pixel(7,2)=0xffa0a0a0;
    diamond.pixel(4,3)=0xffabcdef;
    assert(unprojectTile(diamond,8,false).at(4,3)==0);
    auto square=unprojectTile(diamond,8,true);
    assert(square.at(0,0)==0xff123456 && square.at(7,7)==0xffabcdef);
    assert(square.at(0,7)==0xff010203 && square.at(7,0)==0xffa0a0a0);
    for(auto p:square.pixels) assert(p>>24);
    assert(unprojectTile(Sprite(8,8),8,true).empty());
    Sprite street(16,16);
    std::fill(street.pixels.begin(),street.pixels.end(),0xff525256);
    for (int u=2;u<10;u++) street.pixel(u,u)=0xffdddddf;
    street.pixel(1,2)=0;
    street.pixel(10,9)=0xffffcc88;
    for (int y=10;y<16;++y) for (int x=10;x<16;++x) street.pixel(x,y)=0xffeeeeee;
    removeDuplicatePaint(street);
    assert(street.at(6,6)==0xff525256 && street.at(1,2)==0);
    assert(street.at(10,9)==0xffffcc88 && street.at(12,12)==0xffeeeeee);
    const Upload uploader=[](const Sprite &){ return Region{0,0,6,1.f/64,1.f/64}; };
    auto tree=revolve(square,.75f,1,uploader,7);
    bool left=false,right=false,front=false,back=false;
    for(auto &v:tree) {
        left|=v.p.x<-.3f; right|=v.p.x>.3f; front|=v.p.z>.3f; back|=v.p.z<-.3f;
        assert(v.p.y>=0 && v.p.y<=1 && v.tex.z==6);
    }
    assert(left&&right&&front&&back);
    assert(revolve(Sprite(4,4),1,1,uploader).empty());
    Sprite birch(20,25);
    for(int y=0;y<24;++y) for(int x=0;x<20;++x) {
        if(y<12 && x<13) birch.pixel(x,y)=0xff337722;
        else if(x==7) birch.pixel(x,y)=0xff664422;
        else if(x>7 && (x+y)%2==0) birch.pixel(x,y)=0xff212121;
    }
    auto plant=treeMesh(birch,32,uploader);
    assert(!plant.empty());
    for(const auto &v:plant) if(v.p.y<.25f)
        assert(std::abs(v.p.x)<.05f && std::abs(v.p.z)<.05f);
    Sprite platform(64,32,0,32), canopy(60,38,2,14);
    std::fill(platform.pixels.begin(),platform.pixels.end(),0xffffffff);
    std::fill(canopy.pixels.begin(),canopy.pixels.end(),0xff707070);
    auto station=stopMesh(platform,canopy,false,false,64,uploader);
    assert(!station.empty());
    bool roof=false;
    for(auto &v:station) {
        // Train clearance under the roof and between both platforms.
        assert(std::abs(v.p.x)>.11f || v.p.y>.3f);
        roof|=v.p.y>.3f && v.mat.z==PakSprite;
    }
    assert(roof);
    assert(stopMesh({}, {},false,false,64,uploader).empty());

    assert(displayRules().read("tests/reconstruction.rules")==0);
    auto stop=stopMesh(platform,canopy,false,false,64,uploader,"Low stop");
    assert(!stop.empty());
    for (const auto &v:stop) assert(v.p.y<=.0551f);
    assert(treeMesh(birch,32,uploader,"Test").size()==24);
    const Reconstruction person("pedestrian","pedestrian","Test");
    const auto figure=detailMesh(square,32,uploader,person,true);
    assert(figure.size()==4*3*(2*3-1)); // four sides, three bands, top is a fan
    for (const auto &v:figure) assert(v.p.y<=.0901f);
    const Reconstruction cover("groundobj","groundobj","Test");
    assert(coverShape(square,32,false,cover)=="board");
    assert(detailMesh(square,32,uploader,cover).size()==12);
    assert(coverShape(square,32,true,Reconstruction("field","field","Test"))=="crop");
    assert(coverShape(square,32,false,Reconstruction("groundobj","groundobj",""))=="revolve");
    assert(coverShape(square,32,true,Reconstruction("field","field",""))=="ground");
}

static void decorativeWays() {
    auto road=nativeWayForm("Arterial",true,false);
    assert(rules("way","Arterial").has("fullDeck") && road.piece==4 && road.paving(13,false)<0);
    auto edge=nativeRoadEdge("Barrier");
    assert(edge.sides.front==Parapet && edge.sides.back==Parapet);
    for (auto name:{"Arch rear","Arch front"})
        assert(nativeWayForm(name,false,false).kind=="arch");
    for (auto name:{"Pier inner","Pier outer","Pier center"})
        assert(nativeWayForm(name,false,false).kind=="pier");
    for (auto name:{"Stripe right","Stripe left","Stripe merge",
                    "Stripe taper","Stripe parallel"}) {
        assert(nativeWayForm(name,false,true).kind=="roadmark");
        assert(nativeWayForm(name,false,false).kind.empty());
    }
    assert(nativeWayForm("Stripe shadow",false,true).kind=="shade");
    assert(nativeWayForm("Stripe divider",false,true).kind=="median");
    assert(nativeWayForm("Tram track",false,true).kind.empty());
    for (int layer:{-1,17}) {
        Mesh m;
        pavedRoadTile(m,{},13,road.piece,layer,road.tone,false,true,false,false,{},false,
                      [](float,float){return 1.f;});
        float area=0;
        for (size_t i=0;i<m.size();i+=3) if (m[i].mat.z==(layer<0?Asphalt:PakPaving)) {
            area+=cross(m[i+1].p-m[i].p,m[i+2].p-m[i].p).y*.5f;
            if (layer>=0) assert(m[i].tex.y==layer);
        }
        assert(area==1);
    }
}

static void mergePaint() {
    // A painted approach extends past the left tile edge. The alpha gap
    // must still reveal the lane paint on the underlying road.
    Sprite s(151,70,-23,58);
    s.pixel(0,36)=0xffffffff;
    s.pixel(1,36)=0xff181820;
    const Upload upload=[](const Sprite &src) {
        assert(src.at(0,36)==0xffffffff && src.at(2,36)==0);
        return Region{0,0,5,1,1};
    };
    const auto m=roadMark(s,128,upload);
    assert(m.size()==6);
    for (const auto &v:m) {
        assert(v.n.y>.999f && v.tex.z==5);
        assert(std::abs((1+v.p.x-v.p.z)*64-s.x-v.tex.x)<.001f);
        assert(std::abs((2+v.p.x+v.p.z)*32+.5f-s.y-v.tex.y)<.001f);
    }
    auto raised=roadMark(s,128,upload,true);
    assert(raised.size()==36 && raised[6].n.y==-1 && raised[6].p.y<0);
    for (size_t i=12;i<raised.size();++i)
        assert(raised[i].p.x<0 && raised[i].mat.z==Concrete);
    const auto modified=roadMark(s,128,upload,true,"Test");
    assert(modified[6].p.y==-.07f && modified[12].c.x==1 && modified[12].c.z==0);
    assert(roadMark({},128,upload).empty());
    assert(roadMark(s,128,[](const Sprite &){return Region{0,0,-1};}).empty());
}

static void waySlopes() {
    // Also cover cropped foreground images extending past the tile edge.
    for (int raster : {64,128,192}) for (int step : {8,16}) {
        const float pixels = float(step*raster)/64;
        for (int h : {0,1,2}) for (int axis : {0,1}) for (int uphill : {0,1}) {
            const int nw = uphill ? 0 : h;
            const int ne = axis ? nw : h-nw, sw = axis ? h-nw : nw;
            const WayProjection proj(pixels,raster,nw,ne,sw);
            for (float x : {-.24f,.2f,.75f,1.12f}) for (float z : {0.f,.5f,1.f}) {
                const Vec3 expected{x,.003f,z};
                const float y = pixels*(nw+(ne-nw)*x+(sw-nw)*z);
                const float u = (1+x-z)*raster/2;
                const float v = (2+x+z)*raster/4+.5f-y;
                const float a = u/raster-.5f, b = (2*v-1)/raster-1;
                if (proj.visible()) {
                    auto q=proj.onSlope({a+b,.003f,b-a});
                    assert(std::abs(q.x-x)<.00001f && std::abs(q.z-z)<.00001f && q.y==expected.y);
                } else {
                    assert(h==2 && uphill && step==16);
                    auto q=proj.onSlope(expected);
                    assert(q.x==expected.x && q.z==expected.z);
                }
            }
        }
    }
}

int main() {
    assert(s3d::displayRules().load("assets/pak3d/rules")==0);
    assert(s3d::displayRules().read("tests/fixtures/pak3d/rules/ways.rules")==0);
    rows();
    atlas();
    surfaces();
    decorativeWays();
    mergePaint();
    waySlopes();
    std::cout<<"2D pak decoding, texture pages, terrain, foliage and stops passed\n";
}
