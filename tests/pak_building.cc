#include "../src/graphics3d/pak_building.h"

#include <cassert>
#include <cstdio>

using namespace s3d;
using namespace s3d::pak;
using namespace s3d::pak::buildings;

namespace {
constexpr uint32_t roof = 0xff39406bu;
constexpr uint32_t south = 0xffd36565u;
constexpr uint32_t east = 0xff62d6a5u;
constexpr uint32_t north = 0xff6958bfu;
constexpr uint32_t west = 0xffd8ad54u;

// Draw an ideal isometric block in a cropped image, at 64 pixels per tile.
// It fills a rectangular plot, with 24 vertical pixels of wall.
Sprite house(int width, int depth, uint32_t front, uint32_t side, float pitch = 0) {
    const int w = 32 * width, d = 32 * depth;
    const int y0 = 8 - int(float(d) * pitch);
    Sprite image(w + d, 32 + (w + d) / 2 - y0, 0, y0);
    for (int u = 0; u < image.w; ++u) {
        const float x = float(u) + .5f;
        float skyline = 1e6f;
        for (int z = 0; z <= d; ++z) {
            const float dx = x + float(z - d);
            if (dx < -.5f || dx > float(w) + .5f)
                continue;
            const float rise = pitch * float(std::min(z, d - z));
            skyline = std::min(skyline, 8 + (dx + float(z)) * .5f - rise);
        }
        const float bottom = float(32 + (w + d) / 2) - .5f * std::abs(x - float(w));
        for (int y = 0; y < image.h; ++y) {
            const float v = float(y + y0) + .5f;
            if (v >= skyline && v < bottom)
                image.pixel(u, y) = v < bottom - 24 ? roof : x < float(w) ? front : side;
        }
    }
    return image;
}

struct Model {
    std::vector<Sprite> textures;
    Mesh mesh;
    float height = 0;
    Model(const Views &views, int w = 1, int d = 1, std::string_view name={}) {
        mesh = reconstruct(views, 64, w, d, [&](const Sprite &s) {
            assert(!s.empty());
            textures.push_back(s);
            return Region{0, 0, float(textures.size() - 1)};
        }, name);
        assert(mesh.size() % 3 == 0);
        for (size_t i = 0; i < mesh.size(); ++i) {
            const auto &v = mesh[i];
            assert(std::abs(v.p.x) <= float(w) * .5f + .0001f &&
                   std::abs(v.p.z) <= float(d) * .5f + .0001f);
            assert(std::isfinite(v.p.y) && v.p.y >= 0);
            height = std::max(height, v.p.y);
            assert(v.mat.z == float(PakSprite));
            assert(v.tex.z == mesh[i - i % 3].tex.z);
            const auto &t = textures.at(size_t(v.tex.z));
            assert(v.tex.x >= 0 && v.tex.x <= float(t.w) && v.tex.y >= 0 && v.tex.y <= float(t.h));
            if (i % 3 == 0) {
                const auto normal = normalize(cross(mesh[i + 1].p - v.p, mesh[i + 2].p - v.p));
                assert(dot(normal, v.n) > .999f);
            }
        }
    }
    void checkFaces(uint32_t s, uint32_t e, uint32_t n, uint32_t w) const {
        int seen = 0;
        for (size_t i = 0; i < mesh.size(); i += 3) {
            const auto uv = (mesh[i].tex + mesh[i + 1].tex + mesh[i + 2].tex) * (1.f / 3);
            const auto pixel = textures.at(size_t(uv.z)).at(int(uv.x), int(uv.y));
            const auto &normal = mesh[i].n;
            if (normal.z > .99f) {
                assert(pixel == s);
                seen |= 1;
            }
            if (normal.x > .99f) {
                assert(pixel == e);
                seen |= 2;
            }
            if (normal.z < -.99f) {
                assert(pixel == n);
                seen |= 4;
            }
            if (normal.x < -.99f) {
                assert(pixel == w);
                seen |= 8;
            }
            if (normal.y > .99f) {
                assert(pixel == roof);
                seen |= 16;
            }
        }
        assert(seen == 31);
    }
};

void assembly() {
    Layers parts;
    Sprite back(2, 1, 1, 0), front(1, 1, 1, 0), raised(1, 1, 2, -1), side(1, 1, 0, 0);
    back.pixel(0, 0) = 0xff0000ff;
    back.pixel(1, 0) = north;
    front.pixel(0, 0) = 0x80ff0000;
    raised.pixel(0, 0) = roof;
    side.pixel(0, 0) = east;
    assert(parts.add(back, 64, 2, 0, 0, 0));
    assert(parts.add(front, 64, 2, 0, 0, 0));
    assert(parts.add(raised, 64, 2, 0, 1, 1));
    assert(parts.add(side, 64, 2, 1, 0, 0));
    const auto image = parts.compose();
    assert(image.x == 2 && image.y == -49);
    assert(image.at(0, 0) == roof);
    assert(image.at(31, 49) == 0xff80007f);
    assert(image.at(32, 49) == north);
    assert(image.at(62, 65) == east);
    assert(image.at(31, 0) == 0);
}

void orientations() {
    Views views;
    assert(Model(views).mesh.empty());
    views[0] = Sprite(32, 32);
    assert(Model(views).mesh.empty());
    views[0] = house(2, 1, south, east);
    Model one(views, 2);
    assert(std::abs(one.height - .675f) < .02f);
    one.checkFaces(south, east, south, east); // Half-turn fills the unseen walls.
    views[2] = house(2, 1, north, west);
    Model two(views, 2);
    two.checkFaces(south, east, north, west);
    views[1] = house(1, 2, east, north);
    views[3] = house(1, 2, west, south);
    Model four(views, 2);
    four.checkFaces(south, east, north, west);
    assert(displayRules().read("tests/reconstruction.rules")==0);
    Model edited(views,2,1,"Altered");
    edited.checkFaces(south,east,south,east);
    assert(edited.textures.size()==1); // raw projection from a single source
    assert(std::abs(edited.height-1.25f*one.height)<.001f);
    Model ground(views,2,1,"Paving");
    assert(ground.height==0 && ground.mesh.size()==6);
    Model tank(views,2,1,"Storage tank");
    assert(tank.height>0 && tank.mesh.size()==16*9);
    views[2] = {};
    Model adjacent(views, 2);
    adjacent.checkFaces(south, east, north, west);
    views[0] = Sprite(96, 96); // Some layouts contain only transparent pixels.
    Model missing(views, 2);
    missing.checkFaces(south, east, north, west);
}

// The houses are directly behind one another in two images. Only the
// two side rotations reveal the space between them.
void depthFromSilhouettes() {
    Views views;
    for (int q = 0; q < 4; ++q) {
        auto &view = views[size_t(q)];
        view = Sprite(64, 64);
        for (int index = 0; index < 2; ++index) {
            const bool rear = (q == 2) ? index == 1 : index == 0;
            float x = rear ? -8.f : 8.f, z = x;
            for (int i = 0; i < q; ++i) {
                const float old = x;
                x = -z;
                z = old;
            }
            const float centre = 32 + x - z;
            const float ground = 48 + (x + z) * .5f;
            const float h = rear ? 24.f : 14.f;
            for (int u = 0; u < 64; ++u) {
                const float delta = std::abs(float(u) + .5f - centre);
                if (delta >= 12)
                    continue;
                for (int v = 0; v < 64; ++v) {
                    float y = float(v) + .5f;
                    if (y < ground - 6 - h + .5f * delta || y >= ground + 6 - .5f * delta)
                        continue;
                    view.pixel(u, v) = rear ? north : south;
                }
            }
        }
    }
    Model result(views);
    bool frontRoof = false, backRoof = false;
    for (const auto &v : result.mesh) {
        if (v.n.y < .99f)
            continue;
        frontRoof |= v.p.x > .1f && v.p.z > .1f && v.p.y > .25f && v.p.y < .47f;
        backRoof |= v.p.x < -.1f && v.p.z < -.1f && v.p.y > .55f;
    }
    assert(frontRoof && backRoof);
}

void details() {
    Views views;
    views[0] = house(1, 1, south, east, .92f);
    Model pitched(views);
    assert(pitched.height > .97f);
    bool near = false, far = false;
    for (const auto &v : pitched.mesh) {
        near |= v.n.y > .3f && v.n.z > .3f;
        far |= v.n.y > .3f && v.n.z < -.3f;
    }
    assert(near && far);
    Layers parts;
    Sprite stack(6, 42, 26, -17);
    std::fill(stack.pixels.begin(), stack.pixels.end(), north);
    parts.add(house(1, 1, south, east), 64, 1, 0, 0, 0);
    parts.add(stack, 64, 1, 0, 0, 0);
    views[0] = parts.compose();
    Model chimney(views);
    assert(chimney.height > 1.5f);
    for (const auto &v : chimney.mesh)
        if (v.p.y > 1)
            assert(std::abs(v.p.x - v.p.z) < .25f);

    // A painted ground tile has no elevation or walls.
    views[0] = Sprite(64, 32, 0, 32);
    for (int u = 0; u < 64; ++u)
        for (int v = 0; v < 32; ++v)
            if (std::abs(float(v) + .5f - 16) * 2 + std::abs(float(u) + .5f - 32) < 32)
                views[0].pixel(u, v) = south;
    Model lawn(views);
    assert(lawn.mesh.size() == 6 && lawn.height == 0);

    // A single-pixel paving guide raised by half a tile should remain
    // a decal, even when no pixel touches the nominal ground diamond.
    views[0] = Sprite(64, 16);
    for (int u = 0; u < 64; ++u)
        views[0].pixel(u, int(std::abs(float(u) + .5f - 32) * .5f)) = south;
    Model guide(views);
    assert(guide.mesh.size() == 6 && guide.height == 0);
}
} // namespace

int main() {
    assert(rules("reconstruction","building").is("spriteShape","auto"));
    assert(!rules("building","Steps back").has("stairsOnly"));
    assembly();
    orientations();
    depthFromSilhouettes();
    details();
    assert(displayRules().read("tests/fixtures/pak3d/rules/fittings.rules")==0);
    assert(rules("building","Steps back").has("stairsOnly"));
    assert(rules("building","Steps back").has("reverseStairs"));
    assert(!rules("building","Steps front").has("reverseStairs"));
    std::puts("pak building tests passed");
}
