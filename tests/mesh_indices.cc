// clang++ -std=c++17 -O3 tests/mesh_indices.cc -o /tmp/mesh-indices
// /tmp/mesh-indices [file.obj | directory] ...
#include "../src/graphics3d/mesh_indices.h"
#include <cassert>
#include <chrono>
#include <cstdio>

using namespace s3d;

static void verify(const Mesh &source, const MeshIndices &indexed) {
    const bool small = indexed.vertices.size() <= 65536;
    assert(indexed.indexData() != nullptr);
    assert(indexed.shortIndices.size() == (small ? source.size() : 0));
    assert(indexed.longIndices.size() == (small ? 0 : source.size()));
    assert(indexed.indexBytes() == source.size() * (small ? 2 : 4));
    assert(indexed.indexBytes() < (source.size() - indexed.vertices.size()) * sizeof(Vertex));
    for (size_t i = 0; i < source.size(); ++i) {
        const auto j = small ? indexed.shortIndices[i] : indexed.longIndices[i];
        assert(j < indexed.vertices.size());
        assert(std::memcmp(&source[i], &indexed.vertices[j], sizeof(Vertex)) == 0);
    }
}

static void cases() {
    MeshIndices index;
    assert(!index.build({}));
    Mesh triangleList;
    triangle(triangleList, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, color(0x455667));
    assert(!index.build(triangleList));
    triangle(triangleList, {0, 0, 1}, {1, 0, 1}, {0, 1, 1}, color(0x455667));
    assert(!index.build(triangleList));

    // One changed attribute must not merge a seam, paint slot or lamp.
    const Vertex a = triangleList.front();
    Mesh seams{a, a};
    for (auto member : {&Vertex::p, &Vertex::n, &Vertex::c, &Vertex::mat, &Vertex::tex}) {
        for (auto field : {&Vec3::x, &Vec3::y, &Vec3::z}) {
            Vertex b = a;
            (b.*member).*field += .00001f;
            seams.push_back(b);
        }
    }
    Vertex negativeZero = a;
    negativeZero.p.x = -0.f;
    seams.push_back(negativeZero);
    assert(index.build(seams));
    assert(index.vertices.size() == seams.size() - 1);
    verify(seams, index);
    std::shared_ptr<const Mesh> kept;
    {
        MeshPool pool;
        kept = pool.keep(triangleList);
        assert(kept == pool.keep(triangleList));
        for (auto v : seams) {
            Mesh variant = triangleList;
            variant[0] = v;
            auto copy = pool.keep(std::move(variant));
            assert((kept == copy) == (std::memcmp(&v, &a, sizeof(v)) == 0));
        }
        assert(pool.size() == seams.size() - 1);
    }
    assert(kept->size() == triangleList.size()); // survives temporary loading cache
    Mesh poor(300);
    for (size_t i = 1; i < poor.size(); ++i) poor[i].tex.x = float(i);
    poor.back() = poor.front();
    assert(!index.build(poor)); // index buffer would increase total bytes

    for (size_t distinct : {65535, 65536, 65537, 200, 4}) {
        Mesh repeated(distinct * 3);
        for (size_t i = 0; i < repeated.size(); ++i)
            repeated[i].tex.x = float(i % distinct);
        assert(index.build(repeated) && index.vertices.size() == distinct);
        verify(repeated, index);
    }
}

struct Totals {
    size_t meshes = 0, compressed = 0, source = 0, vertices = 0, bytes = 0;
    double milliseconds = 0;
    MeshIndices scratch;
    void add(const std::filesystem::path &file) {
        if (file.extension() != ".obj") return;
        const auto mesh = loadObj(file.string());
        const auto start = std::chrono::steady_clock::now();
        const bool ok = scratch.build(mesh);
        milliseconds += std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
        if (ok) verify(mesh, scratch);
        meshes++;
        compressed += ok;
        source += mesh.size();
        vertices += ok ? scratch.vertices.size() : mesh.size();
        bytes += ok ? scratch.indexBytes() : 0;
    }
    void print(const char *path) const {
        assert(meshes > 0);
        const size_t before = source * sizeof(Vertex), after = vertices * sizeof(Vertex) + bytes;
        std::printf("%s: %zu/%zu indexed, %zu -> %zu vertices (-%.2f%%), "
                    "%zu -> %zu bytes (-%.2f%%), %.2f ms indexing\n", path, compressed,
                    meshes, source, vertices, 100. * (source - vertices) / source,
                    before, after, 100. * (before - after) / before, milliseconds);
    }
};
int main(int argc,char **argv) {
    cases();
    std::puts("Vertex attributes, fallback, stable order, and 16/32-bit boundary passed.");
    for (int i = 1; i < argc; ++i) {
        Totals totals;
        if (std::filesystem::is_directory(argv[i])) {
            for (const auto &entry : std::filesystem::recursive_directory_iterator(argv[i]))
                if (entry.is_regular_file()) totals.add(entry.path());
        } else totals.add(argv[i]);
        totals.print(argv[i]);
    }
}
