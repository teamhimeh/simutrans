#include "../src/graphics3d/cab_pack.h"
#include "../src/graphics3d/cab_interior.h"
#include "../tools/cab_bake.h"
#include <cassert>
#include <iostream>

using namespace s3d;
using namespace s3d::pak;
using Source = CabCatalog::Source;
namespace fs = std::filesystem;

static void compare(Vec3 a, Vec3 b) {
    assert(dot(a-b,a-b) < 1.e-10f);
}

static void checkCabLighting() {
    Mesh desk, cap, light;
    quad(desk,{-.18f,-.42f,-.85f},{-.18f,-.42f,-.55f},{.18f,-.42f,-.55f},
         {.18f,-.42f,-.85f},color(0x666666),cabMat(Vinyl));
    box(cap,{0,-.407f,-.7f},{.08f,.02f,.08f},color(0x111111),cabMat(Seal));
    light=cap;
    for(auto &v:light) v.mat=material(Emissive);
    const Vec3 p{0,-.42f,-.7f}, up{0,1,0}, window{-.6f,0,-.5f}, size{0,.16f,.18f};
    cab_bake::Scene scene(desk,cap,window,size), clear(desk,light,window,size);
    assert(scene.visibility(p,up)<.5f*clear.visibility(p,up));
    auto grid=cab_bake::refine(desk,{});
    assert(grid.size()>desk.size());
    for(const auto &v:grid) compare(v.n,up);
    auto values=cab_bake::bake(scene,light);
    assert(values.size()==light.size());
    for(float x:values) assert(x==1);
}

int main() {
    checkCabLighting();
    const fs::path data = "assets/pak3d/cabs";
    CabCatalog book;
    assert(book.read(data/"cab.tab")==0);
    assert(book.entries.size()==4);
    Mesh shell;
    CabPanel panel;
    unsigned errors=0;
    for (CabKind kind : {CabKind::Rail,CabKind::Road,CabKind::Aircraft,CabKind::Ship}) {
        assert(book.resolve("unlisted",kind,shell,panel,errors)==Source::Common);
        assert(panel.readings==kind);
        Mesh base;
        cabInteriorPart(base,kind,0,0,0,0,false);
        // Loader omits pre-existing degenerate triangles. All real surfaces,
        // including local material coordinates, must remain at their old pose.
        size_t j=0;
        for(size_t i=0;i<base.size();i+=3) {
            Vec3 a=base[i].p, n=cross(base[i+1].p-a,base[i+2].p-a);
            if (dot(n,n)<1.e-15f && j<shell.size() && dot(shell[j].p-a,shell[j].p-a)>1.e-10f)
                continue;
            if (dot(n,n)>1.e-13f) {
                while (j<shell.size() && dot(shell[j].p-a,shell[j].p-a)>1.e-10f) j+=3;
                assert(j<shell.size());
                compare(shell[j].c,base[i].c);
                compare(shell[j].mat,base[i].mat);
                compare(shell[j].tex,base[i].tex);
                j+=3;
            }
        }
        assert(shell.size()>=base.size()*98/100);
        Mesh live,reference;
        panel.update(live,85,.2f,.1f,2,0,false);
        cabInteriorPart(reference,kind,85,.2f,.1f,2,true);
        assert(live.size()==reference.size());
        for(size_t i=0;i<live.size();++i) compare(live[i].p,reference[i].p);
    }
    // The same 2D vehicle IDs use the common cab until the chosen pak
    // supplies its own interiors.
    for(auto name:{"City train","Local A (front)","Local B (rear)"}) {
        assert(book.resolve(name,CabKind::Rail,shell,panel,errors)==Source::Common);
        assert(panel.readings==CabKind::Rail);
    }
    assert(book.read("tests/fixtures/cabs/cab.tab")==0);
    for(auto name:{"Express","City train","Operator's car"}) {
        assert(book.resolve(name,CabKind::Rail,shell,panel,errors)==Source::Vehicle);
        assert(panel.gauges.size()==4 && !panel.readings);
        const auto &needle=panel.gauges[0], &digits=panel.gauges[1];
        assert(needle.center.x < -.3f && needle.center.x == digits.center.x);
        assert(needle.center.y>digits.center.y && needle.tint==0xf6f4ee);
        assert(needle.limit==160 && digits.tint==0xfffffb);
    }
    Mesh stopped,moving,boarding,later;
    panel.update(stopped,0,0,0,0,0,false);
    panel.update(moving,80,0,0,0,0,false);
    panel.update(boarding,0,0,0,0,0,true);
    panel.update(later,0,0,0,0,1800,false);
    assert(stopped.size()>boarding.size() && stopped.size()==later.size());
    assert(dot(stopped[0].p-moving[0].p,stopped[0].p-moving[0].p)>1.e-5f);
    size_t changed=0;
    for(size_t i=0;i<later.size();++i)
        changed+=dot(stopped[i].p-later[i].p,stopped[i].p-later[i].p)>1.e-8f;
    assert(changed>0 && errors==0);
    // Two trains share the same two-triangle desk. The faceplate mesh,
    // instrument origin and tint must follow the preset at both ends.
    assert(book.entries.size()==4+3+4);
    for (bool digital : {true,false}) for (auto end : {" (front)", " (rear)"}) {
        auto name=std::string(digital?"Local B":"Local A")+end;
        const auto &definition=book.entries.at(name).back();
        assert(definition.shell.filename()=="shell.obj");
        assert(definition.panel.filename()==(digital?"screen.obj":"dial.obj"));
        assert(book.resolve(name,CabKind::Rail,shell,panel,errors)==Source::Vehicle);
        assert(shell.size()==(digital?12:9) && !panel.readings && panel.gauges.size()==3);
        assert(std::any_of(shell.begin(),shell.end(),[](const Vertex &v) {
            return v.mat.z==DialGlass && v.c.x>.45f;
        }));
        // Dropping OBJ vertex colours flattens every triangle to its MTL paint.
        for (size_t j : {0,3}) assert(std::abs(shell[j].c.x-shell[j+1].c.x)>.005f);
        const auto &g=panel.gauges.front();
        assert(g.type==CabPanel::Gauge::Needle && g.start==-120 && g.end==120 && g.limit==160);
        compare(g.center,digital?Vec3{.15f,.01f,.01f}:Vec3{.08f,.02f,.02f});
        assert(g.tint==(digital?0xbbaa00u:0x222222u));
        assert(panel.gauges[1].type==CabPanel::Gauge::Clock);
        assert(panel.gauges[2].type==CabPanel::Gauge::DoorLamp);
        Mesh a,b,c;
        panel.update(a,0,0,0,0,0,false);
        panel.update(b,130,0,0,0,0,false);
        panel.update(c,0,0,0,0,0,true);
        assert(a.size()>c.size() && a.size()==b.size() && a.front().p.x>b.front().p.x);
    }
    assert(book.resolve("Local A (middle)",CabKind::Rail,shell,panel,errors)==Source::Common);
    assert(errors==0);
    for(auto bad:{"../bad.obj","a.obj panel /absolute.obj","a.obj readings train",
                  "a.obj tint 112233","a.obj speed 0 0 0 .1 tint 00yyff",
                  "a.obj pose 0 0 0 0 0","a.obj speed nan 1 1 1","a.obj needle 1 1 1 1 2 0 0"}) {
        std::istringstream in(bad);
        try { (void)CabDefinition::parse(in,data); assert(false); }
        catch(const std::runtime_error &) {}
    }
    std::istringstream missing("missing.obj");
    auto invalid=CabDefinition::parse(missing,data);
    book.entries["test"].push_back(invalid);
    assert(book.resolve("test",CabKind::Rail,shell,panel,errors)==Source::Common && errors==1);
    book.entries["Express"].push_back(invalid);
    assert(book.resolve("Express",CabKind::Rail,shell,panel,errors)==Source::Vehicle && errors==2);
    book.entries.clear();
    assert(book.resolve("test",CabKind::Rail,shell,panel,errors)==Source::Missing);
    assert(shell.empty() && !panel.readings && panel.gauges.empty());
    std::cout << "External cabs, gauges and fallback OK\n";
}
