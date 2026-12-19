#pragma once
#include <cstdint>
#include <string>

namespace s3d {
namespace meadow_detail {
// One tuft takes five random values for its placement and colour, followed
// by three per blade. Compose affine maps modulo 2^32 so vertices can access
// the original sequence independently, even when drawn in a shadow pass.
struct Jump {
    std::uint32_t a, b;
    constexpr std::uint32_t operator()(std::uint32_t seed) const { return a * seed + b; }
    constexpr Jump twice() const { return {a * a, a * b + b}; }
};
constexpr Jump step{1664525u, 1013904223u};
constexpr Jump stride(unsigned length) {
    Jump j{1, 0};
    for (unsigned i = 0; i < length; ++i)
        j = {step.a * j.a, step(j.b)};
    return j;
}
constexpr Jump tuft = stride(20), blade = stride(3);
constexpr std::uint32_t advance(std::uint32_t seed, Jump jump, unsigned count) {
    while (count) {
        if (count & 1u)
            seed = jump(seed);
        count >>= 1;
        jump = jump.twice();
    }
    return seed;
}
constexpr bool checkSequence(std::uint32_t seed) {
    auto state = seed;
    for (unsigned i = 0; i < 620; ++i) {
        const auto group = advance(seed, tuft, i);
        if (group != state)
            return false;
        for (int k = 0; k < 5; ++k)
            state = step(state);
        const auto base = state;
        for (unsigned j = 0; j < 5; ++j) {
            if (advance(base, blade, j) != state)
                return false;
            state = step(step(step(state)));
        }
    }
    return true;
}
static_assert(checkSequence(0xdeadbeefu), "Meadow jump must match sequential grass generation");

// Emit fixed jumps at program startup. No per-vertex loop over preceding
// tufts and no dynamically indexed constant arrays on GLSL 1.50 drivers.
inline std::string skipCode(Jump jump, unsigned count) {
    std::string code;
    for (unsigned bit = 1; bit < count; bit <<= 1) {
        code += "    if ((indexBits & " + std::to_string(bit) + "u) != 0u) seed=seed*" +
                std::to_string(jump.a) + "u+" + std::to_string(jump.b) + "u;\n";
        jump = jump.twice();
    }
    return code;
}
} // namespace meadow_detail

// Draw 15 vertices per tuft. tile contains map X/Z and the seed's low/high
// 16-bit halves, all exactly representable in a vec4. Heights are NW,NE,SE,SW.
inline const std::string meadowGLSL = R"GLSL(
float meadowRandom(inout uint seed) {
    seed = seed*1664525u+1013904223u;
    return float(seed >> 8u)/16777216.;
}
void meadowVertex(vec4 tile, vec4 heights, float track, out vec3 p, out vec3 n, out vec3 c) {
    uint seed=uint(tile.z) | (uint(tile.w)<<16u);
    uint indexBits=uint(gl_VertexID/15);
)GLSL" + meadow_detail::skipCode(meadow_detail::tuft, 620) +
                                      R"GLSL(
    float x=meadowRandom(seed);
    float z=meadowRandom(seed);
    vec3 nw=vec3(tile.x, heights.x, tile.y);
    vec3 ne=vec3(tile.x+1., heights.y, tile.y);
    vec3 se=vec3(tile.x+1., heights.z, tile.y+1.);
    vec3 sw=vec3(tile.x, heights.w, tile.y+1.);
    vec3 pos=nw*(1.-max(x,z))+se*min(x,z)+(x>z?ne:sw)*abs(x-z);
    float height=(.003+.009*meadowRandom(seed))*(track>.5?1.37:1.);
    vec3 tint=(meadowRandom(seed)<.27?vec3(168.,148.,76.):vec3(96.,113.,55.))/255.;
    tint *= .8+meadowRandom(seed)*.42;
    indexBits=uint((gl_VertexID%15)/3);
)GLSL" + meadow_detail::skipCode(meadow_detail::blade, 5) +
                                      R"GLSL(
    float dx=meadowRandom(seed)-.5;
    float dz=meadowRandom(seed)-.5;
    vec3 extent=vec3(dx,0.,dz);
    vec3 root=pos+extent*.009;
    n=normalize(vec3(dx,.69,dz));
    int corner=gl_VertexID%3;
    if(corner==2) {
        p=root+extent*height+vec3(0.,height*(.6+meadowRandom(seed)*.5),0.);
        c=tint*1.25;
    } else {
        vec3 w=vec3(dz,0.,-dx);
        if(dot(w,w)>1.e-16) w=normalize(w)*.00093;
        p=corner==0?root-w:root+w;
        c=tint*.57;
    }
}
)GLSL";
} // namespace s3d
