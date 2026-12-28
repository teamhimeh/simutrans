// clang++ -std=c++17 -O2 tests/road_transitions.cc -o build/road-transitions && build/road-transitions
#include "../src/graphics3d/streets.h"
#include "../src/graphics3d/terrain_geometry.h"
#include <algorithm>
#include <cassert>
#include <cstdio>

using namespace s3d;

namespace {
bool near(Vec3 a, Vec3 b, float tolerance = 1e-5f) {
    return dot(a - b, a - b) <= tolerance * tolerance;
}

Vec3 right(Vec3 heading) { return cross(heading, {0, 1, 0}); }

// Follow the same physical lane from both ends, including overtaking and yielding.
void traffic(RoadBend bend, Vec3 tile, Vec3 chord, Vec3 in, Vec3 out, RoadPose path) {
    const Vec3 travel = dot(in, out) > .5f ? in : in + out;
    for (bool left : {false, true}) for (int passing : {-1, 0, 1}) {
        float lane = roadLaneOffset * (left ? -1.f : 1.f);
        if (passing > 0) lane = -lane;
        if (passing < 0) lane *= 1.2f;
        const Vec3 target = path.position + right(path.forward) * lane;
        const auto car = roadPose(chord, tile, travel, out, left, passing, bend);
        const auto back = roadPose(chord, tile, travel * -1, in * -1, !left, passing, bend);
        assert(near(car.position, target) && near(back.position, target));
        assert(near(car.forward, path.forward) && near(back.forward, path.forward * -1));
    }
}

// A wide sidewalk can fold inside a turn even when the centreline looks smooth.
void sections(Vec3 center, Vec3 in, Vec3 out, RoadBend straight, RoadBend corner, bool detail) {
    const RoadStyle street{Asphalt, 0x434343, false, false, false};
    Mesh mesh;
    Vec3 end = center, normal = right(in);
    auto check = [&](const WaySpan &s, int, int) {
        assert(near(s.a, end) && near(s.side, normal));
        assert(std::abs(dot(s.endSide, s.endSide) - 1.f) < 1e-5f);
        for (float sign : {-1.f, 1.f}) {
            for (float width : {roadWidth * .5f, .265f, .341f}) {
                const auto edge = s.at(1, sign * width, 0) - s.at(0, sign * width, 0);
                assert(dot(edge, s.b - s.a) > 0);
            }
            const auto point = s.at(1, sign * roadWidth * .5f, roadSurface);
            assert(std::any_of(mesh.begin(), mesh.end(),
                               [&](const Vertex &v) { return near(v.p, point); }));
        }
        end = s.b;
        normal = s.endSide;
    };
    const float start = straight.junctionEdges ? RoadBend::junctionStart : 0.f;
    if (start > 0) {
        end = center + in * start;
        roadSpan(mesh, {center, end, normal, normal}, street, true, false, false,
                 detail, false, false, false, 15, RoadBend::index(in), 15, true);
        assert(std::any_of(mesh.begin(), mesh.end(), [&](const Vertex &v) {
            return near(v.p, end + normal * (roadWidth * .5f) + Vec3{0, roadSurface, 0});
        }));
    }
    auto approach = [&](float t) { return straight.approach(center, in, 2 * start * (1 - t) + t); };
    roadSections(mesh, street, detail, false, false, true, approach, check);
    curvedRoad(mesh, corner, center + in, in, out, street, detail, false, false, check);
    assert(near(end, center + in + out * .5f));
    assert(near(normal, right(normalize(in + out))));
}

// Each half of the straight may lead into a different diagonal. The other
// half must stay straight when it has no turn, even for reverse traffic.
void straightTile(int heading, int before, int after, bool compact) {
    const Vec3 center{3.5f, .375f, 1.5f}, in = roadAxis(heading);
    RoadBend bend;
    const int opposite = (heading + 2) % 4;
    bend.turns[opposite] = before + 1;
    bend.turns[heading] = after + 1;
    if (compact && after >= 0) bend.junctionEdges = 1 << heading;
    for (unsigned step = 0; step <= 256; ++step) {
        const auto p = roadProgress(center - in * .5f, in, step, 256, 181);
        const bool first = step < 128;
        const auto dir = first ? in * -1 : in;
        const auto path = bend.approach(center, dir, std::abs(int(step) - 128) / 128.f, first);
        if ((first ? before : after) < 0 || step == 128)
            assert(near(path.position, p) && near(path.forward, in));
        traffic(bend, center, p, in, in, path);
    }
}

void transition(int heading, int turn, bool parallel, bool compact) {
    const Vec3 in = roadAxis(heading), out = roadAxis(turn);
    const Vec3 center{2.5f, .375f, 4.5f}, seam = center + in * .5f;
    const Vec3 diagonal = normalize(in + out);
    RoadBend straight, corner{true, 1 << turn};
    straight.turns[heading] = corner.turns[(heading + 2) % 4] = turn + 1;
    if (compact) {
        straight.junctionEdges = 1 << heading;
        corner.junctionEdges = 1 << ((heading + 2) % 4);
    }
    if (parallel) {
        // Two disjoint bends in a single OTRP tile use different approach edges.
        const int other = (turn + 2) % 4;
        corner.diagonalEdges |= 1 << other;
        corner.turns[heading] = other + 1;
    }

    auto prev = straight.approach(center, in, 0);
    assert(near(prev.position, center) && near(prev.forward, in));
    auto advance = [&](RoadPose path) {
        // Stay inside the 45 degree wedge without turning back at its exit.
        assert(dot(path.position - seam, in - out) < 1e-5f);
        assert(dot(path.position - prev.position, in) > 0);
        assert(dot(path.forward - prev.forward, out) >= -1e-5f);
        assert(dot(path.forward, in) >= dot(diagonal, in) - 1e-5f);
        if (compact && dot(path.position - center, in) < RoadBend::junctionStart - .001f) {
            assert(std::abs(dot(path.position - center, out)) < 1e-5f);
            assert(near(path.forward, in));
        }
        prev = path;
    };
    for (unsigned step = 1; step <= 128; ++step)
        advance(straight.approach(center, in, step / 128.f));
    const auto start = corner.sample(center + in, in, out, 0);
    assert(near(start.position, prev.position) && near(start.forward, prev.forward));
    for (unsigned step = 0; step <= 181; ++step) {
        const float t = step / 181.f;
        const auto p = roadProgress(seam, in + out, step, 256, 181);
        const auto path = corner.sample(center + in, in, out, t);
        const auto reverse = corner.sample(center + in, out * -1, in * -1, 1 - t);
        assert(near(reverse.position, path.position) && near(reverse.forward, path.forward * -1));
        traffic(corner, center + in, p, in, out, path);
        if (step) advance(path);
    }
    assert(near(prev.position, center + in + out * .5f) && near(prev.forward, diagonal));
    for (bool detail : {false, true}) sections(center, in, out, straight, corner, detail);
}

// The same junction can serve unrelated diagonal arms. A vehicle entering
// from a side street must reach the chosen exit's position and tangent.
void junction(int heading, int turn, int ports) {
    const Vec3 center{5.5f, .25f, 1.5f}, in = roadAxis(heading), out = roadAxis(turn);
    const int entry = (heading + 2) % 4;
    RoadBend hub;
    if (ports & 1) {
        hub.turns[entry] = (turn + 2) % 4 + 1;
        hub.junctionEdges |= 1 << entry;
    }
    if (ports & 2) {
        hub.turns[turn] = heading + 1;
        hub.junctionEdges |= 1 << turn;
    }
    if (ports & 4) {
        hub.turns[heading] = turn + 1;
        hub.junctionEdges |= 1 << heading;
    }
    auto previous = hub.approach(center, in * -1, 1, true);
    for (unsigned step = 0; step <= 128; ++step) {
        const auto p = roadProgress(center - in * .5f, in + out, step, 256, 128);
        const auto path = hub.sample(center, in, out, step / 128.f);
        traffic(hub, center, p, in, out, path);
        if (step == 0) {
            assert(near(path.position, previous.position) && near(path.forward, previous.forward));
        } else {
            const auto delta = path.position - previous.position;
            assert(dot(delta, previous.forward) > 0 && dot(delta, delta) < .0004f);
            assert(dot(previous.forward, path.forward) > .99f);
        }
        previous = path;
    }
    const auto exit = hub.approach(center, out, 1);
    assert(near(previous.position, exit.position) && near(previous.forward, exit.forward));
}

// Two adjacent bends turn toward the same side. A preceding or following
// diagonal shortens their shared edge by one trim. An intervening bend in
// a chain of hairpins can have independent trims on both of its edges.
void hairpin(int heading, int turn, bool before, bool after, bool chain) {
    const Vec3 center{2.5f, .125f, 4.5f}, in = roadAxis(heading), out = roadAxis(turn);
    const int back = (heading + 2) % 4, opposite = (turn + 2) % 4;
    RoadBend first{true, before ? 1 << back : 0}, second{true, after ? 1 << back : 0};
    const float shift = (int(before) + int(after)) * RoadBend::trim;
    first.inset[turn] = second.inset[opposite] = shift;
    if (chain && !before) first.inset[back] = RoadBend::trim;
    if (chain && !after) second.inset[back] = RoadBend::trim;
    const auto shared = center + out * .5f - in * shift;
    const auto a = first.sample(center, in, out, 1);
    const auto b = second.sample(center + out, out, in * -1, 0);
    assert(near(a.position, shared) && near(b.position, shared));
    assert(near(a.forward, out) && near(b.forward, out));

    for (bool detail : {false, true}) {
        const RoadStyle road{Asphalt, 0x333333, false, false, false};
        Mesh mesh;
        auto test = [&](RoadBend bend, Vec3 tile, Vec3 from, Vec3 to) {
            curvedRoad(mesh, bend, tile, from, to, road, detail, false, false,
                       [&](const WaySpan &s, int i, int count) {
                for (float side : {-.341f, .341f})
                    assert(dot(s.at(1, side, 0) - s.at(0, side, 0), s.b - s.a) > 0);
                const float t = float(i + 1) / count;
                const auto point = tile + (from * (t - 1) + to * t) * .5f;
                traffic(bend, tile, point, from, to, {s.b, cross({0, 1, 0}, s.endSide)});
            });
        };
        test(first, center, in, out);
        test(second, center + out, out, in * -1);
    }
}
// No triangle may straddle the change of gradient. Otherwise a raised
// triangle can hide markings or a strip of kerb at the edge of a ramp.
void ramp(int heading,int turn,float rise) {
    const Vec3 axis=roadAxis(heading),perp=roadAxis(turn);
    const Vec3 border{5.5f,0,4.5f};
    const auto a=border-axis*.28f,b=border+axis*.25f;
    WaySpan path{a,b,perp*.7f+axis*.7f,perp};
    Mesh m;
    path.flat(m,0,.4f,roadSurface,0x403932,Asphalt);
    const auto start=m.size();
    path.flat(m,0,.4f,roadSurface,0x403932,Asphalt);
    path.flat(m,.174f,.005f,.026f,0xeeeeee,Paint);
    gradeRoad(m,start,border,axis,.125f,rise);
    assert(m.size()>start+12 && m.size()%3==0 && near(m[0].p,path.at(0,.2f,roadSurface)));
    for (size_t i=start;i<m.size();i+=3) {
        bool plus=false,minus=false;
        for (int j=0;j<3;++j) {
            const auto &v=m[i+j];
            const float d=dot(v.p-border,axis);
            const float y=v.mat.z==Paint ? .026f:roadSurface;
            assert(std::abs(v.p.y-y-.125f-rise*std::max(d,0.f))<1.e-5f);
            assert(std::abs(dot(v.n,v.n)-1.f)<1.e-5f);
            plus|=d>1.e-5f;
            minus|=d<-1.e-5f;
        }
        assert(!(plus && minus));
    }
}

void walk(int heading,int turn) {
    const auto in=roadAxis(heading),out=roadAxis(turn);
    RoadBend approach,corner{true,1<<turn};
    approach.turns[heading]=turn+1;
    corner.turns[(heading+2)%4]=turn+1;
    for (float side:{-.265f,.265f}) {
        // The simulation flips on_left when reversing at a dead end.
        // A return leg must start and finish on that same pavement.
        const auto arrived=walkPose({},in,in,1,-side,false,{});
        const auto departed=walkPose({},in*-1,in*-1,0,side,false,{});
        const auto start=walkPose(in,in,in*-1,0,side,true,{});
        const auto end=walkPose(in,in,in*-1,1,side,true,{});
        assert(near(arrived.position,start.position) && near(end.position,departed.position));
        assert(near(arrived.forward,start.forward) && near(end.forward,departed.forward));
        for (float t:{.1f,.3f,.5f,.8f}) {
            const auto p=walkPose(in,in,in*-1,t,side,true,{});
            assert(std::abs(dot(p.position-arrived.position,right(in)))<1.e-5f);
        }
        const auto a=walkPose({},in,in,1,side,false,approach);
        const auto b=walkPose(in,in,out,0,side,false,corner);
        const auto c=walkPose(in,in,out,0,-side,true,corner);
        assert(near(a.position,b.position) && near(a.position,c.position));
        assert(near(a.forward,b.forward));
        for (float t:{0.f,.125f,.5f,.9f,1.f}) {
            const auto p=walkPose(in,in,out,t,side,false,corner);
            const auto q=corner.sample(in,in,out,t);
            assert(near(p.position,q.position+right(q.forward)*side));
        }
    }
}

// The inside pavement moves less than one world-space float step on
// some subdivisions. Keep the outer half of each quad and its winding.
void distantHairpin(int heading, int turn, float coordinate) {
    const Vec3 center{coordinate, 0, coordinate};
    const Vec3 in = roadAxis(heading), out = roadAxis(turn);
    RoadBend first{true}, second{true, 1 << ((heading + 2) % 4)};
    first.inset[turn] = second.inset[(turn + 2) % 4] = RoadBend::trim;
    const auto end = first.sample(center, in, out, 1);
    const auto start = second.sample(center + out, out, in * -1, 0);
    assert(near(end.position, start.position) && near(end.forward, start.forward));

    Mesh mesh;
    auto prev = first.localSample(in, out, 0);
    for (int i = 1; i <= 16; ++i) {
        const auto next = first.localSample(in, out, float(i) / 16.f);
        const WaySpan s{prev.position, next.position, right(prev.forward), right(next.forward)};
        s.band(mesh, .296f, .340909f, .035f, .035f, 0xaaaaaa, Concrete);
        s.band(mesh, -.340909f, -.296f, .035f, .035f, 0xaaaaaa, Concrete);
        prev = next;
    }
    placeRoadSurface(mesh, 0, center);
    assert(mesh.size() >= 16 * 2 * 3);
    for (size_t i = 0; i < mesh.size(); i += 3) {
        const auto a = mesh[i].p, b = mesh[i + 1].p, c = mesh[i + 2].p;
        assert(cross(b - a, c - a).y > 0);
    }
}

// A shared tram end suppresses zebra paint just like a crossing. Only the
// matching terminal must carry the two pavements past the central square.
void terminal(int heading, bool compact) {
    const Vec3 in=roadAxis(heading), side=right(in);
    const WaySpan span{{},in*(compact ? RoadBend::junctionStart : .5f),side,side};
    RoadStyle style{Asphalt,0x434343,true,true,false};
    style.sidewalkShape="footway";
    for (bool aligned:{false,true}) {
        Mesh mesh;
        style.terminalEdges=aligned;
        roadSpan(mesh,span,style,true,true,false,true,false,false,false,1<<heading,
                 heading,1<<heading,compact);
        float left=1, rightEdge=1;
        for (const auto &v:mesh) {
            assert(v.mat.z!=Paint);
            if (v.mat.z!=Concrete || v.p.y<.033f) continue;
            auto &edge=dot(v.p,side)<0 ? left : rightEdge;
            edge=std::min(edge,dot(v.p,in));
        }
        const float end=(aligned ? -.5f : .5f)*roadWidth;
        assert(std::abs(left-end)<1e-5f && std::abs(rightEdge-end)<1e-5f);
    }
}
// In a double-height slope the upper part of the centre strip used to
// be missing. Exercise both directions and the two half portals too.
void portal() {
    for (float rise : {.225f, .45f, .9f}) for (bool reverse : {false, true}) {
        const float low = -.45f, a = low + (reverse ? rise : 0), b = low + (reverse ? 0 : rise);
        for (bool ceiling : {false, true}) for (int piece : {0, 1, 2}) {
            float area = 0;
            int centre = 0;
            portalTerrain(a, b, low, piece, ceiling, [&](float l, float r, float from, float to) {
                assert(0 <= from && from < to && to <= 1);
                if (l == 0 && r == 1) {
                    ++centre;
                    const float cut = reverse ? to : from;
                    assert(std::abs(a + (b-a)*cut - low - tunnelClearance) < 1e-6f);
                    assert(reverse ? from == 0 : to == 1);
                } else {
                    assert((piece != 1 && r <= .18f) || (piece != 2 && l >= .82f));
                }
                area += (r-l)*(to-from);
            });
            const float open = ceiling ? std::min(tunnelClearance/rise, 1.f) : 1.f;
            assert(centre == (open < 1));
            assert(std::abs(area - (1-open + (piece ? .18f : .36f)*open)) < 1e-6f);
        }
    }
}
} // namespace

int main() {
    portal();
    for (int heading = 0; heading < 4; ++heading) {
        const int left = (heading + 3) % 4, rightTurn = (heading + 1) % 4;
        for (bool compact : {false, true}) {
            terminal(heading,compact);
            for (int before : {-1, left, rightTurn}) for (int after : {-1, left, rightTurn})
                straightTile(heading, before, after, compact);
            for (int turn : {left, rightTurn}) for (bool parallel : {false, true})
                transition(heading, turn, parallel, compact);
        }
        for (int turn : {left, rightTurn}) {
            walk(heading,turn);
            for (float x : {1.5f, 8192.5f, 16384.5f, 32760.5f}) distantHairpin(heading, turn, x);
            for (float rise:{-.5f,-.25f,.25f,.5f}) ramp(heading,turn,rise);
            for (int ports : {1, 2, 3, 4}) junction(heading, turn, ports);
            for (bool before : {false, true}) for (bool after : {false, true}) {
                hairpin(heading, turn, before, after, false);
                if (!before || !after) hairpin(heading, turn, before, after, true);
            }
        }
    }
    std::puts("Road transitions passed");
}
