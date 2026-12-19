#include "../src/graphics3d/bridge_arch.h"
#include "../src/graphics3d/bridge_stayed.h"
#include <cassert>
#include <cstdio>

using namespace s3d;

// The same longitudinal positions can have different height and ribi
// encodings on opposite sides of a bridge.
static void spans(bool ns, int level, int count, bool flatCrown, bool alternating=false) {
    const auto &spanStyle=rules("span","bow");
    SpanPattern pattern(spanStyle.get("panels"));
    assert(pattern.length==7);
    const int ew[]={2,8,2,10,8,2,8};
    const int highway[]={4,1,4,5,1,4,1};
    const int narrow[]={4,5,5,5,5,5,1};
    const auto sn=alternating?highway:narrow;
    auto z=[&](int x) {
        const int i=x%7;
        if (i==0 || i==6) return level;
        if (i==3 || (flatCrown && x/7==2 && (i==2 || i==4))) return level+1;
        return level-1;
    };
    for (int x=0; x<7*count; ++x) {
        auto read=[&](int d,int h) {
            const int u=x+d;
            if (u<0 || u>=7*count || z(u)!=h) return 0;
            return (ns?sn:ew)[u%7];
        };
        auto span=pattern.find(z(x),ns,read);
        assert(span.panel==x%7 && span.level==level);
        assert(!pattern.matches(span.panel,span.level,!ns,read));
        // A gap or a differently oriented crown must not be bridged.
        for (int missing=0; missing<7; ++missing) {
            auto broken=[&](int d,int h) {
                return d+span.panel==missing ? 0 : read(d,h);
            };
            assert(pattern.find(z(x),ns,broken).panel<0);
        }
        auto peer=[&](int d,int h) {
            const int i=d+span.panel;
            if (i<0 || i>=7) return 0;
            const int shape[]={0,-1,-1,1,-1,-1,0};
            return level+shape[i]==h ? (ns?sn:ew)[i] : 0;
        };
        assert(pattern.matches(span.panel,span.level,ns,peer));
    }
}

static void profile(bool paired) {
    int bars=0, feet=0, sections=0;
    Vec3 previous;
    for (int i=0;i<7;++i) {
        auto block=[&](Vec3 p, Vec3 size, unsigned) {
            if (size.z>1.f) {
                ++bars;
                assert(p.y>.5f && std::abs(p.z+1.5f)<.001f);
                assert(std::abs(size.z-2.024f)<.001f);
            } else if (size.x<.25f) {
                ++feet;
                assert(p.y-size.y*.5f<0);
            }
        };
        auto beam=[&](Vec3 a, Vec3 b, float w, unsigned) {
            if (w<.02f) {
                assert(b.y<.046f && a.y>b.y);
                return;
            }
            a.x+=float(i);
            b.x+=float(i);
            if (sections++) {
                const Vec3 delta=a-previous;
                assert(dot(delta,delta)<.00005f);
            } else assert(a.y<.06f);
            previous=b;
        };
        archPanel(rules("span","bow"),7,i,-.488f,paired?-2.512f:-.488f,block,beam);
    }
    assert(previous.y<.06f && sections==28 && feet==2 && bars==(paired?7:0));
}

static void stayed(float rib, bool blue, bool detail) {
    // A span has a single tower per edge. Each of its fourteen stays
    // consists of two to four collinear sections in different chunks.
    struct Segment { Vec3 a,b; };
    std::vector<Segment> cables;
    int towers=0,anchors=0,starts=0;
    for (int panel=0;panel<7;panel++) {
        Mesh mesh;
        auto beam=[&](Vec3 a,Vec3 b,float width,unsigned) {
            if (width>.02f) return; // Socket sleeve.
            assert(std::abs(a.x)<=.50001f && std::abs(b.x)<=.50001f);
            assert(a.y>b.y && a.z*rib>0 && b.z*rib>0);
            a.x+=panel-3;
            b.x+=panel-3;
            if (panel==3) {
                assert(a.y>.9f && std::abs(a.x)<.09f);
                ++starts;
            }
            if (b.y<0) {
                assert(std::abs(b.x)>1 && std::abs(b.x)<3.5f);
                ++anchors;
            }
            cables.push_back({a,b});
        };
        stayedPanel(mesh,rules("span","fan"),7,panel,rib,-.9f,blue,detail,beam);
        float low=0,high=0;
        for (const auto &v:mesh) {
            assert(std::abs(dot(v.n,v.n)-1.f)<.0001f);
            low=std::min(low,v.p.y);
            high=std::max(high,v.p.y);
        }
        if (high>1) {
            ++towers;
            assert(panel==3 && high==1.5f);
        } else assert(high<.1f);
        assert((low<-.89f)==(panel==0 || panel==3 || panel==6));
    }
    assert(towers==1 && starts==14 && anchors==14);
    for (const auto &c:cables) {
        if (c.b.y<0) continue;
        int matches=0;
        for (const auto &d:cables) {
            if (dot(c.b-d.a,c.b-d.a)>1.e-10f) continue;
            assert(dot(normalize(c.b-c.a),normalize(d.b-d.a))>.9999f);
            ++matches;
        }
        assert(matches==1);
    }
}

static void customSpan() {
    // A shorter, asymmetrical profile with a different through connection.
    const SpanPattern pattern("F0,1,T2,1/2,R0");
    const int z[]={4,5,6,6,4};
    const int bits[]={2,2,10,8,8};
    assert(pattern.length==5);
    int sections=0,bars=0;
    for (int i=0;i<5;++i) {
        auto read=[&](int d,int h) {
            const int index=i+d;
            return index>=0 && index<5 && h==z[index]?bits[index]:0;
        };
        auto found=pattern.find(z[i],false,read);
        assert(found.level==4 && found.panel==i);
        assert(pattern.find(z[i],true,read).panel<0);
        archPanel(DisplayRule{},pattern.length,i,-.45f,-2.55f,
            [&](Vec3,Vec3 size,unsigned) { if (size.z>1) ++bars; },
            [&](Vec3 a,Vec3 b,float width,unsigned) {
                if (width>.02f) {
                    ++sections;
                    assert(a.x>=-.51f && b.x<=.51f);
                }
            });
    }
    assert(bars==5 && sections==20);
    for (auto s:{"","F","T1","F0,T1/","F0,","?,0","F0,0,0,0,R-1234","F0,2/1/2,R0"})
        assert(SpanPattern(s).length==0);

    // The bridge member IDs and their relationship to a span are pak data.
    const auto &left=rules("way","Arch rear");
    const auto &right=rules("way","Arch front");
    assert(left.has("bridgePart") && left.integer("piece")==2 && right.integer("piece")==1);
    assert(left.is("kind","arch") && left.is("span",right.get("span")));
    const auto &pier=rules("way","Pier outer");
    assert(pier.has("seamPier") && pier.is("kind","pier") && pier.is("bent","flared"));
    assert(rules("way","Truss").has("stayCarrier"));
    assert(rules("way","Stayed").is("span","fan"));
    assert(!rules("way","custom_pier").has("bridgePart"));
}

int main() {
    assert(s3d::displayRules().load("assets/pak3d/rules")==0);
    assert(s3d::displayRules().read("tests/fixtures/pak3d/rules/ways.rules")==0);
    customSpan();
    spans(false,4,4,true);
    spans(true,5,4,false); // Four consecutive spans.
    for (float end:{-1.f,1.f}) for (float side:{-1.f,1.f}) {
        int caps=0, faces=0;
        archPier(rules("bent","flared"),end,side,.84f,[&](Vec3 p,Vec3 size,unsigned) {
            assert(std::abs(end*p.x+size.x*.5f-.5f)<1.e-5f);
            if (++caps==1) assert(std::abs(side*p.z-size.z*.5f+.5f)<1.e-5f);
            else assert(std::abs(p.y+size.y*.5f-.84f)<1.e-5f && side*p.z>0);
        },[&](Vec3 a,Vec3 b,Vec3 c,Vec3 d,unsigned) {
            ++faces;
            assert(a.y==d.y && b.y==c.y && b.y>a.y && side*(b.z-a.z)>0);
        });
        assert(caps==2 && faces==4);
    }
    spans(true,5,4,false,true);
    spans(true,4,1,false);
    spans(false,3,1,false);
    profile(true);
    profile(false);
    for (float rib:{-.488f,.488f}) for (bool detail:{false,true})
        for (bool blue:{false,true}) stayed(rib,blue,detail);
    std::puts("Bridge spans, bearings, crossbars and cable stays OK");
}
