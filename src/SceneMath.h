#pragma once

// Pure scene maths (no OpenGL), shared by the renderer and the self-test.

#include <glm/glm.hpp>

#include <cstddef>
#include <vector>

namespace scene {

// Reflection through the plane dot(n, x) + d = 0, n = plane.xyz (unit length).
// Used to render the scene from the mirror's virtual camera.
glm::mat4 reflectionMatrix(const glm::vec4& plane);

// Rotation by `angleDeg` around the vertical axis through `pivot` (door hinge).
glm::mat4 rotateAroundVertical(const glm::vec3& pivot, float angleDeg);

// Unit vector pointing towards a light at the given azimuth (around +Y,
// 0 = +Z, 90 = +X) and elevation above the horizon, both in degrees.
glm::vec3 directionFromAngles(float azimuthDeg, float elevationDeg);

// Moves `current` towards `target` by at most `maxStep` (no overshoot).
float stepTowards(float current, float target, float maxStep);

// Ease-in/ease-out of t in [0, 1] (smoothstep).
float ease(float t);

// Indices of `centres` from farthest to nearest to `eye`: the painter's order
// transparent objects must be blended in.
std::vector<std::size_t> backToFront(const std::vector<glm::vec3>& centres, const glm::vec3& eye);

// What the user controls.
struct LightSettings {
    float sunAzimuth;
    float sunElevation;
    float sunIntensity;
    bool sunOn;
    glm::vec3 pointPosition;
    float pointIntensity;
    bool pointOn;
    glm::vec3 spotOffset; // shared by the three pendant lamps
    float spotIntensity;
    bool spotsOn;
};

LightSettings defaultLights();

// What the shader receives for one frame (linear RGB radiance).
struct FrameLights {
    glm::vec3 dirToLight;
    glm::vec3 dirRadiance;
    glm::vec3 ambientSky;
    glm::vec3 ambientGround;
    glm::vec3 pointRadiance;
    glm::vec3 spotRadiance;
    float exposure;
};

// Blends the day and night lighting: night = 0 is full day, 1 is full night.
FrameLights computeFrameLights(const LightSettings& settings, float night);

} // namespace scene
