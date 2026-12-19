#pragma once
#include "pak_sprite.h"
#include <cstddef>

namespace s3d::pak::buildings {
using Views = std::array<Sprite, 4>;

struct OrientedViews {
    const Views &source;
    int origin;
    const Sprite *masked = nullptr;
    std::array<bool, 4> valid{};
    bool present(int q) const { return valid[size_t((q + origin) & 3)]; }
    const Sprite &operator[](int q) const {
        return !q && masked ? *masked : source[(q + origin) & 3];
    }
};

// Work in isometric pixels until we submit the vertices. One horizontal
// tile shifts the projection by (±r/2, r/4). Raising the roof by h pixels
// moves the image up by h, independently of the layout or the lot size.
struct Projection {
    float unit, width, depth;
    float centre() const { return (width + depth) * .5f; }
    float ground() const { return unit + centre() * .5f; }
    static Vec3 rotate(Vec3 p, int q) {
        for (int i = 0; i < q; ++i)
            p = {-p.z, p.y, p.x};
        return p;
    }
    Vec3 screen(Vec3 p, int q = 0) const {
        p = rotate(p, q);
        return {centre() + p.x - p.z, ground() + (p.x + p.z) * .5f - p.y, 0};
    }
    Vec3 world(Vec3 p) const { return {p.x / unit, p.y * .9f / unit, p.z / unit}; }
};

struct Outline {
    int left = 0, right = 0;
    float apex = 0, top = 0;
    float rise = 0;
    bool ridgeX = false, round = false;
    int span() const { return right - left; }
    float width() const { return float(span()); }
    float centre() const { return float(left + right) * .5f; }
};

inline float quantile(std::vector<float> &values, float q) {
    auto pos = values.begin() + std::ptrdiff_t(float(values.size() - 1) * q);
    std::nth_element(values.begin(), pos, values.end());
    return *pos;
}

// Pixel coordinates and neighbours are signed throughout the image scan.
template <typename T> class Columns {
    std::vector<T> values;

  public:
    explicit Columns(int n = 0, T initial = {}) : values(size_t(n), initial) {}
    void resize(int n) { values.resize(size_t(n)); }
    int size() const { return int(values.size()); }
    auto begin() const { return values.begin(); }
    T &operator[](int x) { return values[size_t(x)]; }
    const T &operator[](int x) const { return values[size_t(x)]; }
};

struct Survey {
    Projection proj;
    const Sprite &image;
    Columns<float> sky, run, peaks;
    std::array<unsigned, 512> ground{};
    static unsigned key(uint32_t c) {
        return ((c >> 15) & 448) | ((c >> 10) & 56) | ((c >> 5) & 7);
    }

    Survey(Projection p, const Sprite &s)
        : proj(p), image(s), sky(int(p.width + p.depth), p.ground() * 2) {
        const int n = sky.size();
        run.resize(n);
        for (int x = 0; x < n; ++x) {
            int first = 0;
            for (int y = 0; y <= s.h; ++y)
                if ((s.at(x - s.x, y) >> 24) < 96) {
                    if (float(y - first) > run[x] * (run[x] > .25f * proj.unit ? 1.22f : 1.f)) {
                        sky[x] = float(first + s.y);
                        run[x] = float(y - first);
                    }
                    first = y + 1;
                }
        }
        // Learn the lawn and paving colours from the two outermost
        // courses, so painted grass doesn't climb up a cottage wall.
        for (int x = 0; x < sky.size(); ++x) {
            const int v =
                int(proj.unit + proj.centre() - .5f * std::abs(float(x) + .5f - proj.width));
            for (int j = 0; j < 3; ++j) {
                auto c = pixel(x, v - j);
                if ((c >> 24) >= 96)
                    ++ground[key(c)];
            }
        }
        // Narrow spikes in the outline (stacks, spires, rooftop signs)
        // are measured separately, so a chimney doesn't truncate a roof.
        peaks = sky;
        const float jump = proj.unit * .2f;
        for (int x = 1; x + 1 < n; ++x)
            if (sky[x - 1] - sky[x] > jump) {
                int j = x + 1;
                while (j < n && float(j - x) < proj.unit * .55f && sky[j] - sky[j - 1] < jump)
                    ++j;
                if (j >= n || sky[j] - sky[j - 1] < jump ||
                    std::min(sky[x - 1], sky[j]) - sky[x] < std::max(jump, float(j - x)) ||
                    run[x - 1] == 0 || run[j] == 0)
                    continue;
                for (int i = x; i < j; ++i)
                    sky[i] =
                        sky[x - 1] + (sky[j] - sky[x - 1]) * float(i - x + 1) / float(j - x + 1);
                x = j - 1;
            }
    }

    // The back edge of an empty lot is a V. Its difference from the
    // silhouette removes the painted lawn and isolates the wall span.
    // Find the largest contiguous raised band above the lawn.
    Outline outline() const {
        const int n = sky.size();
        Columns<float> elevation(n + 1);
        std::vector<int> stack;
        Outline out;
        float best = 0;
        for (int x = 0; x <= n; ++x) {
            if (x < n && run[x] > proj.unit * .09f)
                elevation[x] =
                    std::max(0.f, proj.unit + std::abs(float(x) + .5f - proj.depth) * .5f - sky[x] -
                                      std::max(1.f, proj.unit * .04f));
            while (!stack.empty() && elevation[stack.back()] > elevation[x]) {
                const float h = elevation[stack.back()];
                stack.pop_back();
                const int left = stack.empty() ? 0 : stack.back() + 1;
                const float score = h * float(x - left) * std::sqrt(float(x - left));
                if (score > best) {
                    best = score;
                    out.left = left;
                    out.right = x;
                }
            }
            stack.push_back(x);
        }
        if (out.span() < 2)
            return {};
        // An off-centre house can cross the projected rear edge of the
        // lot. Continue down an uninterrupted roof slope to the far eave.
        const auto joins = [&](int x, int last) {
            const float dy = sky[x] - sky[last];
            return run[x] > proj.unit * .17f && dy < std::max(3.f, proj.unit * .12f) &&
                   (elevation[x] > 0 ||
                    (std::abs(dy) <= 1.5f &&
                     sky[x] < proj.unit * 1.125f + std::abs(float(x) + .5f - proj.depth) * .5f));
        };
        while (out.left && joins(out.left - 1, out.left))
            --out.left;
        while (out.right < n && joins(out.right, out.right - 1))
            ++out.right;
        return fit(out.left, out.right);
    }

    // Multi-tile industrial lots frequently contain multiple buildings.
    // A gap or a sharp step between broad elevated sections separates
    // them. Small spikes were already removed for the independent stacks.
    std::vector<Outline> wings() const {
        const auto main = outline();
        if (!main.span())
            return {};
        if (proj.centre() <= proj.unit)
            return {main};
        std::vector<Outline> spans;
        const int n = sky.size();
        int first = -1, covered = 0;
        for (int i = 0; i <= n && spans.size() < 12; ++i) {
            const bool high = i < n && run[i] > proj.unit * .13f &&
                              proj.unit + std::abs(float(i) + .5f - proj.depth) * .5f - sky[i] >
                                  std::max(2.f, proj.unit * .06f);
            if (first >= 0 &&
                (!high || std::abs(sky[i] - sky[i - 1]) >= std::max(5.f, proj.unit * .2f))) {
                if (float(i - first) >= std::max(6.f, proj.unit * .44f)) {
                    const auto o = fit(first, i);
                    const float h = proj.ground() - o.width() * .25f - o.top;
                    if (o.span() && h > .15f * proj.unit) {
                        spans.push_back(o);
                        covered += o.span();
                    }
                }
                first = -1;
            }
            if (high && first < 0)
                first = i;
        }
        if (spans.size() < 2 || float(covered) < main.width() * .68f)
            return {main};
        if (spans.front().left == main.left && spans.back().right == main.right &&
            covered == main.span() &&
            proj.ground() - main.width() * .25f - main.top > proj.unit * .4f)
            return {main};
        return spans;
    }

    // Height of the far eave or ridge above the front eave at a given
    // image column. Transform to a ridge parallel to X by reflecting the
    // screen coordinate when necessary. This includes a flat roof at 0.
    static float silhouette(float u, float w, float d, float rise) {
        float v = std::min(d, u);
        if (rise > d * .5f)
            v = std::clamp(d * .5f, std::max(0.f, u - w), v);
        return (w - u) * .5f + v + rise * (1 - std::abs(2 * v / d - 1));
    }

    uint32_t pixel(int x, int y) const { return image.at(x - image.x, y - image.y); }
    static float contrast(uint32_t a, uint32_t b) {
        if ((a >> 24) < 96 || (b >> 24) < 96)
            return 0;
        const auto diff = [&](int i) {
            return std::abs(int((a >> i) & 255) - int((b >> i) & 255));
        };
        return std::min(1.f, float(diff(16) + diff(8) + diff(0)) / 240.f);
    }

    // Fit the two back roof edges, or a ridge along either axis. A
    // truncated loss keeps small rooftop signs from lifting the building.
    Outline fit(int left, int right, bool tower = false) const {
        const auto &profile = tower ? peaks : sky;
        const int span = right - left, minSide = std::max(1, span / 4);
        const int start = std::max(1, span - int(proj.depth)),
                  end = std::min(int(proj.width), span - 1);
        const int stride = std::max(1, span / 48);
        std::vector<float> samples;
        Outline out;
        float best = 1e9f;
        const int first = std::max(start, std::min(minSide, end));
        const int last = std::min(end, span - std::min(minSide, span - start));
        for (int w = first; w <= last; w += std::max(1, (last - first) / 24)) {
            const int d = span - w;
            const int corner = left + w;
            const float front = proj.ground() + float(span) * .25f;
            float edge = 0;
            const int y0 = int(std::min(profile[corner] + float(span) * .4f, front - 3));
            const int y1 = int(std::min(front, float(y0) + proj.unit * 2));
            for (int y = y0; y < y1; ++y)
                edge += contrast(pixel(corner - 1, y), pixel(corner, y));
            edge /= float(std::max(1, y1 - y0));
            for (int axis = -4; axis <= 4; ++axis) {
                const float rise = float(std::abs(axis)) * .23f * float(axis < 0 ? w : d);
                if (rise > proj.unit * .6f || (tower && axis))
                    continue;
                samples.clear();
                for (int j = 0; j < span; j += stride) {
                    const float u = float(j) + .5f;
                    samples.push_back(profile[left + j] +
                                      (axis < 0
                                           ? silhouette(float(span) - u, float(d), float(w), rise)
                                           : silhouette(u, float(w), float(d), rise)));
                }
                const float eave = quantile(samples, .62f);
                if (rise > 0 && (eave > front - std::max(proj.unit * .16f, rise * .48f) ||
                                 front - eave > proj.unit * 1.15f))
                    continue;
                float residual = 0;
                for (auto v : samples)
                    residual +=
                        std::min(proj.unit * .22f, std::abs(v - eave) * (v > eave ? 1.3f : 1));
                const float score =
                    residual / float(samples.size()) +
                    proj.unit * ((rise > 0 ? .010f : 0.f) +
                                 float(std::abs(w - d)) * .043f / float(span) - edge * .042f);
                if (score < best) {
                    best = score;
                    out = {left, right, float(left + d), eave - float(span) * .5f, rise, axis > 0};
                }
            }
        }
        // Some tanks and towers have a circular plan. Their projected
        // rim is an ellipse, with radius in Y half its radius in X.
        if (!tower && span >= 10 && float(span) <= 1.414214f * std::min(proj.width, proj.depth)) {
            samples.clear();
            for (int j = 0; j < span; ++j) {
                const float x = (float(j) + .5f) * 2 / float(span) - 1;
                samples.push_back(profile[left + j] + float(span) * .25f * std::sqrt(1 - x * x));
            }
            const float centre = quantile(samples, .5f);
            float residual = 0;
            for (auto v : samples)
                residual += std::abs(v - centre);
            residual /= float(samples.size());
            if (residual < proj.unit * .02f && residual < best)
                out = {left,  right, float(left + right) * .5f, centre - float(span) * .25f, 0,
                       false, true};
        }
        return out;
    }

    // Scan below a protruding peak until the narrow vertical stroke
    // meets the roof. Its foot constrains its position on the diagonal.
    int stackEnd(int l, int r, float ceiling) const {
        const int middle = (l + r) / 2;
        const int top = int(peaks[middle]);
        const int anchor = std::min(int(ceiling) - 1, top + std::max(3, r - l));
        int end = anchor + 1;
        for (; float(end) < proj.ground() + proj.centre() * .5f; ++end) {
            float sum = 0;
            for (int x = l; x < r; ++x) {
                const auto c = pixel(x, end);
                sum += (c >> 24) < 96 ? 1 : contrast(c, pixel(x, anchor));
            }
            if (sum > .38f * float(r - l))
                break;
        }
        return end;
    }

    // A house at the front of a large garden may be wholly inside the
    // ground diamond. Ignore paving and greenery and fit the strongest
    // run of remaining paint, with its bottom edge supplying the depth.
    Outline foreground(float &offset) const {
        Survey patch = *this;
        const bool garden = proj.centre() > proj.unit;
        const int n = sky.size();
        int l = -1;
        Outline out;
        float best = 0;
        for (int x = 0; x <= n; ++x) {
            if (x < n) {
                int begin = image.y, end = begin;
                patch.run[x] = 0;
                for (int y = image.y; y < image.y + image.h; ++y) {
                    const auto c = pixel(x, y);
                    const auto r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
                    if ((c >> 24) < 96 || (g > r && g > b) ||
                        float(ground[key(c)]) > proj.unit * (garden ? .12f : .2f))
                        continue;
                    if (y - end > std::max(2, int(proj.unit * .085f)))
                        begin = y;
                    end = y + 1;
                    if (float(end - begin) > patch.run[x]) {
                        patch.run[x] = float(end - begin);
                        patch.sky[x] = float(begin);
                    }
                }
                if (patch.run[x] > (garden ? .26f : .15f) * proj.unit) {
                    if (l < 0)
                        l = x;
                    continue;
                }
            }
            if (l < 0)
                continue;
            if (float(x - l) > std::max(3.f, proj.unit * .52f)) {
                const auto o = patch.fit(l, x);
                const float corner = float(l + x) - o.apex;
                std::vector<float> bottom;
                for (int i = l; i < x; ++i)
                    bottom.push_back(patch.sky[i] + patch.run[i] +
                                     std::abs(float(i) + .5f - corner) * .5f);
                const float front = quantile(bottom, .6f);
                const float h = front - o.top - o.width() * .5f;
                if (h > proj.unit * .105f && h * o.width() > best) {
                    offset = 2 * (front - proj.ground() - o.width() * .25f);
                    out = o;
                    best = h * o.width();
                }
            }
            l = -1;
        }
        return out;
    }

    // On a single drawing, the two lower wall edges often delimit a
    // garden or pavement. Search for their common downward V on the lot.
    float offset(const Outline &o) const {
        if (!o.span())
            return 0;
        const float corner = float(o.left + o.right) - o.apex;
        const float u = corner - proj.centre();
        const float lo = proj.ground() + std::max(corner - float(o.left) - (proj.width + u) * .5f,
                                                  float(o.right) - corner - (proj.depth - u) * .5f);
        const float hi = proj.ground() + std::min(proj.width - u, proj.depth + u) * .5f;
        const float estimate = proj.ground() + o.width() * .25f;
        auto lawn = [&](uint32_t c) {
            return (c >> 24) < 96 ? .6f : std::min(1.f, float(ground[key(c)]) / (proj.unit * .4f));
        };
        float score = -1, result = 0;
        for (int y = int(std::ceil(lo)); float(y) <= hi; y += std::max(1, int(proj.unit / 48))) {
            float value = 0;
            for (int x = o.left; x < o.right; ++x) {
                const int v = int(std::round(float(y) - .5f * std::abs(float(x) + .5f - corner)));
                const auto a = pixel(x, v - 1), b = pixel(x, v);
                value += (a >> 24) >= 96 && !(b >> 24) && hi - float(y) > 1 ? .68f : contrast(a, b);
                if (hi - float(y) >= 2)
                    for (int j = 0; j < 4; ++j)
                        value += .43f * (lawn(pixel(x, v + j)) - lawn(pixel(x, v - 1 - j)));
            }
            value = value / o.width() - 1.05f * std::abs(float(y) - estimate) / proj.unit;
            if (value > score) {
                score = value;
                result = 2 * (float(y) - estimate);
            }
        }
        return result;
    }
};

struct Block {
    float x0, x1, z0, z1, height, rise = 0;
    bool ridgeX = false, round = false;
    float bottom = 0;
};

// The skyline gives both wall widths, but doesn't fix the building's
// distance down the viewing diagonal. An adjacent view measures exactly
// that axis. With one image use the centred position that fits the lot.
inline Block footprint(const Projection &p, const Outline &o, float offset) {
    const float w = std::min(p.width, o.round ? o.width() * .70710678f : float(o.right) - o.apex);
    const float d = std::min(p.depth, o.round ? o.width() * .70710678f : o.apex - float(o.left));
    const float u = o.centre() - p.centre();
    const float dx = (p.width - w) * .5f, dz = (p.depth - d) * .5f;
    const float lo = std::max(-dx * 2 - u, -dz * 2 + u);
    const float hi = std::min(dx * 2 - u, dz * 2 + u);
    if (lo <= hi)
        offset = std::clamp(offset, lo, hi);
    const float cx = std::clamp((offset + u) * .5f, -dx, dx);
    const float cz = std::clamp((offset - u) * .5f, -dz, dz);
    return {cx - w * .5f,
            cx + w * .5f,
            cz - d * .5f,
            cz + d * .5f,
            p.ground() + (cx + cz) * .5f - o.width() * .25f - o.top,
            o.rise,
            o.ridgeX,
            o.round};
}

// Tiered high-rises leave wide, abrupt steps on one or both edges.
// The gaps in the skyline's height distribution locate each setback.
inline std::vector<Block> tiers(const Survey &plot, const Outline &o) {
    const auto &p = plot.proj;
    int l = o.left, r = o.right;
    auto high = [&](int x) {
        return plot.run[x] > p.unit * .6f &&
               plot.sky[x] < p.unit * .45f + std::abs(float(x) + .5f - p.depth) * .5f;
    };
    while (l > 0 && high(l - 1))
        --l;
    while (r < plot.sky.size() && high(r))
        ++r;
    std::vector<Block> result;
    for (int k = 0; k < 3; ++k) {
        std::vector<float> levels(plot.sky.begin() + l, plot.sky.begin() + r);
        std::sort(levels.begin(), levels.end());
        int j = int(levels.size()) - 1;
        while (j >= 2 && levels[size_t(j)] - levels[size_t(j - 1)] < p.unit * .32f)
            --j;
        int a = l, b = r;
        if (j >= 2) {
            while (a < b && plot.sky[a] >= levels[size_t(j)])
                ++a;
            while (b > a && plot.sky[b - 1] >= levels[size_t(j)])
                --b;
        }
        const int span = r - l;
        if (span > int(p.width) + int(p.depth))
            return {};
        const bool step = j >= 2 && b - a == j && span - j >= 3 &&
                          float(j) > std::max(float(span) * .38f, p.unit * .28f);
        if (!step && result.empty())
            return {};
        const float top = step ? levels[size_t((j + span) / 2)] - float(span) * .25f
                               : levels[size_t(span / 2)] - float(span) * .125f;
        const int w = std::clamp(span / 2, std::max(1, span - int(p.depth)),
                                 std::min(int(p.width), span - 1));
        Outline outline{l, r, float(r - w), top};
        const float shift =
            result.empty()
                ? plot.offset(outline)
                : (result.back().x0 + result.back().x1 + result.back().z0 + result.back().z1) * .5f;
        auto block = footprint(p, outline, shift);
        if (!result.empty())
            block.bottom = result.back().height;
        if (block.height < block.bottom + p.unit * .16f)
            return {};
        result.push_back(block);
        if (!step)
            break;
        l = a;
        r = b;
    }
    return result;
}

// Four independent silhouettes bound the maximum roof height at a
// point on the lot. Search that coarse visual hull for the rectangles
// that explain the most new silhouette area, e.g. an office tower and
// podium, two houses behind one another or wings around a courtyard.
struct Hull {
    static constexpr int N = 16;
    const Projection &p;
    Survey survey[4];
    Columns<float> current[4];
    std::array<std::array<float, N>, N> ceiling;
    const float dx, dz;
    const int span;

    Hull(const Projection &proj, OrientedViews views)
        : p(proj), survey{Survey(p, views[0]), Survey({p.unit, p.depth, p.width}, views[1]),
                          Survey(p, views[2]), Survey({p.unit, p.depth, p.width}, views[3])},
          dx(p.width / N), dz(p.depth / N), span(int(p.width + p.depth)) {
        for (int q = 0; q < 4; ++q) {
            current[q].resize(span);
            for (int i = 0; i < span; ++i)
                current[q][i] = p.unit + std::abs(float(i) + .5f - survey[q].proj.depth) * .5f;
        }
        for (int z = 0; z < N; ++z)
            for (int x = 0; x < N; ++x) {
                const Vec3 v{dx * (float(x) + .5f - N / 2), 0, dz * (float(z) + .5f - N / 2)};
                float h = 1e5f;
                for (int q = 0; q < 4; ++q) {
                    auto uv = p.screen(v, q);
                    const auto &sky = survey[q].sky;
                    int u = std::clamp(int(uv.x), 1, span - 2);
                    h = std::min(h, uv.y - std::min({sky[u - 1], sky[u], sky[u + 1]}));
                }
                ceiling[size_t(z)][size_t(x)] = h - std::min(dx, dz) * .6f;
            }
    }

    // Compare in every source image. A rectangle earns area up to the
    // silhouette and is penalized for projecting into empty sky.
    float gain(Block b, bool apply = false) {
        const auto w = b.x1 - b.x0, d = b.z1 - b.z0;
        const auto r = .5f * (w + d);
        const auto c = Vec3{(b.x0 + b.x1) * .5f, b.height, (b.z0 + b.z1) * .5f};
        float total = 0;
        const int step = apply ? 1 : std::max(1, span / 48);
        for (int q = 0; q < 4; ++q) {
            auto uv = p.screen(c, q);
            float apex = uv.x + ((q & 1) ? w - d : d - w) * .5f;
            int l = std::max(0, int(std::round(uv.x - r))),
                rr = std::min(span, int(std::round(uv.x + r)));
            auto &front = current[q];
            const auto &sky = survey[q].sky;
            for (int i = l; i < rr; i += step) {
                auto eave = uv.y - r * .5f + std::abs(float(i) + .5f - apex) * .5f;
                if (eave >= front[i])
                    continue;
                float above = std::max(0.f, sky[i] - eave - 1.f);
                total += front[i] - eave - 3 * std::min(above, front[i] - eave);
                if (apply)
                    front[i] = eave;
            }
        }
        return total * float(step);
    }

    std::vector<Block> solve(const Block &original) {
        // Maximal rectangles of the minimum-height histogram between
        // each pair of rows. O(N^3) independently of pak resolution.
        std::vector<Block> candidates;
        for (int z = 0; z < N; ++z) {
            auto band = ceiling[size_t(z)];
            for (int r = z + 1; r <= N; ++r) {
                int stack[N + 1], count = 0;
                for (int x = 0; x <= N; ++x) {
                    const float cur =
                        x < N ? band[size_t(x)] =
                                    std::min(band[size_t(x)], ceiling[size_t(r - 1)][size_t(x)])
                              : -1e7f;
                    while (count && cur < band[size_t(stack[count - 1])]) {
                        const auto h = band[size_t(stack[--count])];
                        const auto l = count ? stack[count - 1] + 1 : 0;
                        if (h < p.unit * .2f || x - l < 2 || r - z < 2 ||
                            std::max(x - l, r - z) > 4 * std::min(x - l, r - z))
                            continue;
                        candidates.push_back({dx * float(l - N / 2), dx * float(x - N / 2),
                                              dz * float(z - N / 2), dz * float(r - N / 2), h});
                    }
                    stack[count++] = x;
                }
            }
        }
        std::vector<Block> ans;
        const float previous = gain(original);
        float first = 0;
        for (int k = 0; k < 3; ++k) {
            float best = 0;
            Block selected{};
            for (const auto &b : candidates) {
                bool conflict = false;
                for (const auto &a : ans) {
                    const float sx = std::min(a.x1, b.x1) - std::max(a.x0, b.x0);
                    const float sz = std::min(a.z1, b.z1) - std::max(a.z0, b.z0);
                    if (sx <= 0 || sz <= 0)
                        continue;
                    if (std::abs(a.height - b.height) < p.unit * .1f ||
                        (b.height < a.height && sx * sz > .6f * (b.x1 - b.x0) * (b.z1 - b.z0)))
                        conflict = true;
                }
                if (conflict)
                    continue;
                float score = gain(b);
                if (score > best) {
                    selected = b;
                    best = score;
                }
            }
            if (best < std::max(p.unit * p.unit * .15f, first * .095f))
                break;
            if (!k)
                first = best;
            // Coincident walls of two intersecting wings would flicker.
            for (const auto &a : ans) {
                if (selected.x0 == a.x0)
                    selected.x0 += .05f;
                if (selected.x1 == a.x1)
                    selected.x1 -= .05f;
                if (selected.z0 == a.z0)
                    selected.z0 += .05f;
                if (selected.z1 == a.z1)
                    selected.z1 -= .05f;
            }
            ans.push_back(selected);
            gain(selected, true);
        }
        if (ans.size() < 2 && previous > .78f * first)
            return {};
        return ans;
    }
};

} // namespace s3d::pak::buildings
