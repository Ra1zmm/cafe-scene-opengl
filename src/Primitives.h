#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

// Interleaved vertex layout shared by every mesh (attribute locations 0, 1, 2).
struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

// CPU-side triangle list. Kept free of OpenGL so the self-test can check it.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices; // GL_TRIANGLES, counter-clockwise seen from outside
};

// Geometric primitives, all unit-sized so a model matrix places and scales them.
namespace prim {

MeshData cube();                            // side 1, centred on the origin
MeshData plane();                           // 1 x 1 square in XZ, normal +Y
MeshData sphere(int stacks, int sectors);   // radius 1, centred on the origin
MeshData cylinder(int sectors);             // radius 1, y in [0, 1], both ends capped
MeshData cone(int sectors, bool capBase);   // base radius 1 at y = 0, apex at y = 1
MeshData torus(float minorRadius, int rings, int sides); // major radius 1, around the Y axis
MeshData prism();                           // triangle (-0.5,0) (0.5,0) (0,1) in XY, z in [-0.5, 0.5]

} // namespace prim
