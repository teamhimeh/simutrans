// Included inside sim3d's renderer. A mesh address is stable for the lifetime
// of a pak3d load. Aliases share its GPU buffer but retain their own transforms.
struct InstanceModel {
    const Mesh *mesh = nullptr;
    MeshRange local{0, {}, {}};
    GLuint buffer = 0;
    GLuint elements = 0, arrays[2] = {};
    GLenum indexType = 0;
    size_t uniqueVertices = 0;
    std::vector<InstancePose> visible;
};
struct Placement {
    InstanceModel *model;
    InstancePose pose;
    MeshRange bounds;
    void tilt(Vec3 pivot, Vec3 forward, float slope) {
        pose.tilt(pivot, forward, slope);
        bounds = pose.bounds(model->local);
    }
};
using InstanceList = std::vector<Placement>;
InstanceList blockModels, movingModels;
size_t movingVertices = 0, instanceCount = 0, meadowTiles = 0;
size_t instanceCalls = 0, modelBytes = 0;
void bindMesh(GLuint buffer, GLuint p, GLuint vertexArray = vao);

struct PassStats { size_t vertices=0, moving=0, count=0; } mainPass, shadowPass;
ShadowClip casterClip;
struct InstanceRenderer {
    std::unordered_map<const Mesh *, InstanceModel> shapes;
    InstanceModel grass[3];
    GLuint emptyVao = 0;

    void clear() {
        for (auto &entry : shapes) {
            const auto &batch = entry.second;
            glDeleteVertexArrays(2, batch.arrays);
            const GLuint buffers[] = {batch.buffer, batch.elements};
            glDeleteBuffers(2, buffers);
        }
        shapes.clear();
        for (auto &batch : grass)
            batch.visible.clear();
        modelBytes = 0;
    }
    void place(InstanceList &list, const Mesh &mesh, InstancePose pose) {
        auto &batch = shapes[&mesh];
        if (!batch.mesh) {
            batch.mesh = &mesh;
            batch.local = MeshRange(mesh, 0);
        }
        list.push_back({&batch, pose, pose.bounds(batch.local)});
    }
    void meadow(const Vec3 (&corners)[4], unsigned seed, bool track) {
        const Vec3 center = (corners[0] + corners[2]) * .5f;
        const float d2 = dot(camera.eye - center, camera.eye - center);
        if (d2 > 12.f)
            return;
        const int level = d2 < 2.7f ? 0 : d2 < 6.f ? 1 : 2;
        const int groups[] = {620, 210, 75};
        auto &batch = grass[level];
        batch.local.count = groups[level] * 15;
        // meadowVertex uses the first nine floats instead of an affine pose.
        InstancePose tile({}, {1, 1, 1}, 0);
        tile.x = {corners[0].x, corners[0].z, float(seed & 65535u)};
        tile.sx = float(seed >> 16);
        tile.y = {corners[0].y, corners[1].y, corners[2].y};
        tile.sy = corners[3].y;
        tile.z.x = track ? 1.f : 0.f;
        Vec3 lo = corners[0], hi = corners[2];
        for (auto p : corners) {
            lo.y = std::min(lo.y, p.y);
            hi.y = std::max(hi.y, p.y);
        }
        const Vec3 margin{.016f, .020f, .016f};
        blockModels.push_back({&batch, tile, {batch.local.count, lo - margin, hi + margin}});
    }

    void collect(const InstanceList &list, const Mat4 &vp, bool shadow) {
        auto &stats = shadow ? shadowPass : mainPass;
        for (const auto &item : list) {
            if ((shadow && item.pose.hidden > 0) || !item.bounds.visible(vp) ||
                (shadow && !casterClip.visible(item.bounds))) continue;
            item.model->visible.push_back(item.pose);
            stats.vertices += item.model->local.count;
            if (&list == &movingModels) {
                stats.moving += item.model->local.count;
                ++stats.count;
            }
        }
    }
    void flush(GLuint program,const InstanceList *ordered=nullptr) {
        const GLint mode = glGetUniformLocation(program, "drawKind");
        const GLint data = glGetUniformLocation(program, "poses[0]");
        // Reuse scratch storage across first-time uploads within this pass.
        // No hashing, copying, or scratch allocation for resident meshes.
        MeshIndices scratch;
        auto draw = [&](InstanceModel &batch) {
            if (batch.visible.empty())
                return;
            if (batch.mesh) {
                const bool upload = !batch.buffer;
                if (upload) {
                    const bool indexed = scratch.build(*batch.mesh);
                    const auto &vertices = indexed ? scratch.vertices : *batch.mesh;
                    batch.uniqueVertices = vertices.size();
                    glGenBuffers(1, &batch.buffer);
                    glBindBuffer(GL_ARRAY_BUFFER, batch.buffer);
                    const size_t bytes = vertices.size() * sizeof(Vertex);
                    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(bytes), vertices.data(), GL_STATIC_DRAW);
                    modelBytes += bytes;
                    if (indexed) {
                        glGenBuffers(1, &batch.elements);
                        batch.indexType = scratch.shortIndices.empty() ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT;
                    }
                }
                if (batch.elements) {
                    // Each linked shader may omit different input attributes.
                    // The index binding is VAO state. Keep it off the shared
                    // scene VAO and reuse the same buffers across both passes.
                    auto &array = batch.arrays[program == shadowProgram];
                    if (!array) {
                        glGenVertexArrays(1, &array);
                        bindMesh(batch.buffer, program, array);
                        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, batch.elements);
                        if (upload) {
                            const size_t bytes = scratch.indexBytes();
                            glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(bytes),
                                         scratch.indexData(), GL_STATIC_DRAW);
                            modelBytes += bytes;
                        }
                    } else {
                        glBindVertexArray(array);
                    }
                } else {
                    bindMesh(batch.buffer, program);
                }
            }
            for (size_t i = 0; i < batch.visible.size(); i += posesPerDraw) {
                const auto count =
                    GLsizei(std::min<size_t>(batch.visible.size() - i, posesPerDraw));
                glUniform4fv(data, poseVectors * count, &batch.visible[i].x.x);
                if (batch.elements)
                    glDrawElementsInstanced(GL_TRIANGLES, batch.local.count, batch.indexType,
                                            nullptr, count);
                else
                    glDrawArraysInstanced(GL_TRIANGLES, 0, batch.local.count, count);
                ++instanceCalls;
            }
            batch.visible.clear();
        };
        glUniform1i(mode, 1);
        if (ordered) {
            // A transparent pass follows the opaque flush. Batch only
            // consecutive instances to preserve the back-to-front order.
            InstanceModel *pending=nullptr;
            for (const auto &it:*ordered) {
                if (pending && pending!=it.model) draw(*pending);
                pending=it.model;
                pending->visible.push_back(it.pose);
                mainPass.vertices+=size_t(pending->local.count);
            }
            if (pending) draw(*pending);
            glUniform1i(mode,0);
            glBindVertexArray(vao);
            return;
        }
        for (auto &entry : shapes)
            draw(entry.second);
        // The meadow shaders fetch vertices solely from gl_VertexID. No
        // previous mesh's vertex arrays may be enabled for this draw.
        glBindVertexArray(emptyVao);
        glUniform1i(mode, 2);
        for (auto &batch : grass)
            draw(batch);
        glUniform1i(mode, 0);
        glBindVertexArray(vao);
    }
} instances;
