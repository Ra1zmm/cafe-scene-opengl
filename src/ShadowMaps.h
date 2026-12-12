#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <array>

// Layered 2D depth texture (GL_TEXTURE_2D_ARRAY) for lights with a single
// view: the directional sun/moon (orthographic) and the spotlights
// (perspective). Sampled in GLSL with sampler2DArrayShadow, i.e. hardware
// depth comparison; texels outside the map read as "lit".
class DepthMapArray {
public:
    DepthMapArray(int size, int layers);
    ~DepthMapArray();

    DepthMapArray(const DepthMapArray&) = delete;
    DepthMapArray& operator=(const DepthMapArray&) = delete;
    DepthMapArray(DepthMapArray&&) = delete;
    DepthMapArray& operator=(DepthMapArray&&) = delete;

    // Bind the FBO with `layer` as depth attachment, set viewport, clear depth.
    void begin(int layer) const;
    void bindTexture(int unit) const;

private:
    GLuint fbo_ = 0;
    GLuint texture_ = 0;
    int size_;
};

// Omnidirectional shadow map for the point light: a depth cube map rendered
// in six passes (one 90-degree perspective view per face). Each texel stores
// the *linear* light-to-occluder distance divided by the far plane.
class CubeDepthMap {
public:
    CubeDepthMap(int size, float nearPlane, float farPlane);
    ~CubeDepthMap();

    CubeDepthMap(const CubeDepthMap&) = delete;
    CubeDepthMap& operator=(const CubeDepthMap&) = delete;
    CubeDepthMap(CubeDepthMap&&) = delete;
    CubeDepthMap& operator=(CubeDepthMap&&) = delete;

    // projection * view for each cube face, in GL face order (+X, -X, +Y, -Y, +Z, -Z).
    std::array<glm::mat4, 6> faceMatrices(const glm::vec3& lightPosition) const;

    void beginFace(int face) const;
    void bindTexture(int unit) const;

    float farPlane() const { return far_; }

private:
    GLuint fbo_ = 0;
    GLuint cubeMap_ = 0;
    int size_;
    float near_;
    float far_;
};
