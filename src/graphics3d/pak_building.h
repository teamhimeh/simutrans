#pragma once
#include "pak_building_survey.h"
#include "pak_reconstruction.h"
#include "pak_scenery.h"

namespace s3d::pak::buildings {
// A cell may be cropped or taller than the nominal raster. Its x/y anchor
// still refers to the original square, including all transparent margins.
struct Layers {
    std::vector<Sprite> parts;
    size_t pixels = 0;
    static constexpr int limit = 4096;

    bool add(Sprite image, int raster, int depth, int x, int z, int level) {
        if (image.empty())
            return true;
        if ((pixels += image.pixels.size()) > limit * limit)
            return false;
        image.x += (x - z + depth - 1) * raster / 2;
        image.y += (x + z) * raster / 4 - level * raster;
        parts.push_back(std::move(image));
        return true;
    }

    Sprite compose() const {
        if (parts.empty())
            return {};
        int x0 = parts[0].x, y0 = parts[0].y, x1 = x0, y1 = y0;
        for (const auto &s : parts) {
            x0 = std::min(x0, s.x);
            y0 = std::min(y0, s.y);
            x1 = std::max(x1, s.x + s.w);
            y1 = std::max(y1, s.y + s.h);
        }
        if (x1 - x0 > limit || y1 - y0 > limit)
            return {};
        Sprite dst(x1 - x0, y1 - y0, x0, y0);
        for (const auto &s : parts)
            for (int y = 0; y < s.h; ++y)
                for (int x = 0; x < s.w; ++x) {
                    const uint32_t p = s.at(x, y), a = p >> 24;
                    if (!a)
                        continue;
                    auto &q = dst.pixel(x + s.x - x0, y + s.y - y0);
                    if (a == 255 || !q) {
                        q = p;
                        continue;
                    }
                    const unsigned b = ((q >> 24) * (255 - a) + 127) / 255;
                    auto channel = [&](int shift) {
                        return ((((p >> shift) & 255) * a + ((q >> shift) & 255) * b) / (a + b))
                               << shift;
                    };
                    q = ((a + b) << 24) | channel(16) | channel(8) | channel(0);
                }
        return dst;
    }
};

// Parks can consist entirely of trees, and houses often have one or
// two next to the roof. Separate the broken green silhouettes before
// fitting straight eaves. Keep continuous green roofs and tanks intact.
inline Mesh foliage(const Projection &p, const Sprite &s, Sprite &masked, const Upload &upload) {
    const int n = int(p.width + p.depth);
    auto at = [&](int u, int v) { return s.at(u - s.x, v - s.y); };
    auto green = [](uint32_t c) {
        const auto r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        return (c >> 24) >= 96 &&
               ((g * 10 > r * 11 + 40 && g * 10 > b * 11 + 30) || (g + 10 >= r && g >= b * 2 + 8));
    };
    const int none = Layers::limit * 4;
    Columns<int> top(n, none);
    for (int x = 0; x < n; ++x) {
        const int edge = int(p.unit * .94f + std::abs(float(x) + .5f - p.depth) * .5f);
        int y = s.y;
        while (y < edge && y < s.y + s.h && (at(x, y) >> 24) < 96)
            ++y;
        if (y >= edge || y >= s.y + s.h)
            continue;
        int leaves = 0, solid = 0;
        for (int j = y; float(j) < float(y) + std::max(6.f, p.unit * .25f); ++j) {
            leaves += green(at(x, j));
            solid += (at(x, j) >> 24) >= 96;
        }
        if ((green(at(x, y)) || green(at(x, y + 1))) && leaves >= 2 && leaves * 2 >= solid)
            top[x] = y;
    }
    Mesh result;
    for (int l = 0; l < n;) {
        if (top[l] == none) {
            ++l;
            continue;
        }
        int r = l + 1, lowest = l, highest = l;
        for (int j = r; j < n && j - r < 2; ++j) {
            if (top[j] == none)
                continue;
            if (float(top[lowest] - top[highest]) > .32f * p.unit &&
                float(top[lowest] - top[j]) > .17f * p.unit) {
                r = lowest + 1;
                break;
            }
            if (top[j] < top[highest])
                highest = lowest = j;
            if (top[j] > top[lowest])
                lowest = j;
            r = j + 1;
        }
        const int x0 = l, span = r - l, mid = (l + r) / 2;
        l = r;
        if (span < 3 || float(span) > p.unit * 1.4f)
            continue;
        const int y0 = *std::min_element(top.begin() + x0, top.begin() + r);
        int rough = 0;
        for (int x = x0 + 1; x < r; ++x)
            rough += std::abs(top[x] - top[x - 1]) >= 2;
        int bottom = y0, holes = 0, leaves = 0, dark = 255, bright = 0;
        const int end = int(std::min(float(y0) + p.unit * 1.7f,
                                     p.unit + p.centre() - std::abs(float(mid) - p.width) * .5f));
        for (int y = y0;
             y < end && y - bottom <= std::max(2, int(float(span) * (bottom > y0 ? .15f : .32f)));
             ++y) {
            int row = 0;
            for (int x = x0; x < r; ++x) {
                const auto c = at(x, y);
                if (green(c)) {
                    ++row;
                    dark = std::min(dark, int((c >> 8) & 255));
                    bright = std::max(bright, int((c >> 8) & 255));
                }
                holes += y > top[x] && (c >> 24) < 96;
            }
            leaves += row;
            if (row * 6 > span)
                bottom = y + 1;
        }
        const int h = bottom - y0;
        if (p.unit + std::abs(float(mid) - p.depth) * .5f - float(y0) < p.unit * .16f ||
            bright - dark < 14 || float(h) < std::max(float(span) * .58f, p.unit * .28f) ||
            leaves * 5 < h * span ||
            (holes * 16 < h * span && rough * 5 < span && float(span) > p.unit * .35f))
            continue;

        const Outline o{x0, r, float(mid), float(y0), 0, false, true};
        const auto b = footprint(p, o, 2 * (float(bottom) - p.ground()));
        const float cx = (b.x0 + b.x1) * .5f, cz = (b.z0 + b.z1) * .5f;
        const auto pos = p.world({cx, 0, cz});
        const float height = (p.screen({cx, 0, cz}).y - float(y0)) * .9f / p.unit;
        if (height <= 0 || height > 2.f)
            continue;
        Sprite crown(span, h);
        if (masked.empty())
            masked = s;
        for (int y = y0; y < bottom; ++y) {
            int last = -1;
            for (int x = x0; x < r; ++x) {
                if (!green(at(x, y)))
                    continue;
                crown.pixel(x - x0, y - y0) = at(x, y);
                masked.pixel(x - s.x, y - s.y) = 0;
                if (last >= 0)
                    for (int k = last + 1; k < x; ++k)
                        crown.pixel(k - x0, y - y0) = at(2 * k < last + x ? last : x, y);
                last = x;
            }
            if (last < 0 && y > y0)
                for (int x = 0; x < span; ++x)
                    crown.pixel(x, y - y0) = crown.at(x, y - y0 - 1);
        }
        auto tree = revolve(crown, (b.x1 - b.x0) / p.unit, height, upload, 5);
        for (auto &v : tree)
            v.p = v.p + pos;
        result.insert(result.end(), tree.begin(), tree.end());
    }
    return result;
}

// Two touching rounded objects can have a deep notch at the top and
// narrow, visibly detached bases. Loft each silhouette separately so
// that open air underneath isn't stretched into a wall.
inline Mesh roundedPair(const Survey &plot, const Outline &o, const Upload &upload) {
    const auto &p = plot.proj;
    const auto l = o.left, r = o.right;
    if (float(r - l) < p.unit * .8f || r - l < 12)
        return {};
    int split = l;
    float valley = 0;
    for (int x = l + (r - l) / 3; x < r - (r - l) / 3; ++x) {
        const float depth = plot.sky[x] - std::max(plot.sky[(l + x) / 2], plot.sky[(x + r) / 2]);
        if (depth > valley) {
            valley = depth;
            split = x;
        }
    }
    if (valley < .08f * p.unit)
        return {};
    Sprite items[2];
    Block positions[2];
    for (int k : {0, 1}) {
        const int a = k ? split : l, b = k ? r : split, span = b - a;
        int top = int(plot.sky[a]), end = top, open = 0;
        for (int x = a; x < b; ++x) {
            top = std::min(top, int(plot.sky[x]));
            const int y = int(plot.sky[x] + plot.run[x]);
            end = std::max(end, y);
            open += float(y) < p.ground() + p.centre() * .5f - p.unit * .16f &&
                    (plot.pixel(x, y + 1) >> 24) < 96;
        }
        if (float(open) < float(span) * .48f || float(end - top) < float(span) * .75f ||
            float(end - top) > float(span) * 2.1f ||
            plot.sky[(a + b) / 2] > std::min(plot.sky[a], plot.sky[b - 1]) - .06f * float(span))
            return {};
        items[k] = Sprite(span, end - top);
        for (int x = a; x < b; ++x)
            for (int y = int(plot.sky[x]); float(y) < plot.sky[x] + plot.run[x]; ++y)
                items[k].pixel(x - a, y - top) = plot.pixel(x, y);
        positions[k] = footprint(p, {a, b, float(a + b) * .5f, float(top), 0, false, true},
                                 2 * (float(end) - p.ground()));
    }
    Mesh result;
    for (int k : {0, 1}) {
        const auto &b = positions[k];
        const auto offset = p.world({(b.x0 + b.x1) * .5f, 0, (b.z0 + b.z1) * .5f});
        auto object =
            revolve(items[k], (b.x1 - b.x0) / p.unit, .9f * float(items[k].h) / p.unit, upload, 9);
        for (auto &v : object)
            v.p = v.p + offset;
        result.insert(result.end(), object.begin(), object.end());
    }
    return result;
}

struct Cutout {
    int left, right, bottom;
};

inline const Block *occluded(const std::vector<Block> &blocks, Vec3 p, int q) {
    const bool east = q == 0 || q == 1, south = q == 0 || q == 3;
    for (const auto &b : blocks) {
        const float nearX = east ? b.x0 - p.x : p.x - b.x1;
        const float nearZ = south ? b.z0 - p.z : p.z - b.z1;
        const float farX = east ? b.x1 - p.x : p.x - b.x0;
        const float farZ = south ? b.z1 - p.z : p.z - b.z0;
        if (std::max({nearX, nearZ, 0.f, b.bottom - p.y}) <
            std::min({farX, farZ, b.height + b.rise - p.y}))
            return &b;
    }
    return nullptr;
}

struct Painter {
    const Projection &proj;
    OrientedViews views;
    const Upload &upload;
    Mesh mesh;
    std::vector<size_t> quads{};

    void face(int q, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 mirror = {}) {

        const Vec3 normal = normalize(cross(proj.world(b - a), proj.world(c - a)));
        if (dot(c - d, c - d) > 0 &&
            (normal.y > .01f || std::abs(normal.x) > .999f || std::abs(normal.z) > .999f))
            quads.push_back(mesh.size());
        int index = 0;
        for (Vec3 p : {a, b, c, a, c, d}) {
            if (++index > 3 && dot(c - d, c - d) == 0)
                break;
            const auto pos = proj.world(p);
            if (mirror.y != 0)
                p = {mirror.x - p.x, p.y, mirror.z - p.z};
            const auto uv = proj.screen(p, q);
            mesh.push_back(
                {pos, normal, {1, 1, 1}, material(PakSprite), {uv.x, uv.y, float(-1 - q)}});
        }
    }

    // Extend the closest opaque texel under cutout edges. An approximate
    // silhouette should never punch a hole through the side of a house.
    static void fill(Sprite &tex) {
        int prev = -1;
        for (int x = 0; x < tex.w; ++x) {
            int last = -1;
            for (int y = 0; y < tex.h; ++y) {
                auto &p = tex.pixel(x, y);
                if ((p >> 24) < 96)
                    continue;
                p |= 0xff000000u;
                for (int i = last + 1; i < y; ++i)
                    tex.pixel(x, i) = tex.at(x, last >= 0 && i - last < y - i ? last : y);
                last = y;
            }
            if (last < 0)
                continue;
            for (int y = last + 1; y < tex.h; ++y)
                tex.pixel(x, y) = tex.at(x, last);
            for (int i = prev + 1; i < x; ++i)
                for (int y = 0; y < tex.h; ++y)
                    tex.pixel(i, y) = tex.at(prev >= 0 && i - prev < x - i ? prev : x, y);
            prev = x;
        }
        for (int x = prev + 1; x < tex.w; ++x)
            for (int y = 0; y < tex.h; ++y)
                tex.pixel(x, y) = tex.at(prev, y);
    }

    uint32_t sample(int q, int x, int y, const std::vector<Cutout> &cuts) const {
        if (!q)
            for (auto cut : cuts) {
                // Hide the chimney baked into the roof once it has its own
                // mesh. Continue the neighbouring pixels underneath it.
                if (x < cut.left || x >= cut.right || y >= cut.bottom)
                    continue;
                const int edge = 2 * x < cut.right + cut.left ? cut.left : cut.right;
                x = 2 * edge - 1 - x;
                break;
            }
        const auto &s = views[q];
        return s.at(x - s.x, y - s.y);
    }

    // Resample a rectangular facade or roof in its own plane. Merely
    // projecting the diagonal source UVs leaves every window zigzagging
    // when magnified. Infer which of the two possible 2:1 step patterns
    // the artist used by measuring agreement of neighbouring columns.
    void rectify(size_t i, const std::vector<Cutout> &cuts) {
        auto *v = &mesh[i];
        const auto a = v[0].tex, b = v[1].tex, d = v[5].tex;
        const int q = -1 - int(a.z);
        const bool wall = v[0].n.y == 0;
        auto dim = [](float f) {
            return std::clamp(int(std::round(std::abs(f))), 1, Layers::limit);
        };
        Sprite t(dim(b.x - a.x), dim(wall ? a.y - d.y : d.x - a.x));
        if (wall) {
            const int x0 = int(std::floor(a.x + .5f));
            const int y0 = int(std::round(std::min(a.y, b.y) - (a.y - d.y)));
            auto row = [&](int x, int phase) {
                return y0 + ((a.y < b.y ? x : t.w - 1 - x) + phase) / 2;
            };
            float error[2] = {};
            for (int phase : {0, 1})
                for (int x = 1; x < t.w; ++x) {
                    const int y1 = row(x - 1, phase), y2 = row(x, phase);
                    for (int y = 0; y < t.h; y += std::max(1, t.h / 48))
                        error[phase] += Survey::contrast(sample(q, x0 + x - 1, y1 + y, cuts),
                                                         sample(q, x0 + x, y2 + y, cuts));
                }
            for (int x = 0; x < t.w; ++x) {
                const int y1 = row(x, error[1] < error[0]);
                for (int y = 0; y < t.h; ++y)
                    t.pixel(x, t.h - 1 - y) = sample(q, x0 + x, y1 + y, cuts);
            }
        } else {
            for (int y = 0; y < t.h; ++y)
                for (int x = 0; x < t.w; ++x) {
                    const auto uv = a + (b - a) * ((float(x) + .5f) / float(t.w)) +
                                    (d - a) * ((float(y) + .5f) / float(t.h));
                    t.pixel(x, y) = sample(q, int(std::floor(uv.x)), int(std::floor(uv.y)), cuts);
                }
        }
        fill(t);
        const auto region = upload(t);
        for (int j = 0; j < 6; ++j)
            v[j].tex = region.uv(float((j == 1 || j == 2 || j == 4) ? t.w : 0),
                                 float((j == 2 || j >= 4) ? t.h : 0));
    }

    void textures(const std::vector<Cutout> &cuts, bool resample) {
        if (resample)
            for (auto i : quads)
                rectify(i, cuts);
        // Gable triangles and curved tank walls share a projected crop.
        for (int q = 0; q < 4; ++q) {
            int u0 = 100000, v0 = 100000, u1 = -100000, v1 = -100000;
            for (auto &v : mesh)
                if (int(v.tex.z) == -1 - q) {
                    u0 = std::min(u0, int(std::floor(v.tex.x)));
                    v0 = std::min(v0, int(std::floor(v.tex.y)));
                    u1 = std::max(u1, int(std::ceil(v.tex.x)));
                    v1 = std::max(v1, int(std::ceil(v.tex.y)));
                }
            if (u1 <= u0 || v1 <= v0)
                continue;
            Sprite tex(std::min(u1 - u0, Layers::limit), std::min(v1 - v0, Layers::limit));
            for (int x = 0; x < tex.w; ++x)
                for (int y = 0; y < tex.h; ++y)
                    tex.pixel(x, y) = sample(q, x + u0, y + v0, cuts);
            fill(tex);
            const auto region = upload(tex);
            for (auto &v : mesh)
                if (int(v.tex.z) == -1 - q)
                    v.tex = region.uv(std::clamp(v.tex.x - float(u0), 0.f, float(tex.w)),
                                      std::clamp(v.tex.y - float(v0), 0.f, float(tex.h)));
        }
    }

    // A painted footprint also contains the image of the walls in front
    // of it. Never project that piece of artwork a second time on the lawn.
    void ground(const std::vector<Block> &blocks, const Survey &plot, Outline detached) {
        const float x = proj.width * .5f, z = proj.depth * .5f;
        for (const auto &b : blocks)
            if (!b.round && b.x0 <= -x && b.x1 >= x && b.z0 <= -z && b.z1 >= z)
                return;
        Sprite tex(std::min(512, int(proj.width)), std::min(512, int(proj.depth)));
        bool any = false;
        for (int v = 0; v < tex.h; ++v)
            for (int u = 0; u < tex.w; ++u) {
                Vec3 p{(float(u) + .5f) * proj.width / float(tex.w) - x, 0,
                       (float(v) + .5f) * proj.depth / float(tex.h) - z};
                int q = 0;
                if (auto b = occluded(blocks, p, 0)) {
                    for (int a : {2, 1, 3})
                        if (views.present(a) && !occluded(blocks, p, a)) {
                            q = a;
                            break;
                        }
                    if (!q) {
                        // Reflect the opposite margin into the hidden area.
                        // A very narrow strip would produce stretched stripes.
                        const float dw = x - b->x1, dz = z - b->z1;
                        if (p.x < b->x0 && dw >= std::max(2.f, (x + b->x0) * .3f))
                            p.x = b->x1 + (b->x0 - p.x) * dw / (x + b->x0);
                        if (p.z < b->z0 && dz >= std::max(2.f, (z + b->z0) * .3f))
                            p.z = b->z1 + (b->z0 - p.z) * dz / (z + b->z0);
                        if (occluded(blocks, p, 0))
                            continue;
                    }
                }
                const Vec3 uv = proj.screen(p, q);
                const auto &s = views.source[(views.origin + q) & 3];
                const int col = int(std::floor(uv.x)), row = int(std::floor(uv.y));
                if (!q && col >= detached.left && col < detached.right &&
                    float(row) >= plot.sky[col] && float(row) < plot.sky[col] + plot.run[col])
                    continue;
                auto c = s.at(col - s.x, row - s.y);
                any |= (c >> 24) > 0;
                tex.pixel(u, v) = c;
            }
        // Some painted guides are anchored a whole half-tile above
        // the standard diamond. Align their rear edge if no regular
        // sample found artwork at all.
        if (!any && blocks.empty() && !views.masked) {
            std::vector<float> offsets;
            for (int i = 0; i < plot.sky.size(); ++i)
                if (plot.run[i] > 0)
                    offsets.push_back(plot.sky[i] - proj.unit -
                                      .5f * std::abs(float(i) + .5f - proj.depth));
            if (!offsets.empty()) {
                const int dy = int(std::round(quantile(offsets, .3f)));
                for (int v = 0; v < tex.h; ++v)
                    for (int u = 0; u < tex.w; ++u) {
                        const auto uv =
                            proj.screen({(float(u) + .5f) * proj.width / float(tex.w) - x, 0,
                                         (float(v) + .5f) * proj.depth / float(tex.h) - z});
                        auto c = plot.pixel(int(uv.x), int(uv.y) + dy);
                        tex.pixel(u, v) = c;
                        any |= (c >> 24) > 0;
                    }
            }
        }
        if (!any)
            return;
        // Inpaint only lots whose outside border is fully paved. The
        // uncovered centre beneath a house is invisible, but narrow
        // slivers at the eaves otherwise reveal the wrong terrain.
        int border = 0;
        for (int i = 0; i < plot.sky.size(); ++i) {
            const int y0 =
                int(proj.unit + proj.centre() - .5f * std::abs(float(i) + .5f - proj.width));
            border += (plot.pixel(i, y0 - 1) >> 24) >= 96;
        }
        if (border * 10 > plot.sky.size() * 9)
            fill(tex);
        const auto reg = upload(tex);
        for (auto pos : {Vec3{-x, 0, -z}, Vec3{-x, 0, z}, Vec3{x, 0, z}, Vec3{-x, 0, -z},
                         Vec3{x, 0, z}, Vec3{x, 0, -z}})
            mesh.push_back({proj.world(pos),
                            {0, 1, 0},
                            {1, 1, 1},
                            material(PakSprite),
                            reg.uv(float(pos.x > 0 ? tex.w : 0), float(pos.z > 0 ? tex.h : 0))});
    }

    void cylinder(Block b) {
        const Vec3 centre{(b.x0 + b.x1) * .5f, 0, (b.z0 + b.z1) * .5f};
        const Vec3 up{0, b.height, 0};
        const int slices = b.x1 - b.x0 < 8 ? 8 : 16;
        auto rim = [&](int i) {
            const float angle = float(i % slices) * 6.283185307f / float(slices);
            return centre + Vec3{std::sin(angle), 0, std::cos(angle)} * ((b.x1 - b.x0) * .5f);
        };
        for (int i = 0; i < slices; ++i) {
            const auto a = rim(i), c = rim(i + 1);
            const bool back = dot(a + c - centre * 2, {1, 0, 1}) < 0;
            const int q = back && views.present(2) ? 2 : 0;
            face(q, a, c, c + up, a + up,
                 back && !q ? Vec3{centre.x * 2, 1, centre.z * 2} : Vec3{});
            face(0, centre + up, a + up, c + up, c + up);
        }
    }

    void block(const Block &b, const std::vector<Block> &blocks = {}) {
        if (b.round) {
            cylinder(b);
            return;
        }
        const Vec3 nw{b.x0, b.bottom, b.z0}, sw{b.x0, b.bottom, b.z1}, se{b.x1, b.bottom, b.z1},
            ne{b.x1, b.bottom, b.z0};
        const Vec3 up{0, b.height - b.bottom, 0};
        // Each wall is visible from two layouts. Prefer the one with
        // the least obstruction by a neighbouring wing or tower.
        auto view = [&](Vec3 a, Vec3 u, Vec3 v, std::initializer_list<int> choices) {
            int best = 0, blocked = 16;
            for (int q : choices) {
                if (!views.present(q))
                    continue;
                int cost = 0;
                for (int x = 0; x < 4; ++x)
                    for (int y = 0; y < 4; ++y) {
                        const auto point =
                            a + u * ((float(x) + .5f) / 4) + v * ((float(y) + .5f) / 4);
                        const auto uv = proj.screen(point, q);
                        const auto &image = views[q];
                        const auto texel = image.at(int(uv.x) - image.x, int(uv.y) - image.y);
                        const auto *other = occluded(blocks, point, q);
                        cost += (texel >> 24) < 96 || (other && other != &b);
                    }
                if (cost < blocked) {
                    blocked = cost;
                    best = q;
                }
                if (!cost)
                    break;
            }
            return best;
        };
        const int s = view(sw, se - sw, up, {0, 3}), e = view(se, ne - se, up, {1, 0});
        const int n = view(ne, nw - ne, up, {2, 1}), w = view(nw, sw - nw, up, {3, 2});
        face(s, sw, se, se + up, sw + up);
        face(e, se, ne, ne + up, se + up);
        const Vec3 mirror{b.x0 + b.x1, 1, b.z0 + b.z1};
        face(n, ne, nw, nw + up, ne + up, n ? Vec3{} : mirror);
        face(w, nw, sw, sw + up, nw + up, w ? Vec3{} : mirror);
        if (b.rise <= 0) {
            face(view(nw + up, sw - nw, ne - nw, {0, 2, 1, 3}), nw + up, sw + up, se + up, ne + up);
        } else {
            const Vec3 ridge{0, b.height + b.rise, 0};
            if (b.ridgeX) {
                const Vec3 a = (nw + sw) * .5f + ridge, c = (ne + se) * .5f + ridge;
                const auto tip = (ridge - up) * .5f;
                const int gable = view(nw + up, sw - nw, tip, {3, 2});
                face(view(se + up, ne - se, tip, {1, 0}), se + up, ne + up, c, c);
                face(gable, nw + up, sw + up, a, a, gable ? Vec3{} : mirror);
                const int roof = view(nw + up, a - (nw + up), ne - nw, {2, 1});
                face(view(a, (sw + up) - a, c - a, {0, 3}), a, sw + up, se + up, c);
                face(roof, nw + up, a, c, ne + up, roof ? Vec3{} : mirror);
            } else {
                const Vec3 a = (nw + ne) * .5f + ridge, c = (sw + se) * .5f + ridge;
                const auto tip = (ridge - up) * .5f;
                const int gable = view(ne + up, nw - ne, tip, {2, 1});
                face(view(sw + up, se - sw, tip, {0, 3}), sw + up, se + up, c, c);
                face(gable, ne + up, nw + up, a, a, gable ? Vec3{} : mirror);
                const int roof = view(nw + up, sw - nw, a - (nw + up), {3, 2});
                face(view(c, (se + up) - c, a - c, {0, 1}), c, se + up, ne + up, a);
                face(roof, nw + up, sw + up, c, a, roof ? Vec3{} : mirror);
            }
        }
    }
};

inline Mesh reconstruct(const Views &source, int raster, int width, int depth,
                        const Upload &upload, std::string_view name={}, std::string_view category="building") {
    if (raster < 4 || raster > 1024 || width < 1 || depth < 1 ||
        (int64_t(width) + depth) * raster > 2 * Layers::limit)
        return {};
    // Some add-ons provide only a subset of rotations. Work in an
    // orientation that actually has artwork and rotate the mesh back.
    const Reconstruction spec(category,category,name);
    const auto mask=spec.views(15);
    const auto shape=spec.get("spriteShape");
    const bool resample=spec.get("spriteProjection")!="raw";
    OrientedViews views{source, 0};
    for (size_t i = 0; i < source.size(); ++i) {
        const auto &pixels = source[i].pixels;
        views.valid[i] = (mask&(1u<<i)) &&
            std::any_of(pixels.begin(), pixels.end(), [](uint32_t c) { return (c >> 24) >= 96; });
    }
    while (views.origin < 4 && !views.present(0))
        ++views.origin;
    if (views.origin == 4)
        return {};
    if (views.origin & 1)
        std::swap(width, depth);
    const float unit = float(raster) * .5f;
    Projection p{unit, float(width) * unit, float(depth) * unit};
    Sprite masked;
    Mesh trees;
    if (shape!="ground" && spec.enabled("spriteTrees"))
        trees = foliage(p, views[0], masked, upload);
    if (!masked.empty())
        views.masked = &masked;
    Painter painter{p, views, upload, {}};
    Survey plot(p, views[0]);
    const auto wings = shape=="ground" ? std::vector<Outline>{} : plot.wings();
    std::vector<Block> blocks;
    std::vector<Cutout> cuts;
    Mesh details;
    Outline detached;
    for (const auto &o : wings) {
        float offset = plot.offset(o);
        for (int q : {1, 3})
            if (wings.size() == 1 && views.present(q)) {
                Survey side({unit, p.depth, p.width}, views[q]);
                const auto adj = side.outline();
                if (adj.span() && float(std::abs(adj.span() - o.span())) < .25f * o.width()) {
                    offset = (adj.centre() - p.centre()) * (q == 1 ? -1 : 1);
                    break;
                }
            }
        auto b = footprint(p, o, offset);
        if (shape=="box" || shape=="cylinder") {
            // A hand-selected simple volume uses the same footprint and
            // projected artwork, with no inferred towers or setbacks.
            b.round=shape=="cylinder";
            b.rise=0;
            if (b.round) {
                const float r=.5f*std::min(b.x1-b.x0,b.z1-b.z0);
                const float x=.5f*(b.x0+b.x1), z=.5f*(b.z0+b.z1);
                b.x0=x-r; b.x1=x+r; b.z0=z-r; b.z1=z+r;
            }
            if (b.height>0 && b.x1>b.x0 && b.z1>b.z0) blocks.push_back(b);
            continue;
        }
        if (wings.size() == 1 && unit >= 8 && b.height < unit * 1.5f && !b.round &&
            views.present(1) && views.present(2) && views.present(3)) {
            auto hull = Hull(p, views).solve(b);
            if (!hull.empty()) {
                blocks = std::move(hull);
                continue;
            }
        }
        if (wings.size() == 1 && !views.present(2) && !b.round && b.height < unit * 1.2f &&
            (o.width() < unit * .75f || b.height < unit * .35f || !trees.empty())) {
            const auto patch = plot.foreground(offset);
            const auto centre = footprint(p, patch, offset);
            const bool hidden = o.width() < unit * .44f && patch.width() > o.width() * 1.35f;
            const bool wider = patch.width() > o.width() * 1.18f && !trees.empty();
            const bool low = b.height < unit * .15f && centre.height > unit * .18f;
            const bool similar = patch.width() >= o.width() * .78f &&
                                 patch.width() <= o.width() * 1.15f &&
                                 centre.height > unit * .17f && !trees.empty();
            if (patch.span() && centre.height > unit * .10f &&
                (hidden || wider || low || similar)) {
                blocks.push_back(centre);
                continue;
            }
        }
        if (wings.size() == 1 && !b.round && b.height > unit * 1.3f && !views.present(2)) {
            blocks = tiers(plot, o);
            if (!blocks.empty())
                continue;
        }
        if (wings.size() == 1 && !b.round && b.height > unit * .35f && b.height < unit * 1.1f &&
            !views.present(2)) {
            details = roundedPair(plot, o, upload);
            if (!details.empty()) {
                detached = o;
                continue;
            }
        }
        if (b.height > 0) {
            blocks.push_back(b);
            if (!spec.enabled("spriteTowers")) continue;
            // A separate narrow tower or chimney can project far above
            // the main eaves. Preserve these features as actual volumes.
            const auto edge = [&](int x) {
                const float u = float(x) + .5f - float(o.left);
                const float d = o.apex - float(o.left), w = o.width() - d;
                if (u < 0 || u >= o.width())
                    return unit + std::abs(float(x) + .5f - p.depth) * .5f;
                return o.top + o.width() * .5f -
                       (o.ridgeX ? Survey::silhouette(u, w, d, o.rise)
                                 : Survey::silhouette(o.width() - u, d, w, o.rise));
            };
            const float threshold = std::clamp(b.height * .6f, unit * .085f, unit * .21f);
            int first = -1;
            for (int x = o.left; x <= o.right && cuts.size() < 12; ++x) {
                if (x < o.right && edge(x) - plot.peaks[x] > threshold) {
                    if (first < 0)
                        first = x;
                    continue;
                }
                if (first < 0)
                    continue;
                const int l = first, span = x - l;
                first = -1;
                if (span < 2 || float(span) >= o.width() * .55f)
                    continue;
                const int middle = (l + x) / 2;
                const float ceiling = edge(middle);
                if (ceiling - plot.peaks[middle] < std::max(threshold, float(span) * .6f))
                    continue;
                auto extra = plot.fit(l, x, true);
                if (!extra.span())
                    continue;
                const int end = plot.stackEnd(l, x, ceiling);
                // Don't turn a fine irregularity at a roof edge into a pole.
                if (float(end) - plot.peaks[middle] < float(span) * 1.1f)
                    continue;
                extra.round = float(span) < unit * .38f;
                const float shift = 2 * (float(end) + b.height - p.ground() - float(span) * .25f);
                auto tower = footprint(p, extra, shift);
                if (tower.height <= b.height + b.rise + threshold * .5f)
                    continue;
                Painter detail{p, views, upload, {}};
                detail.block(tower);
                detail.textures({},resample);
                cuts.push_back({l - 1, x + 1, end});
                details.insert(details.end(), detail.mesh.begin(), detail.mesh.end());
            }
        }
    }
    if (spec.get("spriteRoof")=="flat")
        for (auto &b : blocks) b.rise=0;
    for (const auto &b : blocks)
        painter.block(b, blocks);
    painter.textures(cuts,resample);
    painter.mesh.insert(painter.mesh.end(), details.begin(), details.end());
    if (shape=="ground" || spec.enabled("spriteGround"))
        painter.ground(blocks, plot, detached);
    painter.mesh.insert(painter.mesh.end(), trees.begin(), trees.end());
    if (views.origin)
        for (auto &v : painter.mesh) {
            v.p = Projection::rotate(v.p, 4 - views.origin);
            v.n = Projection::rotate(v.n, 4 - views.origin);
        }
    spec.scale(painter.mesh);
    return std::move(painter.mesh);
}
} // namespace s3d::pak::buildings
