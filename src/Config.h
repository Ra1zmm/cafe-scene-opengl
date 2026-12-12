#pragma once

// All tunable constants of the cafe scene in one place. Units: metres,
// degrees, seconds. +Y is up, the street is on the +Z side of the room.

#include <glm/glm.hpp>

#include <array>

namespace cfg {

// ---- Window ------------------------------------------------------------------
inline constexpr int kWindowWidth = 1280;
inline constexpr int kWindowHeight = 720;
inline constexpr int kMsaaSamples = 4;
inline constexpr const char* kWindowTitle = "Cafe 3D - OpenGL 3.3";
inline constexpr float kMaxFrameDelta = 0.1f; // clamp after stalls

// ---- Room (interior faces of the walls) ------------------------------------
inline constexpr float kRoomMinX = -6.0f;
inline constexpr float kRoomMaxX = 6.0f;
inline constexpr float kRoomMinZ = -5.0f;
inline constexpr float kRoomMaxZ = 5.0f;
inline constexpr float kRoomHeight = 3.4f;

// ---- Camera (first-person, perspective) -------------------------------------
inline const glm::vec3 kCameraStart{4.9f, 1.65f, 4.3f};
inline constexpr float kCameraStartYaw = -55.0f;  // 0 looks along -Z, positive turns right
inline constexpr float kCameraStartPitch = -8.0f;
inline constexpr float kFovDefault = 65.0f;       // vertical field of view
inline constexpr float kFovMin = 25.0f;
inline constexpr float kFovMax = 95.0f;
inline constexpr float kNearPlane = 0.05f;
inline constexpr float kFarPlane = 60.0f;
inline constexpr float kPitchLimit = 85.0f;
inline constexpr float kCameraMargin = 0.25f;     // keep the eye this far from walls
inline constexpr float kMoveSpeed = 2.2f;         // m/s, x kFastFactor with Shift
inline constexpr float kFastFactor = 2.5f;
inline constexpr float kMouseSensitivity = 0.15f; // degrees per pixel
inline constexpr float kKeyLookSpeed = 75.0f;     // degrees per second (arrow keys)
inline constexpr float kScrollFovStep = 3.0f;     // degrees per wheel notch

// ---- Animated objects ---------------------------------------------------------
inline const glm::vec3 kDoorHinge{2.0f, 0.0f, 5.05f};
inline constexpr float kDoorMaxAngle = 95.0f;     // opens inwards
inline constexpr float kDoorDuration = 1.2f;      // seconds for a full swing
inline constexpr float kDayNightDuration = 1.5f;  // seconds for a full transition

// ---- Mirror (left wall): plane dot(n, x) + d = 0 ------------------------------
inline const glm::vec4 kMirrorPlane{1.0f, 0.0f, 0.0f, 5.985f}; // x = -5.985, facing +X
inline const glm::vec3 kMirrorCentre{-5.985f, 1.65f, -1.0f};
inline constexpr float kMirrorHeight = 1.8f;
inline constexpr float kMirrorWidth = 4.0f;

// ---- Furniture anchors shared by geometry and lights ------------------------
inline const std::array<glm::vec2, 3> kTables{{{-3.7f, 2.6f}, {-1.0f, 2.6f}, {-3.6f, -1.6f}}}; // (x, z)
inline constexpr float kSpotHeight = 2.5f;        // pendant shade rim = spotlight position

// ---- Lights -------------------------------------------------------------------
// Directional: sun by day, moon by night (same direction, other colour).
inline constexpr float kSunAzimuth = -25.0f;      // around +Y, 0 = from the street (+Z)
inline constexpr float kSunElevation = 32.0f;
inline constexpr float kSunIntensity = 3.6f;
inline constexpr float kMinElevation = 5.0f;
inline constexpr float kMaxElevation = 85.0f;
inline const glm::vec3 kSunColor{1.0f, 0.92f, 0.80f};   // linear RGB
inline const glm::vec3 kMoonColor{0.55f, 0.65f, 1.0f};
inline constexpr float kMoonScale = 0.12f;              // moon = 12 % of the sun

// Point light: globe lamp in the middle of the room.
inline const glm::vec3 kPointStart{0.6f, 2.75f, 0.6f};
inline constexpr float kPointIntensity = 1.6f;
inline const glm::vec3 kLampColor{1.0f, 0.72f, 0.42f};  // warm tungsten

// Spotlights: one pendant lamp above each table, pointing down.
inline constexpr float kSpotIntensity = 4.0f;
inline constexpr float kSpotInnerAngle = 22.0f;   // full intensity inside
inline constexpr float kSpotOuterAngle = 36.0f;   // zero outside
inline const glm::vec3 kSpotColor{1.0f, 0.82f, 0.58f};
inline constexpr float kSpotMaxOffset = 1.5f;     // how far the pendants can slide

// Interior lamps are dimmed by day (daylight dominates) and full at night.
inline constexpr float kLampDayScale = 0.3f;
inline const glm::vec3 kDayAmbientSky{0.17f, 0.19f, 0.22f};
inline const glm::vec3 kDayAmbientGround{0.10f, 0.09f, 0.08f};
inline const glm::vec3 kNightAmbientSky{0.030f, 0.035f, 0.050f};
inline const glm::vec3 kNightAmbientGround{0.020f, 0.018f, 0.015f};
inline constexpr float kDayExposure = 1.0f;
inline constexpr float kNightExposure = 0.9f;

inline constexpr float kIntensityStep = 1.15f;    // x per key press
inline constexpr float kMinIntensity = 0.05f;
inline constexpr float kMaxIntensity = 12.0f;
inline constexpr float kLightMoveSpeed = 1.5f;    // m/s
inline constexpr float kLightTurnSpeed = 40.0f;   // deg/s for the sun

// ---- Shadows ------------------------------------------------------------------
inline constexpr int kDirShadowSize = 2048;
inline constexpr int kSpotShadowSize = 1024;
inline constexpr int kPointShadowSize = 1024;
inline const glm::vec3 kDirShadowCentre{0.0f, 1.5f, 1.0f};
inline constexpr float kDirShadowHalfExtent = 11.0f;  // orthographic box half size
inline constexpr float kDirShadowDistance = 20.0f;
inline constexpr float kPointShadowNear = 0.05f;
inline constexpr float kPointShadowFar = 20.0f;
inline constexpr float kSpotShadowNear = 0.05f;
inline constexpr float kSpotShadowFar = 8.0f;

} // namespace cfg
