#pragma once
// Offline diffuse visibility for OBJ interiors. All ray distances are in metres.
// We bake the contact shadows and the falloff under overhangs, leaving the
// moving sunlight, specular highlights and night lighting to the cab shader.
#include "../src/graphics3d/cab_pack.h"
#include <array>
#include <atomic>
#include <map>
#include <thread>

namespace cab_bake {
using namespace s3d;

struct Triangle {
    Vec3 a,b,c;
    Vec3 center() const { return (a+b+c)*(1.f/3); }
};

// Longest-edge bisection only on flat faces. Leave rounded corners and
// engraved strokes alone. The shadow rays use the original coarse geometry.
inline void subdivide(Mesh &out,Vertex a,Vertex b,Vertex c,float area) {
    auto length2=[](Vec3 d){return dot(d,d);};
    if(length2(cross(b.p-a.p,c.p-a.p))>area*area) {
        float ab=length2(a.p-b.p),bc=length2(b.p-c.p),ca=length2(c.p-a.p);
        if(bc>=ab && bc>=ca) { std::swap(a,b); std::swap(b,c); }
        else if(ca>=ab) { std::swap(a,c); std::swap(b,c); }
        Vertex d=a;
        d.p=(a.p+b.p)*.5f;
        d.n=normalize(a.n+b.n);
        subdivide(out,a,d,c,area);
        subdivide(out,d,b,c,area);
    } else out.insert(out.end(),{a,b,c});
}

inline Mesh refine(const Mesh &mesh,Vec3 eye) {
    Mesh out;
    for(size_t i=0;i<mesh.size();i+=3) {
        const auto &v=mesh[i];
        Vec3 n=v.n, center=(v.p+mesh[i+1].p+mesh[i+2].p)*(1.f/3);
        if(v.mat.z==Emissive || dot(n,eye-center)<0 || dot(n,mesh[i+1].n)<.9999f ||
           dot(n,mesh[i+2].n)<.9999f) {
            out.insert(out.end(),mesh.begin()+i,mesh.begin()+i+3);
            continue;
        }
        // Concentrate the budget on the desktop and the instrument carrier.
        // Large surfaces far from the controls only need broad gradients.
        const Vec3 q=center-eye;
        float step=(n.z>.95f && q.y>-.18f) ? .017f : .037f;
        if(q.z>-.97f && q.y<.15f && std::abs(q.x)<.8f) {
            step=.021f;
            if(n.y>.9f && q.y<-.3f) step=v.mat.z==Vinyl ? .0065f : .012f;
            if(n.z>.99f && center.z>=0 && std::abs(q.y)<.14f && std::abs(q.x)<.45f) {
                step=.008f;
                if(v.mat.z==DialGlass && v.c.x>.5f) step=.003f;
            }
        }
        subdivide(out,mesh[i],mesh[i+1],mesh[i+2],step*step);
    }
    return out;
}

// A bounding volume hierarchy keeps the bake independent of third-party tools.
class Scene {
    struct Node {
        Vec3 lo,hi;
        size_t begin,end,left=0,right=0;
    };
    std::vector<Node> nodes;
    std::vector<Triangle> faces;
    Vec3 window,spread;

    size_t build(size_t begin,size_t end) {
        Vec3 lo=faces[begin].a,hi=lo;
        for(size_t i=begin;i<end;++i) for(Vec3 p:{faces[i].a,faces[i].b,faces[i].c}) {
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        const size_t id=nodes.size();
        nodes.push_back({lo,hi,begin,end});
        if(end-begin>6) {
            const Vec3 d=hi-lo;
            const Vec3 axis=d.x>std::max(d.y,d.z)?Vec3{1,0,0}:d.y>d.z?Vec3{0,1,0}:Vec3{0,0,1};
            const size_t mid=(begin+end)/2;
            std::nth_element(faces.begin()+begin,faces.begin()+mid,faces.begin()+end,
                [&](const Triangle &a,const Triangle &b){return dot(a.center(),axis)<dot(b.center(),axis);});
            nodes[id].left=build(begin,mid);
            nodes[id].right=build(mid,end);
        }
        return id;
    }
    float intersect(size_t id,const Ray &ray,float limit) const {
        const Node &n=nodes[id];
        // rayBox returns the exit distance if the sample is inside the box.
        const float near=rayBox(ray,n.lo,n.hi);
        if(near<0) return limit;
        const Vec3 p=ray.origin;
        if(near>=limit && (p.x<n.lo.x || p.x>n.hi.x || p.y<n.lo.y || p.y>n.hi.y ||
                           p.z<n.lo.z || p.z>n.hi.z)) return limit;
        if(n.left) {
            limit=intersect(n.left,ray,limit);
            return intersect(n.right,ray,limit);
        }
        for(size_t i=n.begin;i<n.end;++i) {
            const auto &t=faces[i];
            float hit=rayTriangle(ray,t.a,t.b,t.c);
            if(hit>0 && hit<limit) limit=hit;
        }
        return limit;
    }

public:
    Scene(const Mesh &room,const Mesh &panel,Vec3 source,Vec3 extent) : window(source),spread(extent) {
        // Printed lines, lights and LCD graphics don't cast shadows.
        for(const Mesh *mesh:{&room,&panel}) for(size_t i=0;i<mesh->size();i+=3) {
            const Vertex *v=mesh->data()+i;
            if(v->mat.z!=Emissive) faces.push_back({v[0].p,v[1].p,v[2].p});
        }
        if(!faces.empty()) build(0,faces.size());
    }
    float visibility(Vec3 pos,Vec3 n) const {
        if(nodes.empty()) return 1;
        const Vec3 origin=pos+n*.00018f;
        // A cosine-weighted hemisphere. The same disk is used at every
        // vertex, so broad smooth surfaces remain free of random speckle.
        static const auto samples=[] {
            std::array<Vec3,144> disk;
            for(size_t i=0;i<disk.size();++i) {
                float t=(float(i)+.5f)/disk.size(), a=2.39996323f*i;
                disk[i]={std::sqrt(t)*std::cos(a),std::sqrt(t)*std::sin(a),std::sqrt(1-t)};
            }
            return disk;
        }();
        Vec3 u=normalize(cross(n,std::abs(n.z)>.8f?Vec3{0,1,0}:Vec3{0,0,1}));
        Vec3 v=cross(n,u);
        float blocked=0;
        for(Vec3 s:samples) {
            float d=intersect(0,{origin,u*s.x+v*s.y+n*s.z},.19f);
            blocked+=1.f/(1.f+320.f*d*d);
        }
        float ao=std::clamp(1.f-blocked/samples.size()+.08f,.09f,1.f);
        // Broad light arriving through the side window. Integrate the
        // window's apparent size, including soft penumbras under grips.
        float light=0;
        for(size_t i=0;i<samples.size();i+=3) {
            Vec3 s=samples[i];
            Vec3 ray=window+Vec3{0,spread.y*s.y,spread.z*s.x}-origin;
            float distance=std::sqrt(dot(ray,ray));
            Vec3 dir=normalize(ray);
            if(dot(n,dir)>0 && intersect(0,{origin,dir},distance)>=distance)
                light+=dot(n,dir)*3.f/samples.size();
        }
        // Preserve some indirect cabin light even inside the deepest recess.
        float energy=.064f+ao*ao*(.43f+1.14f*light);
        return std::pow(std::min(1.2f,energy),1.f/2.2f);
    }
};

// Use one sample per unique point and normal. Split broad, visible surfaces
// before this step; a two-triangle desk would only be shaded at its corners.
inline std::vector<float> bake(const Scene &scene,const Mesh &posed) {
    using Key=std::array<float,6>;
    std::map<Key,size_t> keys;
    std::vector<size_t> index;
    std::vector<cab_detail::Sample> points;
    for(const auto &v:posed) {
        if(v.mat.z==Emissive || dot(v.n,v.p)>.01f) {
            index.push_back(0);
            continue;
        }
        Key k={v.p.x,v.p.y,v.p.z,v.n.x,v.n.y,v.n.z};
        auto [it,added]=keys.emplace(k,points.size()+1);
        if(added) points.push_back({v.p,v.n});
        index.push_back(it->second);
    }
    std::vector<float> values(points.size()+1,1);
    std::atomic_size_t next{0};
    auto worker=[&] {
        for(;;) {
            size_t start=next.fetch_add(32);
            if(start>=points.size()) break;
            for(size_t i=start;i<std::min(start+32,points.size());++i)
                values[i+1]=scene.visibility(points[i].p,points[i].n);
        }
    };
    std::vector<std::thread> pool;
    for(unsigned i=1;i<std::min(8u,std::thread::hardware_concurrency());++i)
        pool.emplace_back(worker);
    worker();
    for(auto &thread:pool) thread.join();
    std::vector<float> result;
    result.reserve(index.size());
    for(size_t i:index) result.push_back(values[i]);
    return result;
}
} // namespace cab_bake
