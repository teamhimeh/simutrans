#include "../src/graphics3d/support_shape.h"
#include <cassert>
#include <chrono>
#include <cstdio>

using namespace s3d;

int main() {
    assert(rules("support","@street-furniture").has("allowModel"));
    assert(supportShape("@unmapped","unknown").empty());
    const auto lamp=supportMesh(supportShape("@streetlight",""),.22f);
    assert(lamp.size()==5*36 && lamp.front().mat.z==Metal);
    assert(lamp.back().mat.z==Emissive && lamp.back().c.y==color(0xffe7b5).y);
    const auto mast=supportMesh(supportShape("@catenary","generic"),.22f);
    const auto raised=supportMesh(supportShape("@catenary","generic"),.37f);
    assert(mast.size()==3*36 && raised.size()==mast.size());
    for (size_t i=0;i<mast.size();++i)
        assert(std::abs(raised[i].p.y-mast[i].p.y-(i<36?0:.15f))<1e-6f);
    const auto portal=supportMesh(supportShape("@tunnel",""),.22f);
    assert(portal.size()==3*36 && portal.front().mat.z==Concrete);
    for (size_t i=0;i<36;++i) assert(portal[i].p.x<0 && portal[i+36].p.x>0);
    assert(supportMesh(supportShape("@power",""),.22f).size()==4*36);
    assert(!rules("way","Concourse").has("frameLegs"));
    assert(displayRules().read("tests/fixtures/pak3d/rules/ways.rules")==0);
    PartFrame f;
    f.east=true;
    f.height=.45f;
    f.elevated=true;
    Mesh assembly;
    drawParts(assembly,"perimeter",rules("way","Concourse"),f);
    assert(assembly.size()==8*36 && assembly.back().mat.z==Concrete);
    assert(std::any_of(assembly.begin(),assembly.end(),[](const auto &v){return std::abs(v.p.y+.45f)<1e-6f;}));
    assembly.clear();
    drawParts(assembly,"halfCover",{},f);
    assert(assembly.size()==18*36);
    f.detail=false;
    assembly.clear();
    drawParts(assembly,"halfCover",{},f);
    assert(assembly.size()==4*36);
    const auto &standard=rules("deckPier","standard");
    DeckPier pier{.55f,.3f};
    Mesh posts;
    pier.build(posts,standard);
    assert(posts.size()==3*36);
    assert(std::abs(posts.front().p.x+.058f)<1e-6f && std::abs(posts.front().p.z+.0665f)<1e-6f);
    posts.clear();
    pier.traffic=true;
    pier.shift=.4f;
    pier.build(posts,standard);
    assert(posts.size()==5*36 && std::abs(posts.front().p.x-(.26f-.0365f))<1e-6f);
    posts.clear();
    pier.raised=pier.corners=true;
    pier.build(posts,standard);
    assert(posts.size()==14*36);
    for (const auto &v:posts) assert(std::abs(dot(v.n,v.n)-1.f)<1e-6f);

    // A descriptor-specific pak can supply a new shape and adjust one
    // dimension of a shared shape without replacing the remaining parts.
    namespace fs=std::filesystem;
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir=fs::temp_directory_path()/("simutrans-supports-"+std::to_string(stamp));
    if (!fs::create_directory(dir)) std::abort();
    const auto file=dir/"supports.rules";
    std::ofstream out(file);
    out<<R"(
support "@catenary:Wood *" shape=wood
support "@power:Custom line" shape=wood wireY=.49 wireColor=111223
shape wood parts=post,bad,absent
part wood.post sx=.1 sy=.5 sz=.2 material=bark color=754422
part wood.bad sx=-.1 sy=.2 sz=.3
part wireMast.clip sy=.2
deckPier slender interval=4 stemWidth=.10 stem=445566
)";
    out.close();
    if (!out || displayRules().load(dir)) std::abort();
    fs::remove(file);
    fs::remove(dir);
    const auto wood=supportMesh(supportShape("@catenary","Wood pole"),.22f);
    assert(wood.size()==36 && wood.front().mat.z==Bark && wood.front().p.y==.25f);
    const auto other=supportMesh(supportShape("@catenary","Other pole"),.22f);
    assert(other.size()==mast.size() && other[72].p.y>mast[72].p.y);
    assert(supportShape("@power","Wood pole")=="powerPole");
    const SupportStyle power("@power","Custom line");
    assert(power.key=="@power:Custom line" && supportShape("@power",power.key)=="wood");
    assert(power.tint("wireColor")==0x111223 && power.num("wireY")==.49f);
    assert(power.num("sag")==.04f);
    const auto &slender=rules("deckPier","slender");
    posts.clear();
    DeckPier{.55f,.3f}.build(posts,slender);
    assert(slender.integer("interval")==4 && posts.size()==3*36);
    assert(posts.front().c.x==color(0x445566).x && posts.front().p.z==-.05f);
    std::puts("Pak support shapes, mirrored posts, wire anchors and overrides OK");
}
