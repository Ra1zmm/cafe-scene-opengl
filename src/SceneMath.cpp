#include "SceneMath.h"

#include "Config.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace scene {

// x' = x - 2 (n.x + d) n, written as a 4x4 matrix (column-major in GLM):
// upper 3x3 = I - 2 n n^T, translation = -2 d n. Its determinant is -1, so
// it flips triangle winding (the renderer swaps glFrontFace while using it).
glm::mat4 reflectionMatrix(const glm::vec4& plane) {
    const glm::vec3 n{plane};
    const float d = plane.w;
    glm::mat4 m{1.0f};
    for (int col = 0; col < 3; ++col) {
        for (int row = 0; row < 3; ++row) m[col][row] -= 2.0f * n[row] * n[col];
    }
    m[3] = glm::vec4(-2.0f * d * n, 1.0f);
    return m;
}

glm::mat4 rotateAroundVertical(const glm::vec3& pivot, float angleDeg) {
    return glm::translate(glm::mat4(1.0f), pivot) *
           glm::rotate(glm::mat4(1.0f), glm::radians(angleDeg), glm::vec3(0.0f, 1.0f, 0.0f)) *
           glm::translate(glm::mat4(1.0f), -pivot);
}

glm::vec3 directionFromAngles(float azimuthDeg, float elevationDeg) {
    const float az = glm::radians(azimuthDeg);
    const float el = glm::radians(elevationDeg);
    return {std::cos(el) * std::sin(az), std::sin(el), std::cos(el) * std::cos(az)};
}

float stepTowards(float current, float target, float maxStep) {
    if (std::fabs(target - current) <= maxStep) return target;
    return current + (target > current ? maxStep : -maxStep);
}

float ease(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

std::vector<std::size_t> backToFront(const std::vector<glm::vec3>& centres, const glm::vec3& eye) {
    std::vector<float> distance2(centres.size());
    for (std::size_t i = 0; i < centres.size(); ++i) {
        const glm::vec3 d = centres[i] - eye;
        distance2[i] = glm::dot(d, d);
    }
    std::vector<std::size_t> order(centres.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) { return distance2[a] > distance2[b]; });
    return order;
}

LightSettings defaultLights() {
    return {cfg::kSunAzimuth,  cfg::kSunElevation,    cfg::kSunIntensity,  true,
            cfg::kPointStart,  cfg::kPointIntensity,  true,
            glm::vec3(0.0f),   cfg::kSpotIntensity,   true};
}

FrameLights computeFrameLights(const LightSettings& s, float night) {
    night = std::clamp(night, 0.0f, 1.0f);
    const glm::vec3 off{0.0f};
    const glm::vec3 sky = glm::mix(cfg::kSunColor, cfg::kMoonColor * cfg::kMoonScale, night) * s.sunIntensity;
    const float lampScale = glm::mix(cfg::kLampDayScale, 1.0f, night);

    FrameLights f{};
    f.dirToLight = directionFromAngles(s.sunAzimuth, s.sunElevation);
    f.dirRadiance = s.sunOn ? sky : off;
    f.ambientSky = glm::mix(cfg::kDayAmbientSky, cfg::kNightAmbientSky, night);
    f.ambientGround = glm::mix(cfg::kDayAmbientGround, cfg::kNightAmbientGround, night);
    f.pointRadiance = s.pointOn ? cfg::kLampColor * (s.pointIntensity * lampScale) : off;
    f.spotRadiance = s.spotsOn ? cfg::kSpotColor * (s.spotIntensity * lampScale) : off;
    f.exposure = glm::mix(cfg::kDayExposure, cfg::kNightExposure, night);
    return f;
}

} // namespace scene
