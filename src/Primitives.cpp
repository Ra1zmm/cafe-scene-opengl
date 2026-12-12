#include "Primitives.h"

#include <glm/gtc/constants.hpp>

#include <cmath>

namespace prim {
namespace {

std::uint32_t nextIndex(const MeshData& mesh) { return static_cast<std::uint32_t>(mesh.vertices.size()); }

// Quad centred on `centre` spanned by the half-axes u and v. Its normal is
// cross(u, v), so the corners -u-v, +u-v, +u+v, -u+v run counter-clockwise
// when seen from the side the normal points to.
void addQuad(MeshData& mesh, const glm::vec3& centre, const glm::vec3& u, const glm::vec3& v) {
    const glm::vec3 n = glm::normalize(glm::cross(u, v));
    const std::uint32_t base = nextIndex(mesh);
    mesh.vertices.push_back({centre - u - v, n, {0.0f, 0.0f}});
    mesh.vertices.push_back({centre + u - v, n, {1.0f, 0.0f}});
    mesh.vertices.push_back({centre + u + v, n, {1.0f, 1.0f}});
    mesh.vertices.push_back({centre - u + v, n, {0.0f, 1.0f}});
    mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

// Unit direction in the XZ plane. With this convention the quads below are
// counter-clockwise from outside (see the cylinder comment).
glm::vec3 radial(float angle) { return {std::sin(angle), 0.0f, std::cos(angle)}; }

float fraction(int i, int n) { return static_cast<float>(i) / static_cast<float>(n); }

} // namespace

MeshData cube() {
    MeshData mesh;
    const float h = 0.5f;
    addQuad(mesh, {h, 0, 0}, {0, 0, -h}, {0, h, 0});  // +X
    addQuad(mesh, {-h, 0, 0}, {0, 0, h}, {0, h, 0});  // -X
    addQuad(mesh, {0, h, 0}, {h, 0, 0}, {0, 0, -h});  // +Y
    addQuad(mesh, {0, -h, 0}, {h, 0, 0}, {0, 0, h});  // -Y
    addQuad(mesh, {0, 0, h}, {h, 0, 0}, {0, h, 0});   // +Z
    addQuad(mesh, {0, 0, -h}, {-h, 0, 0}, {0, h, 0}); // -Z
    return mesh;
}

MeshData plane() {
    MeshData mesh;
    addQuad(mesh, {0, 0, 0}, {0.5f, 0, 0}, {0, 0, -0.5f}); // uv = (x + 0.5, 0.5 - z)
    return mesh;
}

// Stack i runs from the north pole (phi = 0) to the south pole (phi = pi).
MeshData sphere(int stacks, int sectors) {
    MeshData mesh;
    for (int i = 0; i <= stacks; ++i) {
        const float v = fraction(i, stacks);
        const float phi = v * glm::pi<float>();
        for (int j = 0; j <= sectors; ++j) {
            const float u = fraction(j, sectors);
            const glm::vec3 p = std::sin(phi) * radial(u * glm::two_pi<float>()) + glm::vec3(0, std::cos(phi), 0);
            mesh.vertices.push_back({p, p, {u, v}}); // unit sphere: normal == position
        }
    }
    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < sectors; ++j) {
            const auto k1 = static_cast<std::uint32_t>(i * (sectors + 1) + j); // upper row
            const auto k2 = static_cast<std::uint32_t>(k1 + sectors + 1);      // lower row
            // The pole rows give one degenerate triangle each; the GPU drops them.
            mesh.indices.insert(mesh.indices.end(), {k1, k2, k2 + 1, k1, k2 + 1, k1 + 1});
        }
    }
    return mesh;
}

// Side quad (b_s, b_s+1, t_s+1, t_s): the edge along the ring is the tangent
// T = d radial / d angle and the edge upwards is +Y; cross(T, Y) == radial,
// i.e. the outward normal, so the winding is counter-clockwise from outside.
MeshData cylinder(int sectors) {
    MeshData mesh;
    for (int s = 0; s <= sectors; ++s) {
        const float u = fraction(s, sectors);
        const glm::vec3 r = radial(u * glm::two_pi<float>());
        mesh.vertices.push_back({r, r, {u, 0.0f}});
        mesh.vertices.push_back({r + glm::vec3(0, 1, 0), r, {u, 1.0f}});
    }
    for (int s = 0; s < sectors; ++s) {
        const auto b = static_cast<std::uint32_t>(2 * s);
        mesh.indices.insert(mesh.indices.end(), {b, b + 2, b + 3, b, b + 3, b + 1});
    }
    // Caps: a centre vertex and a ring with the cap normal.
    for (const float y : {0.0f, 1.0f}) {
        const glm::vec3 n{0.0f, y > 0.5f ? 1.0f : -1.0f, 0.0f};
        const std::uint32_t centre = nextIndex(mesh);
        mesh.vertices.push_back({{0, y, 0}, n, {0.5f, 0.5f}});
        for (int s = 0; s <= sectors; ++s) {
            const glm::vec3 r = radial(fraction(s, sectors) * glm::two_pi<float>());
            mesh.vertices.push_back({r + glm::vec3(0, y, 0), n, {0.5f + 0.5f * r.x, 0.5f + 0.5f * r.z}});
        }
        for (int s = 0; s < sectors; ++s) {
            const auto a = static_cast<std::uint32_t>(centre + 1 + s);
            if (n.y > 0.0f) mesh.indices.insert(mesh.indices.end(), {centre, a, a + 1});
            else mesh.indices.insert(mesh.indices.end(), {centre, a + 1, a});
        }
    }
    return mesh;
}

// The side normal of a cone with base radius 1 and height 1 is (radial + Y) / sqrt 2.
// The apex is duplicated per sector so every triangle gets a smooth normal.
MeshData cone(int sectors, bool capBase) {
    MeshData mesh;
    for (int s = 0; s < sectors; ++s) {
        const float a0 = fraction(s, sectors) * glm::two_pi<float>();
        const float a1 = fraction(s + 1, sectors) * glm::two_pi<float>();
        const glm::vec3 r0 = radial(a0);
        const glm::vec3 r1 = radial(a1);
        const glm::vec3 rm = radial(0.5f * (a0 + a1));
        const std::uint32_t base = nextIndex(mesh);
        mesh.vertices.push_back({r0, glm::normalize(r0 + glm::vec3(0, 1, 0)), {fraction(s, sectors), 0.0f}});
        mesh.vertices.push_back({r1, glm::normalize(r1 + glm::vec3(0, 1, 0)), {fraction(s + 1, sectors), 0.0f}});
        mesh.vertices.push_back({{0, 1, 0}, glm::normalize(rm + glm::vec3(0, 1, 0)), {fraction(2 * s + 1, 2 * sectors), 1.0f}});
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2});
    }
    if (capBase) {
        const glm::vec3 n{0.0f, -1.0f, 0.0f};
        const std::uint32_t centre = nextIndex(mesh);
        mesh.vertices.push_back({{0, 0, 0}, n, {0.5f, 0.5f}});
        for (int s = 0; s <= sectors; ++s) {
            const glm::vec3 r = radial(fraction(s, sectors) * glm::two_pi<float>());
            mesh.vertices.push_back({r, n, {0.5f + 0.5f * r.x, 0.5f + 0.5f * r.z}});
        }
        for (int s = 0; s < sectors; ++s) {
            const auto a = static_cast<std::uint32_t>(centre + 1 + s);
            mesh.indices.insert(mesh.indices.end(), {centre, a + 1, a});
        }
    }
    return mesh;
}

// position = radial(theta) * (1 + r cos phi) + Y * r sin phi. The theta edge
// (tangent T) crossed with the phi edge gives the outward normal, so the
// quads (i,j) (i+1,j) (i+1,j+1) (i,j+1) are counter-clockwise from outside.
MeshData torus(float minorRadius, int rings, int sides) {
    MeshData mesh;
    for (int i = 0; i <= rings; ++i) {
        const glm::vec3 r = radial(fraction(i, rings) * glm::two_pi<float>());
        for (int j = 0; j <= sides; ++j) {
            const float phi = fraction(j, sides) * glm::two_pi<float>();
            const glm::vec3 n = r * std::cos(phi) + glm::vec3(0, std::sin(phi), 0);
            mesh.vertices.push_back({r + minorRadius * n, n, {fraction(i, rings), fraction(j, sides)}});
        }
    }
    for (int i = 0; i < rings; ++i) {
        for (int j = 0; j < sides; ++j) {
            const auto a = static_cast<std::uint32_t>(i * (sides + 1) + j);
            const auto b = static_cast<std::uint32_t>(a + sides + 1); // next ring
            mesh.indices.insert(mesh.indices.end(), {a, b, b + 1, a, b + 1, a + 1});
        }
    }
    return mesh;
}

MeshData prism() {
    MeshData mesh;
    const glm::vec3 a{-0.5f, 0.0f, 0.0f};
    const glm::vec3 b{0.5f, 0.0f, 0.0f};
    const glm::vec3 c{0.0f, 1.0f, 0.0f};
    for (const float z : {0.5f, -0.5f}) { // triangular ends
        const glm::vec3 n{0.0f, 0.0f, z > 0.0f ? 1.0f : -1.0f};
        const glm::vec3 dz{0.0f, 0.0f, z};
        const std::uint32_t base = nextIndex(mesh);
        mesh.vertices.push_back({a + dz, n, {0.0f, 0.0f}});
        mesh.vertices.push_back({b + dz, n, {1.0f, 0.0f}});
        mesh.vertices.push_back({c + dz, n, {0.5f, 1.0f}});
        if (z > 0.0f) mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2});
        else mesh.indices.insert(mesh.indices.end(), {base, base + 2, base + 1});
    }
    addQuad(mesh, {0.0f, 0.0f, 0.0f}, {0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.5f});      // bottom, -Y
    addQuad(mesh, {0.25f, 0.5f, 0.0f}, {0.0f, 0.0f, -0.5f}, {-0.25f, 0.5f, 0.0f});  // right slope
    addQuad(mesh, {-0.25f, 0.5f, 0.0f}, {0.0f, 0.0f, 0.5f}, {0.25f, 0.5f, 0.0f});   // left slope
    return mesh;
}

} // namespace prim
