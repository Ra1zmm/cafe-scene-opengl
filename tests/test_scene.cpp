// Self-test for the scene maths and the primitive meshes (no window / GL needed).
// Build target: CafeSceneTests  -  run with `ctest --output-on-failure` or directly.

#include "Camera.h"
#include "Config.h"
#include "Primitives.h"
#include "SceneMath.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const std::string& what) {
    std::printf("%s %s\n", condition ? "ok  " : "FAIL", what.c_str());
    if (!condition) ++failures;
}

bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }
bool near(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f) { return glm::length(a - b) <= eps; }

glm::vec3 apply(const glm::mat4& m, const glm::vec3& p) { return glm::vec3(m * glm::vec4(p, 1.0f)); }

// Every triangle must be counter-clockwise seen from outside (back-face
// culling relies on it), i.e. its geometric normal must agree with the
// vertex normals. Normals must be unit length, indices in range.
void checkMesh(const char* name, const MeshData& mesh) {
    bool indicesOk = mesh.indices.size() % 3 == 0 && !mesh.indices.empty();
    for (const auto index : mesh.indices) indicesOk = indicesOk && index < mesh.vertices.size();
    check(indicesOk, std::string(name) + ": indices form triangles inside the vertex array");
    if (!indicesOk) return;

    bool unitNormals = true;
    for (const Vertex& v : mesh.vertices) unitNormals = unitNormals && near(glm::length(v.normal), 1.0f, 1e-3f);
    check(unitNormals, std::string(name) + ": normals have unit length");

    int wrong = 0;
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        const Vertex& a = mesh.vertices[mesh.indices[t]];
        const Vertex& b = mesh.vertices[mesh.indices[t + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[t + 2]];
        const glm::vec3 face = glm::cross(b.position - a.position, c.position - a.position);
        if (glm::length(face) < 1e-7f) continue; // degenerate pole triangle
        if (glm::dot(face, a.normal + b.normal + c.normal) <= 0.0f) ++wrong;
    }
    check(wrong == 0, std::string(name) + ": all triangles wound counter-clockwise from outside (" +
                          std::to_string(wrong) + " wrong)");
}

} // namespace

int main() {
    // 1. Primitive meshes
    const MeshData cube = prim::cube();
    check(cube.vertices.size() == 24 && cube.indices.size() == 36, "cube: 6 faces x 4 vertices, 12 triangles");
    checkMesh("cube", cube);
    checkMesh("plane", prim::plane());
    checkMesh("sphere", prim::sphere(16, 24));
    checkMesh("cylinder", prim::cylinder(24));
    checkMesh("open cone", prim::cone(24, false));
    checkMesh("capped cone", prim::cone(24, true));
    checkMesh("torus", prim::torus(0.3f, 24, 12));
    checkMesh("prism", prim::prism());

    // 2. Mirror reflection matrix
    const glm::vec4 plane = cfg::kMirrorPlane;
    const glm::mat4 mirror = scene::reflectionMatrix(plane);
    check(near(glm::dot(glm::vec3(plane), cfg::kMirrorCentre) + plane.w, 0.0f), "mirror centre lies on the mirror plane");
    check(near(apply(mirror, {-4.0f, 1.0f, 2.0f}), {-7.97f, 1.0f, 2.0f}), "a point 1.985 m in front is seen 1.985 m behind");
    check(near(apply(mirror, cfg::kMirrorCentre), cfg::kMirrorCentre), "points on the mirror stay in place");
    check(near(glm::determinant(mirror), -1.0f), "reflection has determinant -1 (flips winding)");
    const glm::mat4 twice = mirror * mirror;
    bool identity = true;
    for (int c = 0; c < 4; ++c) identity = identity && near(glm::vec3(twice[c]), glm::vec3(glm::mat4(1.0f)[c])) && near(twice[c].w, c == 3 ? 1.0f : 0.0f);
    check(identity, "reflecting twice gives the identity");

    // 3. Door hinge
    const glm::mat4 open = scene::rotateAroundVertical(cfg::kDoorHinge, 90.0f);
    check(near(apply(open, cfg::kDoorHinge), cfg::kDoorHinge), "hinge point does not move");
    const glm::vec3 freeEdge = cfg::kDoorHinge + glm::vec3(1.2f, 1.0f, 0.0f);
    check(near(apply(open, freeEdge), cfg::kDoorHinge + glm::vec3(0.0f, 1.0f, -1.2f)), "door opens inwards (towards -Z)");

    // 4. Light directions
    check(near(scene::directionFromAngles(0.0f, 0.0f), {0.0f, 0.0f, 1.0f}), "azimuth 0, elevation 0 points to the street (+Z)");
    check(near(scene::directionFromAngles(0.0f, 90.0f), {0.0f, 1.0f, 0.0f}), "elevation 90 points straight up");
    check(near(glm::length(scene::directionFromAngles(-25.0f, 32.0f)), 1.0f), "light direction is a unit vector");

    // 5. Animation helpers
    check(near(scene::stepTowards(0.0f, 1.0f, 0.3f), 0.3f), "stepTowards moves by maxStep");
    check(near(scene::stepTowards(0.9f, 1.0f, 0.3f), 1.0f), "stepTowards stops on the target (no overshoot)");
    check(near(scene::stepTowards(1.0f, 0.0f, 0.25f), 0.75f), "stepTowards also goes down");
    check(near(scene::ease(0.0f), 0.0f) && near(scene::ease(1.0f), 1.0f) && near(scene::ease(0.5f), 0.5f) &&
              near(scene::ease(2.0f), 1.0f),
          "ease is a clamped smoothstep");

    // 6. Transparent sorting
    const std::vector<glm::vec3> centres{{0, 0, 1}, {0, 0, 5}, {0, 0, 3}};
    const std::vector<std::size_t> order = scene::backToFront(centres, glm::vec3(0.0f));
    check(order == std::vector<std::size_t>{1, 2, 0}, "glass is drawn from the farthest to the nearest");

    // 7. Day / night lighting
    scene::LightSettings lights = scene::defaultLights();
    const scene::FrameLights day = scene::computeFrameLights(lights, 0.0f);
    const scene::FrameLights night = scene::computeFrameLights(lights, 1.0f);
    check(near(day.dirRadiance, cfg::kSunColor * cfg::kSunIntensity), "day: the directional light is the sun");
    check(near(night.dirRadiance, cfg::kMoonColor * cfg::kMoonScale * cfg::kSunIntensity), "night: it is the moon");
    check(night.pointRadiance.r > day.pointRadiance.r && night.spotRadiance.r > day.spotRadiance.r,
          "lamps are brighter at night than by day");
    check(day.ambientSky.b > night.ambientSky.b, "the sky ambient is darker at night");
    lights.pointOn = false;
    lights.spotsOn = false;
    lights.sunOn = false;
    const scene::FrameLights dark = scene::computeFrameLights(lights, 0.0f);
    check(dark.pointRadiance == glm::vec3(0.0f) && dark.spotRadiance == glm::vec3(0.0f) &&
              dark.dirRadiance == glm::vec3(0.0f),
          "switched-off lights emit nothing");
    lights = scene::defaultLights();
    lights.pointIntensity *= 2.0f;
    check(near(scene::computeFrameLights(lights, 1.0f).pointRadiance, night.pointRadiance * 2.0f),
          "radiance scales linearly with intensity");

    // 8. Camera
    Camera camera;
    camera.set({0.0f, 1.6f, 0.0f}, 0.0f, 0.0f);
    check(near(camera.forward(), {0.0f, 0.0f, -1.0f}), "yaw 0 looks along -Z");
    camera.set({0.0f, 1.6f, 0.0f}, 90.0f, 0.0f);
    check(near(camera.forward(), {1.0f, 0.0f, 0.0f}), "yaw 90 looks along +X");
    camera.move({0.0f, 0.0f, 100.0f});
    check(camera.position().x <= cfg::kRoomMaxX - cfg::kCameraMargin + 1e-4f, "walking into a wall stops inside the room");
    camera.look(0.0f, 500.0f);
    check(near(camera.pitch(), cfg::kPitchLimit), "pitch is limited");
    camera.zoom(1000.0f);
    check(near(camera.fov(), cfg::kFovMax), "field of view is limited");

    std::printf("\n%s (%d failure%s)\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures,
                failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
