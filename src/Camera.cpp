#include "Camera.h"

#include "Config.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

glm::vec3 clampToRoom(const glm::vec3& p) {
    return {std::clamp(p.x, cfg::kRoomMinX + cfg::kCameraMargin, cfg::kRoomMaxX - cfg::kCameraMargin),
            std::clamp(p.y, cfg::kCameraMargin, cfg::kRoomHeight - cfg::kCameraMargin),
            std::clamp(p.z, cfg::kRoomMinZ + cfg::kCameraMargin, cfg::kRoomMaxZ - cfg::kCameraMargin)};
}

} // namespace

Camera::Camera() { reset(); }

void Camera::reset() {
    set(cfg::kCameraStart, cfg::kCameraStartYaw, cfg::kCameraStartPitch);
    fov_ = cfg::kFovDefault;
}

void Camera::set(const glm::vec3& position, float yawDeg, float pitchDeg) {
    position_ = clampToRoom(position);
    yaw_ = yawDeg;
    pitch_ = std::clamp(pitchDeg, -cfg::kPitchLimit, cfg::kPitchLimit);
}

void Camera::look(float deltaYawDeg, float deltaPitchDeg) {
    yaw_ = std::fmod(yaw_ + deltaYawDeg, 360.0f);
    pitch_ = std::clamp(pitch_ + deltaPitchDeg, -cfg::kPitchLimit, cfg::kPitchLimit);
}

void Camera::move(const glm::vec3& localDelta) {
    const float yaw = glm::radians(yaw_);
    const glm::vec3 flatForward{std::sin(yaw), 0.0f, -std::cos(yaw)};
    const glm::vec3 right{std::cos(yaw), 0.0f, std::sin(yaw)}; // cross(flatForward, up)
    position_ = clampToRoom(position_ + right * localDelta.x + glm::vec3(0, localDelta.y, 0) +
                            flatForward * localDelta.z);
}

void Camera::zoom(float deltaFovDeg) { setFov(fov_ + deltaFovDeg); }

void Camera::setFov(float fovDeg) { fov_ = std::clamp(fovDeg, cfg::kFovMin, cfg::kFovMax); }

// Spherical -> Cartesian: yaw around +Y (0 = -Z), pitch above the horizon.
glm::vec3 Camera::forward() const {
    const float yaw = glm::radians(yaw_);
    const float pitch = glm::radians(pitch_);
    return {std::cos(pitch) * std::sin(yaw), std::sin(pitch), -std::cos(pitch) * std::cos(yaw)};
}

// View matrix = inverse of the camera's world transform (lookAt builds it).
glm::mat4 Camera::viewMatrix() const {
    return glm::lookAt(position_, position_ + forward(), glm::vec3(0.0f, 1.0f, 0.0f));
}

// Perspective projection: vertical FOV, framebuffer aspect ratio, near/far planes.
glm::mat4 Camera::projectionMatrix(float aspect) const {
    return glm::perspective(glm::radians(fov_), aspect, cfg::kNearPlane, cfg::kFarPlane);
}
