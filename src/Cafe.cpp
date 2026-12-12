#include "Cafe.h"

#include "Camera.h"
#include "Config.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>

namespace {

// Texture units of the samplers in scene.frag / mirror.frag (unit 0 stays free).
constexpr int kDirShadowUnit = 1;
constexpr int kSpotShadowUnit = 2;
constexpr int kPointShadowUnit = 3;
constexpr int kReflectionUnit = 4;
constexpr int kSpotCount = static_cast<int>(std::tuple_size<decltype(cfg::kTables)>::value);
static_assert(kSpotCount == 3, "must match SPOT_COUNT in shaders/scene.frag");

const glm::mat4 kIdentity{1.0f};
const glm::vec3 kUp{0.0f, 1.0f, 0.0f};

glm::mat4 translate(const glm::vec3& p) { return glm::translate(kIdentity, p); }
glm::mat4 scale(const glm::vec3& s) { return glm::scale(kIdentity, s); }
glm::mat4 rotate(float degrees, const glm::vec3& axis) { return glm::rotate(kIdentity, glm::radians(degrees), axis); }

// Unit cube scaled to `size` and centred on `centre`.
glm::mat4 box(const glm::vec3& centre, const glm::vec3& size) { return translate(centre) * scale(size); }
// Unit cylinder (y in [0, 1]) standing on `base`.
glm::mat4 column(const glm::vec3& base, float radius, float height) {
    return translate(base) * scale({radius, height, radius});
}

Material plain(const glm::vec3& c, float specular = 0.2f, float shininess = 16.0f) {
    return {MaterialKind::plain, c, specular, shininess};
}
Material wood(const glm::vec3& c) { return {MaterialKind::wood, c, 0.25f, 24.0f}; }
Material metal(const glm::vec3& c, float shininess) { return {MaterialKind::metal, c, 0.9f, shininess}; }
Material fabric(const glm::vec3& c) { return {MaterialKind::fabric, c, 0.04f, 8.0f}; }
Material ceramic(const glm::vec3& c) { return {MaterialKind::plain, c, 0.6f, 96.0f}; }
Material glass(const glm::vec3& tint, float alpha) { return {MaterialKind::glass, tint, 1.0f, 160.0f, alpha}; }
Material glowing(const glm::vec3& c) { return {MaterialKind::emissive, c, 0.0f, 1.0f}; }

bool isOn(const glm::vec3& radiance) { return glm::dot(radiance, radiance) > 0.0f; }

} // namespace

Cafe::Cafe(const std::filesystem::path& root)
    : sceneShader_(root / "shaders" / "scene.vert", root / "shaders" / "scene.frag"),
      mirrorShader_(root / "shaders" / "mirror.vert", root / "shaders" / "mirror.frag"),
      depthShader_(root / "shaders" / "depth.vert", root / "shaders" / "depth.frag"),
      cubeDepthShader_(root / "shaders" / "depth_cube.vert", root / "shaders" / "depth_cube.frag"),
      meshes_{Mesh(prim::cube()),          Mesh(prim::plane()),
              Mesh(prim::sphere(32, 48)),  Mesh(prim::cylinder(48)),
              Mesh(prim::cone(48, false)), Mesh(prim::cone(48, true)),
              Mesh(prim::prism()),         Mesh(prim::torus(0.5f, 48, 24)),
              Mesh(prim::torus(0.08f, 48, 12)), Mesh(prim::torus(0.3f, 32, 16))},
      dirShadow_(cfg::kDirShadowSize, 1),
      spotShadows_(cfg::kSpotShadowSize, kSpotCount),
      pointShadow_(cfg::kPointShadowSize, cfg::kPointShadowNear, cfg::kPointShadowFar),
      lights_(scene::defaultLights()) {
    build();
    sceneShader_.use();
    sceneShader_.setInt("uDirShadow", kDirShadowUnit);
    sceneShader_.setInt("uSpotShadow", kSpotShadowUnit);
    sceneShader_.setInt("uPointShadow", kPointShadowUnit);
    mirrorShader_.use();
    mirrorShader_.setInt("uReflection", kReflectionUnit);
}

// ---- Scene content ------------------------------------------------------------

void Cafe::build() {
    const Meshes& m = meshes_;
    auto add = [this](const Mesh& mesh, const glm::mat4& model, const Material& material) -> DrawItem& {
        items_.push_back(DrawItem{&mesh, model, material});
        return items_.back();
    };

    // Palette (sRGB colours)
    const Material walls{MaterialKind::plaster, {0.93f, 0.86f, 0.72f}, 0.08f, 8.0f};
    const Material ceiling{MaterialKind::plaster, {0.96f, 0.94f, 0.90f}, 0.05f, 8.0f};
    const Material floorTiles{MaterialKind::tiles, {1.0f, 1.0f, 1.0f}, 0.55f, 80.0f};
    const Material darkWood = wood({0.36f, 0.20f, 0.11f});
    const Material lightWood = wood({0.62f, 0.40f, 0.22f});
    const Material blackMetal = metal({0.08f, 0.08f, 0.09f}, 64.0f);
    const Material chrome = metal({0.82f, 0.83f, 0.85f}, 128.0f);
    const Material brass = metal({0.80f, 0.60f, 0.30f}, 96.0f);
    const Material porcelain = ceramic({0.95f, 0.94f, 0.92f});
    const Material stoneTop = plain({0.88f, 0.87f, 0.84f}, 0.6f, 90.0f);
    const Material clearGlass = glass({0.85f, 0.92f, 0.95f}, 0.10f);
    const Material chalkboard{MaterialKind::chalk, {0.16f, 0.20f, 0.18f}, 0.05f, 8.0f};
    const Material terracotta = plain({0.72f, 0.36f, 0.22f}, 0.15f, 12.0f);
    const Material leaves = plain({0.22f, 0.45f, 0.16f}, 0.15f, 12.0f);
    const Material cord = plain({0.05f, 0.05f, 0.05f});
    const Material coffee = plain({0.22f, 0.11f, 0.05f}, 0.7f, 80.0f);

    // ---- Room shell: floor, ceiling, walls (boxes, so they also cast shadows)
    add(m.cube, box({0.0f, -0.1f, 0.0f}, {12.4f, 0.2f, 10.4f}), floorTiles);
    add(m.cube, box({0.0f, 3.5f, 0.0f}, {12.4f, 0.2f, 10.4f}), ceiling);
    add(m.cube, box({0.0f, 1.7f, -5.1f}, {12.4f, 3.4f, 0.2f}), walls);  // back
    add(m.cube, box({-6.1f, 1.7f, 0.0f}, {0.2f, 3.4f, 10.4f}), walls);  // left (mirror)
    add(m.cube, box({6.1f, 1.7f, 0.0f}, {0.2f, 3.4f, 10.4f}), walls);   // right (menu)
    // Street wall, built around the window (x -4.8..0.8, y 0.9..2.7) and the door (x 2.0..3.2, y 0..2.4).
    for (const auto& [centre, size] : std::initializer_list<std::pair<glm::vec3, glm::vec3>>{
             {{-5.5f, 1.7f, 5.1f}, {1.4f, 3.4f, 0.2f}},
             {{-2.0f, 0.45f, 5.1f}, {5.6f, 0.9f, 0.2f}},
             {{-2.0f, 3.05f, 5.1f}, {5.6f, 0.7f, 0.2f}},
             {{1.4f, 1.7f, 5.1f}, {1.2f, 3.4f, 0.2f}},
             {{2.6f, 2.9f, 5.1f}, {1.2f, 1.0f, 0.2f}},
             {{4.7f, 1.7f, 5.1f}, {3.0f, 3.4f, 0.2f}}}) {
        add(m.cube, box(centre, size), walls);
    }
    for (const float z : {-2.5f, 0.0f, 2.5f}) add(m.cube, box({0.0f, 3.31f, z}, {12.0f, 0.18f, 0.22f}), darkWood);

    // ---- Window: sill, black steel frame, three glass panes
    add(m.cube, box({-2.0f, 0.875f, 4.86f}, {5.8f, 0.05f, 0.36f}), lightWood);
    add(m.cube, box({-2.0f, 2.68f, 5.1f}, {5.6f, 0.04f, 0.08f}), blackMetal);
    add(m.cube, box({-2.0f, 2.2f, 5.1f}, {5.6f, 0.04f, 0.06f}), blackMetal);
    for (const float x : {-4.78f, -2.933f, -1.067f, 0.78f}) add(m.cube, box({x, 1.8f, 5.1f}, {0.04f, 1.8f, 0.07f}), blackMetal);
    add(m.cube, box({-2.0f, 1.8f, 5.1f}, {5.6f, 1.8f, 0.02f}), clearGlass).castsShadow = false;

    // ---- Glass door, hinged at x = 2.0 (animated with the Attach::door transform)
    auto door = [&](const Mesh& mesh, const glm::mat4& model, const Material& material) -> DrawItem& {
        DrawItem& item = add(mesh, model, material);
        item.attach = Attach::door;
        return item;
    };
    door(m.cube, box({2.04f, 1.19f, 5.1f}, {0.08f, 2.38f, 0.06f}), blackMetal);
    door(m.cube, box({3.16f, 1.19f, 5.1f}, {0.08f, 2.38f, 0.06f}), blackMetal);
    door(m.cube, box({2.6f, 2.34f, 5.1f}, {1.2f, 0.08f, 0.06f}), blackMetal);
    door(m.cube, box({2.6f, 0.13f, 5.1f}, {1.2f, 0.26f, 0.06f}), blackMetal);
    door(m.cube, box({2.6f, 1.28f, 5.1f}, {1.04f, 2.0f, 0.02f}), clearGlass).castsShadow = false;
    door(m.cylinder, column({3.0f, 0.8f, 4.99f}, 0.016f, 0.6f), chrome);
    for (const float y : {0.9f, 1.3f}) door(m.cube, box({3.0f, y, 5.035f}, {0.02f, 0.02f, 0.07f}), chrome);

    // ---- Outside: pavement and a painted street backdrop (unlit, day/night aware)
    add(m.cube, box({0.0f, -0.1f, 7.7f}, {30.0f, 0.2f, 5.0f}), plain({0.40f, 0.39f, 0.38f}, 0.1f, 8.0f));
    add(m.plane, translate({0.0f, 6.0f, 10.0f}) * rotate(-90.0f, {1, 0, 0}) * scale({30.0f, 1.0f, 12.0f}),
        Material{MaterialKind::outdoor})
        .castsShadow = false;

    // ---- Bar counter with espresso machine, grinder and cake dome
    add(m.cube, box({1.75f, 0.52f, -3.6f}, {5.5f, 1.04f, 0.8f}), darkWood);
    add(m.cube, box({1.75f, 1.07f, -3.6f}, {5.7f, 0.06f, 0.95f}), stoneTop);
    add(m.cylinder, translate({-1.0f, 0.18f, -3.1f}) * rotate(-90.0f, {0, 0, 1}) * scale({0.025f, 5.5f, 0.025f}), brass);

    add(m.cube, box({3.5f, 1.33f, -3.75f}, {0.75f, 0.46f, 0.45f}), chrome);
    add(m.cube, box({3.5f, 1.58f, -3.75f}, {0.72f, 0.04f, 0.42f}), blackMetal);
    add(m.cube, box({3.5f, 1.115f, -3.42f}, {0.62f, 0.03f, 0.16f}), blackMetal);
    for (const float x : {3.3f, 3.7f}) {
        add(m.cylinder, column({x, 1.26f, -3.48f}, 0.04f, 0.08f), chrome);
        add(m.cube, box({x, 1.24f, -3.33f}, {0.03f, 0.03f, 0.22f}), blackMetal);
    }

    add(m.cube, box({2.7f, 1.28f, -3.8f}, {0.2f, 0.36f, 0.22f}), blackMetal);
    add(m.coneCapped, translate({2.7f, 1.62f, -3.8f}) * rotate(180.0f, {1, 0, 0}) * scale({0.085f, 0.16f, 0.085f}),
        plain({0.25f, 0.14f, 0.07f}, 0.3f, 32.0f)); // beans
    add(m.coneCapped, translate({2.7f, 1.70f, -3.8f}) * rotate(180.0f, {1, 0, 0}) * scale({0.12f, 0.24f, 0.12f}),
        glass({0.80f, 0.70f, 0.60f}, 0.18f))
        .castsShadow = false;

    add(m.cylinder, column({0.3f, 1.10f, -3.55f}, 0.26f, 0.02f), porcelain);
    const glm::vec3 glazes[] = {{0.92f, 0.45f, 0.62f}, {0.32f, 0.17f, 0.08f}, {0.86f, 0.62f, 0.30f}};
    const glm::vec2 donutSpots[] = {{0.2f, -3.48f}, {0.42f, -3.5f}, {0.3f, -3.68f}};
    for (int i = 0; i < 3; ++i) {
        add(m.donut, translate({donutSpots[i].x, 1.1435f, donutSpots[i].y}) * scale(glm::vec3(0.047f)),
            plain(glazes[i], 0.35f, 40.0f));
    }
    add(m.sphere, translate({0.3f, 1.12f, -3.55f}) * scale({0.25f, 0.24f, 0.25f}), glass({0.9f, 0.95f, 0.97f}, 0.07f))
        .castsShadow = false;
    add(m.sphere, translate({0.3f, 1.37f, -3.55f}) * scale(glm::vec3(0.022f)), brass);

    // ---- Shelves with coloured bottles and coffee jars
    for (const float y : {1.6f, 2.15f}) {
        add(m.cube, box({1.75f, y, -4.86f}, {4.5f, 0.04f, 0.28f}), lightWood);
        for (const float x : {-0.3f, 1.75f, 3.8f}) add(m.cube, box({x, y - 0.06f, -4.9f}, {0.03f, 0.1f, 0.2f}), blackMetal);
    }
    const glm::vec3 bottleTints[] = {{0.25f, 0.55f, 0.30f}, {0.75f, 0.45f, 0.12f}, {0.85f, 0.90f, 0.92f}, {0.30f, 0.45f, 0.75f}};
    for (int i = 0; i < 9; ++i) {
        const glm::vec3 base{-0.3f + 0.5f * static_cast<float>(i), 1.62f, -4.85f};
        const Material bottleGlass = glass(bottleTints[i % 4], 0.35f);
        add(m.cylinder, column(base, 0.045f, 0.22f), bottleGlass).castsShadow = false;
        add(m.cone, translate(base + glm::vec3(0, 0.22f, 0)) * scale({0.045f, 0.08f, 0.045f}), bottleGlass).castsShadow = false;
        add(m.cylinder, column(base + glm::vec3(0, 0.27f, 0), 0.016f, 0.08f), bottleGlass).castsShadow = false;
        add(m.cylinder, column(base + glm::vec3(0, 0.35f, 0), 0.019f, 0.025f), i % 2 == 0 ? brass : plain({0.6f, 0.45f, 0.3f}));
    }
    for (const float x : {0.0f, 0.9f, 1.8f, 2.7f, 3.6f}) {
        const glm::vec3 base{x, 2.17f, -4.85f};
        add(m.cylinder, column(base + glm::vec3(0, 0.005f, 0), 0.068f, 0.12f), plain({0.25f, 0.14f, 0.07f}, 0.3f, 32.0f));
        add(m.cylinder, column(base, 0.075f, 0.2f), glass({0.9f, 0.95f, 0.95f}, 0.12f)).castsShadow = false;
        add(m.cylinder, column(base + glm::vec3(0, 0.2f, 0), 0.08f, 0.02f), chrome);
    }

    // ---- Bar stools: disc base, chrome pole, foot ring (torus), fabric seat
    for (const float x : {0.4f, 1.75f, 3.1f}) {
        const float z = -2.75f;
        add(m.cylinder, column({x, 0.0f, z}, 0.22f, 0.03f), blackMetal);
        add(m.cylinder, column({x, 0.03f, z}, 0.03f, 0.7f), chrome);
        add(m.ring, translate({x, 0.32f, z}) * scale(glm::vec3(0.16f)), chrome);
        add(m.cylinder, column({x, 0.73f, z}, 0.2f, 0.07f), fabric({0.55f, 0.12f, 0.10f}));
    }

    // ---- Tables, chairs and what is on the tables
    auto chair = [&](const glm::vec3& position, const glm::vec2& towards, const glm::vec3& cushion) {
        // The chair's local -Z (its front) turns to face `towards`.
        const glm::vec2 d = towards - glm::vec2(position.x, position.z);
        const glm::mat4 base = translate(position) * rotate(glm::degrees(std::atan2(-d.x, -d.y)), kUp);
        add(m.cube, base * box({0.0f, 0.45f, 0.0f}, {0.42f, 0.04f, 0.42f}), darkWood);
        add(m.cube, base * box({0.0f, 0.485f, -0.01f}, {0.38f, 0.03f, 0.36f}), fabric(cushion));
        for (const float x : {-0.18f, 0.18f}) {
            add(m.cylinder, base * column({x, 0.0f, -0.18f}, 0.018f, 0.43f), darkWood);
            add(m.cylinder, base * column({x, 0.0f, 0.18f}, 0.018f, 0.95f), darkWood);
        }
        add(m.cube, base * box({0.0f, 0.83f, 0.18f}, {0.40f, 0.22f, 0.03f}), darkWood);
        add(m.cube, base * box({0.0f, 0.63f, 0.18f}, {0.40f, 0.04f, 0.025f}), darkWood);
    };
    const float tableTop = 0.78f;
    auto cupSet = [&](float x, float z, float handleYaw) {
        add(m.cylinder, column({x, tableTop, z}, 0.075f, 0.012f), porcelain);
        add(m.cylinder, column({x, tableTop + 0.012f, z}, 0.042f, 0.075f), porcelain);
        add(m.cylinder, column({x, tableTop + 0.077f, z}, 0.036f, 0.012f), coffee);
        add(m.handle,
            translate({x, tableTop + 0.05f, z}) * rotate(handleYaw, kUp) * translate({0.048f, 0.0f, 0.0f}) *
                rotate(90.0f, {1, 0, 0}) * scale(glm::vec3(0.022f)),
            porcelain);
    };
    auto waterGlass = [&](float x, float z) {
        add(m.cylinder, column({x, tableTop, z}, 0.034f, 0.12f), clearGlass).castsShadow = false;
        add(m.cylinder, column({x, tableTop + 0.001f, z}, 0.031f, 0.08f), glass({0.6f, 0.8f, 0.95f}, 0.15f)).castsShadow = false;
    };
    auto donutPlate = [&](float x, float z) {
        add(m.cylinder, column({x, tableTop, z}, 0.09f, 0.01f), porcelain);
        add(m.donut, translate({x, tableTop + 0.0335f, z}) * scale(glm::vec3(0.047f)), plain(glazes[0], 0.35f, 40.0f));
    };
    auto vase = [&](float x, float z) {
        add(m.sphere, translate({x, tableTop + 0.095f, z}) * scale({0.085f, 0.10f, 0.085f}), glass({0.55f, 0.75f, 0.90f}, 0.25f))
            .castsShadow = false;
        const glm::vec3 flowerColours[] = {{0.85f, 0.15f, 0.20f}, {0.95f, 0.80f, 0.20f}, {0.95f, 0.95f, 0.92f}};
        const glm::vec3 tilts[] = {{1, 0, 0}, {0, 0, 1}, {-1, 0, 1}};
        for (int i = 0; i < 3; ++i) {
            const glm::mat4 stem = translate({x, tableTop + 0.04f, z}) * rotate(12.0f, tilts[i]);
            add(m.cylinder, stem * scale({0.005f, 0.32f, 0.005f}), leaves);
            const glm::vec3 tip{stem * glm::vec4(0.0f, 0.32f, 0.0f, 1.0f)};
            add(m.sphere, translate(tip) * scale(glm::vec3(0.035f)), plain(flowerColours[i], 0.1f, 8.0f));
        }
    };
    const glm::vec3 cushions[] = {{0.20f, 0.35f, 0.50f}, {0.55f, 0.20f, 0.18f}, {0.25f, 0.42f, 0.28f}};
    for (std::size_t t = 0; t < cfg::kTables.size(); ++t) {
        const glm::vec2 c = cfg::kTables[t];
        add(m.cylinder, column({c.x, 0.74f, c.y}, 0.42f, 0.04f), lightWood);
        add(m.cylinder, column({c.x, 0.03f, c.y}, 0.035f, 0.71f), blackMetal);
        add(m.cylinder, column({c.x, 0.0f, c.y}, 0.24f, 0.03f), blackMetal);
        chair({c.x - 0.72f, 0.0f, c.y}, c, cushions[t]);
        chair({c.x + 0.72f, 0.0f, c.y}, c, cushions[t]);
    }
    cupSet(cfg::kTables[0].x + 0.12f, cfg::kTables[0].y + 0.12f, 30.0f);
    waterGlass(cfg::kTables[0].x - 0.15f, cfg::kTables[0].y - 0.05f);
    vase(cfg::kTables[1].x, cfg::kTables[1].y);
    cupSet(cfg::kTables[1].x + 0.2f, cfg::kTables[1].y - 0.15f, -40.0f);
    cupSet(cfg::kTables[2].x - 0.18f, cfg::kTables[2].y, 180.0f);
    cupSet(cfg::kTables[2].x + 0.18f, cfg::kTables[2].y + 0.05f, 0.0f);
    donutPlate(cfg::kTables[2].x, cfg::kTables[2].y - 0.22f);
    waterGlass(cfg::kTables[2].x + 0.05f, cfg::kTables[2].y + 0.22f);

    // ---- Pendant lamps = the three spotlights (shade, cord, glowing bulb)
    for (const glm::vec2& c : cfg::kTables) {
        DrawItem& shade = add(m.cone, translate({c.x, cfg::kSpotHeight, c.y}) * scale({0.2f, 0.22f, 0.2f}),
                              Material{MaterialKind::metal, {0.12f, 0.32f, 0.27f}, 0.7f, 64.0f});
        shade.attach = Attach::spots;
        shade.doubleSided = true; // open cone: its inside is visible from below
        add(m.cylinder, column({c.x, cfg::kSpotHeight + 0.2f, c.y}, 0.006f, cfg::kRoomHeight - cfg::kSpotHeight - 0.2f), cord)
            .attach = Attach::spots;
        DrawItem& bulb = add(m.sphere, translate({c.x, cfg::kSpotHeight + 0.02f, c.y}) * scale(glm::vec3(0.045f)),
                             glowing({0.9f, 0.85f, 0.75f}));
        bulb.attach = Attach::spots;
        bulb.glow = Glow::spots;
        bulb.castsShadow = false;
    }

    // ---- Globe lamp = the point light (movable; its cord is stretched to the ceiling)
    DrawItem& globe = add(m.sphere, translate(cfg::kPointStart) * scale(glm::vec3(0.13f)), glowing({0.95f, 0.92f, 0.85f}));
    globe.attach = Attach::pointLamp;
    globe.glow = Glow::pointLamp;
    globe.castsShadow = false; // it surrounds the light
    DrawItem& cap = add(m.cylinder, column(cfg::kPointStart + glm::vec3(0, 0.11f, 0), 0.045f, 0.06f), brass);
    cap.attach = Attach::pointLamp;
    cap.castsShadow = false;
    DrawItem& globeCord = add(m.cylinder, kIdentity, cord);
    globeCord.attach = Attach::pointCord;
    globeCord.castsShadow = false;

    // ---- Plants
    add(m.cylinder, column({5.35f, 0.0f, 1.4f}, 0.26f, 0.5f), terracotta);
    add(m.cylinder, column({5.35f, 0.47f, 1.4f}, 0.24f, 0.035f), plain({0.18f, 0.12f, 0.08f}, 0.05f, 4.0f));
    add(m.cylinder, column({5.35f, 0.5f, 1.4f}, 0.03f, 0.5f), darkWood);
    add(m.sphere, translate({5.35f, 1.15f, 1.4f}) * scale(glm::vec3(0.38f)), leaves);
    add(m.sphere, translate({5.2f, 1.45f, 1.3f}) * scale(glm::vec3(0.26f)), leaves);
    add(m.sphere, translate({5.5f, 1.4f, 1.55f}) * scale(glm::vec3(0.24f)), leaves);
    for (const float x : {-4.3f, 0.3f}) {
        add(m.cylinder, column({x, 0.9f, 4.86f}, 0.08f, 0.13f), terracotta);
        add(m.sphere, translate({x, 1.12f, 4.86f}) * scale(glm::vec3(0.11f)), leaves);
    }

    // ---- Chalkboards: A-frame sign (triangular prism) and the wall menu
    add(m.prism, translate({5.0f, 0.0f, -0.5f}) * rotate(-10.0f, kUp) * scale({0.55f, 0.95f, 0.5f}), chalkboard);
    add(m.cube, box({5.985f, 1.85f, -1.2f}, {0.03f, 1.1f, 1.8f}), chalkboard);
    add(m.cube, box({5.97f, 2.43f, -1.2f}, {0.05f, 0.06f, 1.92f}), lightWood);
    add(m.cube, box({5.97f, 1.27f, -1.2f}, {0.05f, 0.06f, 1.92f}), lightWood);
    for (const float z : {-2.13f, -0.27f}) add(m.cube, box({5.97f, 1.85f, z}, {0.05f, 1.22f, 0.06f}), lightWood);

    // ---- Mirror: brass frame (the reflective quad itself is drawn separately)
    const glm::vec3 mc = cfg::kMirrorCentre;
    const float halfH = 0.5f * cfg::kMirrorHeight;
    const float halfW = 0.5f * cfg::kMirrorWidth;
    add(m.cube, box({-5.97f, mc.y + halfH + 0.03f, mc.z}, {0.06f, 0.06f, cfg::kMirrorWidth + 0.12f}), brass);
    add(m.cube, box({-5.97f, mc.y - halfH - 0.03f, mc.z}, {0.06f, 0.06f, cfg::kMirrorWidth + 0.12f}), brass);
    add(m.cube, box({-5.97f, mc.y, mc.z - halfW - 0.03f}, {0.06f, cfg::kMirrorHeight + 0.12f, 0.06f}), brass);
    add(m.cube, box({-5.97f, mc.y, mc.z + halfW + 0.03f}, {0.06f, cfg::kMirrorHeight + 0.12f, 0.06f}), brass);
    // Plane (normal +Y) turned to face +X: local x -> world -y (height), local z -> world z (width).
    mirrorModel_ = translate(mc) * rotate(-90.0f, {0, 0, 1}) * scale({cfg::kMirrorHeight, 1.0f, cfg::kMirrorWidth});
}

// ---- Animation and interaction ---------------------------------------------------

void Cafe::update(float dt) {
    night_ = scene::stepTowards(night_, nightTarget_, dt / cfg::kDayNightDuration);
    door_ = scene::stepTowards(door_, doorTarget_, dt / cfg::kDoorDuration);
}

void Cafe::toggleNight() { nightTarget_ = nightTarget_ > 0.5f ? 0.0f : 1.0f; }
void Cafe::toggleDoor() { doorTarget_ = doorTarget_ > 0.5f ? 0.0f : 1.0f; }
void Cafe::setNightImmediately(bool night) { night_ = nightTarget_ = night ? 1.0f : 0.0f; }
void Cafe::setDoorImmediately(bool open) { door_ = doorTarget_ = open ? 1.0f : 0.0f; }

void Cafe::scaleSelectedIntensity(float factor) {
    float& intensity = selected_ == LightId::directional ? lights_.sunIntensity
                       : selected_ == LightId::point     ? lights_.pointIntensity
                                                         : lights_.spotIntensity;
    intensity = std::clamp(intensity * factor, cfg::kMinIntensity, cfg::kMaxIntensity);
}

void Cafe::toggleSelectedLight() {
    bool& on = selected_ == LightId::directional ? lights_.sunOn
               : selected_ == LightId::point     ? lights_.pointOn
                                                 : lights_.spotsOn;
    on = !on;
}

void Cafe::moveSelectedLight(const glm::vec3& input, float dt) {
    // Forward (input.z > 0) is towards the back of the cafe, i.e. -Z.
    const glm::vec3 delta = glm::vec3(input.x, input.y, -input.z) * (cfg::kLightMoveSpeed * dt);
    switch (selected_) {
    case LightId::directional:
        lights_.sunAzimuth = std::fmod(lights_.sunAzimuth + input.x * cfg::kLightTurnSpeed * dt, 360.0f);
        lights_.sunElevation = std::clamp(lights_.sunElevation + input.z * cfg::kLightTurnSpeed * dt,
                                          cfg::kMinElevation, cfg::kMaxElevation);
        break;
    case LightId::point: {
        const float margin = 0.4f;
        glm::vec3& p = lights_.pointPosition;
        p = glm::clamp(p + delta, glm::vec3(cfg::kRoomMinX + margin, margin, cfg::kRoomMinZ + margin),
                       glm::vec3(cfg::kRoomMaxX - margin, cfg::kRoomHeight - 0.3f, cfg::kRoomMaxZ - margin));
        break;
    }
    case LightId::spots: {
        glm::vec3& o = lights_.spotOffset;
        o.x = std::clamp(o.x + delta.x, -cfg::kSpotMaxOffset, cfg::kSpotMaxOffset);
        o.z = std::clamp(o.z + delta.z, -cfg::kSpotMaxOffset, cfg::kSpotMaxOffset); // pendants hang: no height change
        break;
    }
    }
}

std::string Cafe::statusText() const {
    std::ostringstream text;
    text.setf(std::ios::fixed);
    text.precision(2);
    const auto describe = [&](const char* name, float intensity, bool on) {
        text << name << ' ' << intensity << (on ? "" : " (off)");
    };
    text << (nightTarget_ > 0.5f ? "Night" : "Day") << " | Light: ";
    switch (selected_) {
    case LightId::directional: describe(nightTarget_ > 0.5f ? "1 Moon" : "1 Sun", lights_.sunIntensity, lights_.sunOn); break;
    case LightId::point: describe("2 Globe lamp", lights_.pointIntensity, lights_.pointOn); break;
    case LightId::spots: describe("3 Pendant spots", lights_.spotIntensity, lights_.spotsOn); break;
    }
    text << " | Door " << (doorTarget_ > 0.5f ? "open" : "closed") << " | Shadows " << (shadows_ ? "on" : "off");
    return text.str();
}

// ---- Rendering ------------------------------------------------------------------

glm::mat4 Cafe::attachment(Attach attach) const {
    switch (attach) {
    case Attach::door: return scene::rotateAroundVertical(cfg::kDoorHinge, scene::ease(door_) * cfg::kDoorMaxAngle);
    case Attach::pointLamp: return translate(lights_.pointPosition - cfg::kPointStart);
    case Attach::pointCord: {
        const glm::vec3 top = lights_.pointPosition + glm::vec3(0.0f, 0.17f, 0.0f); // top of the brass cap
        return translate(top) * scale({0.006f, std::max(cfg::kRoomHeight - top.y, 0.001f), 0.006f});
    }
    case Attach::spots: return translate(lights_.spotOffset);
    case Attach::none: break;
    }
    return kIdentity;
}

glm::vec3 Cafe::spotPosition(int index) const {
    const glm::vec2 c = cfg::kTables[static_cast<std::size_t>(index)];
    return glm::vec3(c.x, cfg::kSpotHeight, c.y) + lights_.spotOffset;
}

glm::mat4 Cafe::spotLightSpace(int index) const {
    const glm::vec3 p = spotPosition(index);
    const float fov = glm::radians(2.0f * cfg::kSpotOuterAngle + 10.0f); // whole cone plus a margin for PCF
    return glm::perspective(fov, 1.0f, cfg::kSpotShadowNear, cfg::kSpotShadowFar) *
           glm::lookAt(p, p - kUp, glm::vec3(0.0f, 0.0f, -1.0f));
}

void Cafe::render(const Camera& camera, int width, int height) {
    const scene::FrameLights lights = scene::computeFrameLights(lights_, scene::ease(night_));
    frameModels_.resize(items_.size());
    for (std::size_t i = 0; i < items_.size(); ++i) frameModels_[i] = attachment(items_[i].attach) * items_[i].model;

    // Pass 1: shadow maps (sun/moon, three spots, point light cube map).
    if (shadows_) renderShadows(lights);

    const glm::mat4 projection = camera.projectionMatrix(static_cast<float>(width) / static_cast<float>(height));

    // Pass 2: the room seen from the camera mirrored in the mirror plane, into
    // a texture. The reflection flips triangle winding, hence GL_CW; the clip
    // plane removes everything behind the mirror (the wall it hangs on).
    const glm::mat4 mirror = scene::reflectionMatrix(cfg::kMirrorPlane);
    reflection_.bind(width, height);
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glFrontFace(GL_CW);
    glEnable(GL_CLIP_DISTANCE0);
    drawScene(camera.viewMatrix() * mirror, projection, glm::vec3(mirror * glm::vec4(camera.position(), 1.0f)),
              cfg::kMirrorPlane, lights, false, width, height);
    glDisable(GL_CLIP_DISTANCE0);
    glFrontFace(GL_CCW);

    // Pass 3: the normal view, the mirror showing the texture of pass 2.
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    drawScene(camera.viewMatrix(), projection, camera.position(), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f), lights, true,
              width, height);
}

void Cafe::renderShadows(const scene::FrameLights& lights) {
    glDisable(GL_CULL_FACE); // open meshes (lamp shades) must cast from both sides
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f); // depth slope bias against shadow acne

    depthShader_.use();
    if (isOn(lights.dirRadiance)) {
        // Orthographic box around the room, looking along the light direction.
        const glm::vec3 up = std::fabs(lights.dirToLight.y) > 0.99f ? glm::vec3(0, 0, 1) : kUp;
        const float e = cfg::kDirShadowHalfExtent;
        dirLightSpace_ = glm::ortho(-e, e, -e, e, 0.1f, 2.0f * cfg::kDirShadowDistance) *
                         glm::lookAt(cfg::kDirShadowCentre + lights.dirToLight * cfg::kDirShadowDistance,
                                     cfg::kDirShadowCentre, up);
        dirShadow_.begin(0);
        depthShader_.setMat4("uLightSpace", dirLightSpace_);
        drawDepth(depthShader_);
    }
    if (isOn(lights.spotRadiance)) {
        for (int i = 0; i < kSpotCount; ++i) {
            spotShadows_.begin(i);
            depthShader_.setMat4("uLightSpace", spotLightSpace(i));
            drawDepth(depthShader_);
        }
    }
    glDisable(GL_POLYGON_OFFSET_FILL); // the cube pass writes gl_FragDepth itself

    if (isOn(lights.pointRadiance)) {
        cubeDepthShader_.use();
        cubeDepthShader_.setVec3("uLightPos", lights_.pointPosition);
        cubeDepthShader_.setFloat("uFarPlane", pointShadow_.farPlane());
        const auto faces = pointShadow_.faceMatrices(lights_.pointPosition);
        for (int face = 0; face < 6; ++face) {
            pointShadow_.beginFace(face);
            cubeDepthShader_.setMat4("uLightSpace", faces[static_cast<std::size_t>(face)]);
            drawDepth(cubeDepthShader_);
        }
    }
    glEnable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Cafe::drawDepth(const Shader& shader) const {
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (!items_[i].castsShadow) continue;
        shader.setMat4("uModel", frameModels_[i]);
        items_[i].mesh->draw();
    }
}

void Cafe::drawScene(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& eye,
                     const glm::vec4& clipPlane, const scene::FrameLights& lights, bool withMirror, int width,
                     int height) const {
    const Shader& s = sceneShader_;
    s.use();
    s.setMat4("uView", view);
    s.setMat4("uProjection", projection);
    s.setVec3("uViewPos", eye);
    s.setVec4("uClipPlane", clipPlane);
    s.setFloat("uNight", scene::ease(night_));
    s.setFloat("uExposure", lights.exposure);
    s.setBool("uShadows", shadows_);
    s.setVec3("uAmbientSky", lights.ambientSky);
    s.setVec3("uAmbientGround", lights.ambientGround);
    s.setVec3("uDirToLight", lights.dirToLight);
    s.setVec3("uDirRadiance", lights.dirRadiance);
    s.setMat4("uDirLightSpace", dirLightSpace_);
    s.setVec3("uPointPos", lights_.pointPosition);
    s.setVec3("uPointRadiance", lights.pointRadiance);
    s.setFloat("uPointFar", pointShadow_.farPlane());
    s.setVec3("uSpotRadiance", lights.spotRadiance);
    s.setFloat("uSpotCosInner", std::cos(glm::radians(cfg::kSpotInnerAngle)));
    s.setFloat("uSpotCosOuter", std::cos(glm::radians(cfg::kSpotOuterAngle)));
    for (int i = 0; i < kSpotCount; ++i) {
        const std::string index = "[" + std::to_string(i) + "]";
        s.setVec3(("uSpotPos" + index).c_str(), spotPosition(i));
        s.setVec3(("uSpotDir" + index).c_str(), -kUp);
        s.setMat4(("uSpotLightSpace" + index).c_str(), spotLightSpace(i));
    }
    dirShadow_.bindTexture(kDirShadowUnit);
    spotShadows_.bindTexture(kSpotShadowUnit);
    pointShadow_.bindTexture(kPointShadowUnit);

    // Opaque objects first, writing depth.
    std::vector<std::size_t> glassItems;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].material.kind == MaterialKind::glass) {
            glassItems.push_back(i);
            continue;
        }
        if (items_[i].doubleSided) glDisable(GL_CULL_FACE);
        drawItem(i, lights);
        if (items_[i].doubleSided) glEnable(GL_CULL_FACE);
    }

    if (withMirror) {
        mirrorShader_.use();
        mirrorShader_.setMat4("uView", view);
        mirrorShader_.setMat4("uProjection", projection);
        mirrorShader_.setMat4("uModel", mirrorModel_);
        mirrorShader_.setVec2("uViewportSize", glm::vec2(width, height));
        reflection_.bindTexture(kReflectionUnit);
        meshes_.plane.draw();
        s.use();
    }

    // Glass last: sorted far to near, blended over what is behind, without
    // writing depth. Each object is drawn twice - inner (back) faces, then
    // outer (front) faces - so a bottle shows both of its walls in order.
    // Premultiplied blending lets specular highlights stay bright.
    std::vector<glm::vec3> centres;
    centres.reserve(glassItems.size());
    for (const std::size_t i : glassItems) centres.emplace_back(frameModels_[i][3]);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (const std::size_t k : scene::backToFront(centres, eye)) {
        glCullFace(GL_FRONT);
        drawItem(glassItems[k], lights);
        glCullFace(GL_BACK);
        drawItem(glassItems[k], lights);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Cafe::drawItem(std::size_t index, const scene::FrameLights& lights) const {
    const DrawItem& item = items_[index];
    const glm::mat4& model = frameModels_[index];
    const Material& material = item.material;
    const Shader& s = sceneShader_;
    s.setMat4("uModel", model);
    // Normals need the inverse transpose (non-uniform scales are everywhere here).
    s.setMat3("uNormalMatrix", glm::transpose(glm::inverse(glm::mat3(model))));
    s.setInt("uKind", static_cast<int>(material.kind));
    s.setVec3("uColor", material.color);
    s.setFloat("uSpecular", material.specular);
    s.setFloat("uShininess", material.shininess);
    s.setFloat("uAlpha", material.alpha);
    s.setFloat("uPatternScale", material.patternScale);
    // Bulbs glow with the current radiance of their light (dark when it is off).
    const glm::vec3 emission = item.glow == Glow::pointLamp ? lights.pointRadiance
                               : item.glow == Glow::spots   ? lights.spotRadiance
                                                            : glm::vec3(0.0f);
    s.setVec3("uEmission", emission * 0.6f);
    item.mesh->draw();
}
