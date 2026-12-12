#pragma once

#include "Mesh.h"
#include "ReflectionTarget.h"
#include "SceneMath.h"
#include "Shader.h"
#include "ShadowMaps.h"

#include <glm/glm.hpp>

#include <filesystem>
#include <string>
#include <vector>

class Camera;

// Surface types; the fragment shader generates each pattern procedurally.
// Values must match the KIND_* constants in shaders/scene.frag.
enum class MaterialKind : int { plain = 0, wood, metal, fabric, tiles, plaster, chalk, glass, emissive, outdoor };

struct Material {
    MaterialKind kind = MaterialKind::plain;
    glm::vec3 color{1.0f};    // sRGB albedo (glass: tint)
    float specular = 0.2f;    // specular strength
    float shininess = 16.0f;  // Blinn-Phong exponent
    float alpha = 1.0f;       // glass opacity at normal incidence
    float patternScale = 1.0f;
};

// What an item moves with: its final model matrix is attachment * model.
enum class Attach { none, door, pointLamp, pointCord, spots };
// Which light makes an emissive item (a bulb) glow.
enum class Glow { none, pointLamp, spots };

struct DrawItem {
    const Mesh* mesh = nullptr;
    glm::mat4 model{1.0f};
    Material material;
    Attach attach = Attach::none;
    Glow glow = Glow::none;
    bool castsShadow = true;
    bool doubleSided = false;
};

enum class LightId { directional, point, spots };

// The cafe: geometry, lights, animation state and the multi-pass renderer
// (shadow maps -> mirror reflection -> main view with blended glass).
class Cafe {
public:
    explicit Cafe(const std::filesystem::path& root);

    void update(float dt);
    void render(const Camera& camera, int width, int height);

    void toggleNight();
    void toggleDoor();
    void toggleShadows() { shadows_ = !shadows_; }
    void setNightImmediately(bool night);
    void setDoorImmediately(bool open);

    void selectLight(LightId id) { selected_ = id; }
    void scaleSelectedIntensity(float factor);
    void toggleSelectedLight();
    // input: x = left/right, y = down/up, z = back/forward, each in [-1, 1].
    // The sun turns (azimuth/elevation) instead of moving.
    void moveSelectedLight(const glm::vec3& input, float dt);

    scene::LightSettings& lights() { return lights_; }
    std::string statusText() const;

private:
    struct Meshes {
        Mesh cube, plane, sphere, cylinder, cone, coneCapped, prism, donut, ring, handle;
    };

    void build();
    glm::mat4 attachment(Attach attach) const;
    glm::vec3 spotPosition(int index) const;
    glm::mat4 spotLightSpace(int index) const;
    void renderShadows(const scene::FrameLights& lights);
    void drawDepth(const Shader& shader) const;
    void drawScene(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& eye,
                   const glm::vec4& clipPlane, const scene::FrameLights& lights, bool withMirror, int width,
                   int height) const;
    void drawItem(std::size_t index, const scene::FrameLights& lights) const;

    Shader sceneShader_;
    Shader mirrorShader_;
    Shader depthShader_;
    Shader cubeDepthShader_;
    Meshes meshes_;
    std::vector<DrawItem> items_;
    std::vector<glm::mat4> frameModels_; // final model matrices of the current frame
    glm::mat4 mirrorModel_{1.0f};

    DepthMapArray dirShadow_;
    DepthMapArray spotShadows_;
    CubeDepthMap pointShadow_;
    ReflectionTarget reflection_;
    glm::mat4 dirLightSpace_{1.0f};

    scene::LightSettings lights_;
    LightId selected_ = LightId::point;
    float night_ = 0.0f; // linear progress 0 (day) .. 1 (night), eased when used
    float nightTarget_ = 0.0f;
    float door_ = 0.0f;  // linear progress 0 (closed) .. 1 (open)
    float doorTarget_ = 0.0f;
    bool shadows_ = true;
};
