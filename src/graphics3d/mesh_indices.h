#pragma once
#include "mesh.h"
#include <cstdint>
#include <cstring>
#include <memory>
#include <string_view>
#include <type_traits>
#include <unordered_map>

namespace s3d {
// Different consists often have distinct cab details but identical distant
// meshes. An instance batch uses the mesh address, so share the immutable
// vertex array, independently of the file name, livery and placement flags.
class MeshPool {
    // A key borrows its bytes from the value in the same entry. Equality
    // covers the complete vertex stream, including UVs and door metadata.
    std::unordered_map<std::string_view, std::shared_ptr<const Mesh>> meshes;

public:
    std::shared_ptr<const Mesh> keep(Mesh source) {
        static_assert(std::is_trivially_copyable_v<Vertex> && sizeof(Vertex) == 15 * sizeof(float));
        auto mesh = std::make_shared<const Mesh>(std::move(source));
        if (mesh->empty()) return mesh;
        const std::string_view key(reinterpret_cast<const char *>(mesh->data()),
                                   mesh->size() * sizeof(Vertex));
        return meshes.try_emplace(key, mesh).first->second;
    }
    size_t size() const { return meshes.size(); }
};

// Temporary scratch space for one upload pass. The source mesh remains the
// authority for placement bounds, previews, and the non-instanced renderer.
struct MeshIndices {
    Mesh vertices;
    std::vector<std::uint16_t> shortIndices;
    std::vector<std::uint32_t> longIndices;

    size_t indexBytes() const {
        return shortIndices.size() * sizeof(std::uint16_t) +
               longIndices.size() * sizeof(std::uint32_t);
    }
    const void *indexData() const {
        if (!shortIndices.empty())
            return shortIndices.data();
        return longIndices.data();
    }

    // Assign indices in order of first appearance, preserving every triangle,
    // winding, and provoking vertex. No tolerances for normals, livery, or UVs.
    bool build(const Mesh &source) {
        vertices.clear();
        shortIndices.clear();
        longIndices.clear();
        const size_t count = source.size();
        if (count < 6 || count > std::numeric_limits<std::uint32_t>::max() || count % 3)
            return false;

        // Exact upper bound is known. Keep the table below 2/3 load and
        // use contiguous storage rather than allocating a node per vertex.
        size_t capacity = 8;
        while (capacity < count + count / 2)
            capacity *= 2;
        table.assign(capacity, 0);
        vertices.reserve(count);
        longIndices.reserve(count);
        const size_t mask = capacity - 1;
        for (const Vertex &v : source) {
            size_t slot = hashVertex(v) & mask;
            while (table[slot] && std::memcmp(&vertices[table[slot] - 1], &v, sizeof(v)) != 0)
                slot = (slot + 1) & mask;
            if (!table[slot]) {
                vertices.push_back(v);
                table[slot] = std::uint32_t(vertices.size()); // 0 is the empty slot
            }
            longIndices.push_back(table[slot] - 1);
        }
        const bool small = vertices.size() <= 65536;
        const size_t saved = (count - vertices.size()) * sizeof(Vertex);
        if (saved <= count * (small ? sizeof(std::uint16_t) : sizeof(std::uint32_t)))
            return false;
        if (small) {
            shortIndices.assign(longIndices.begin(), longIndices.end());
            longIndices.clear();
        }
        return true;
    }

private:
    std::vector<std::uint32_t> table;

    static std::uint64_t hashVertex(const Vertex &v) {
        static_assert(std::is_trivially_copyable_v<Vertex> && sizeof(Vertex) == 15 * sizeof(float),
                      "Vertex must contain exactly five packed vec3s");
        // Fold all 60 bytes, including color, material, and object-local
        // texture coordinates. memcpy permits unaligned loads from a vec3.
        std::uint32_t word[15];
        std::memcpy(word, &v, sizeof(v));
        std::uint64_t a = 0, b = 0;
        for (int i = 0; i < 14; i += 2) {
            a = (a ^ word[i]) * 0x9e3779b185ebca87ULL;
            b = (b ^ word[i + 1]) * 0xc2b2ae3d27d4eb4fULL;
        }
        const std::uint64_t mixed = (a ^ word[14]) * 0x9e3779b185ebca87ULL + b;
        return mixed ^ (mixed >> 32);
    }
};
} // namespace s3d
