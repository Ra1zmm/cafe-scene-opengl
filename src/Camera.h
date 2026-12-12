#pragma once

#include <glm/glm.hpp>

// First-person perspective camera: position + yaw/pitch + vertical FOV.
// Yaw 0 looks along -Z, positive yaw turns right; pitch is limited to
// +-kPitchLimit so the view direction never becomes parallel to "up".
class Camera {
public:
    Camera();

    void reset();
    void set(const glm::vec3& position, float yawDeg, float pitchDeg);
    void look(float deltaYawDeg, float deltaPitchDeg);
    // Walk in the camera's frame: x = right, y = up, z = forward (metres).
    // Forward ignores pitch (walking, not flying); the eye stays inside the room.
    void move(const glm::vec3& localDelta);
    void zoom(float deltaFovDeg);
    void setFov(float fovDeg);

    glm::mat4 viewMatrix() const;
    glm::mat4 projectionMatrix(float aspect) const;

    glm::vec3 position() const { return position_; }
    glm::vec3 forward() const;
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    float fov() const { return fov_; }

private:
    glm::vec3 position_{0.0f};
    float yaw_ = 0.0f;
    float pitch_ = 0.0f;
    float fov_ = 0.0f;
};
