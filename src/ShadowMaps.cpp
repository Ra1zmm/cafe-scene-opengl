#include "ShadowMaps.h"

#include <glm/gtc/matrix_transform.hpp>

#include <stdexcept>
#include <string>

namespace {

// Depth-compare mode: sampling with a *Shadow sampler returns the fraction of
// the 2x2 nearest texels that pass the test (LINEAR filtering interpolates
// comparison results, not depths) - free 2x2 PCF in hardware.
void setShadowSampling(GLenum target) {
    glTexParameteri(target, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(target, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}

void checkFramebuffer(const char* what) {
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE) throw std::runtime_error(std::string(what) + " framebuffer is incomplete");
}

} // namespace

// ---- DepthMapArray -----------------------------------------------------------

DepthMapArray::DepthMapArray(int size, int layers) : size_(size) {
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, size, size, layers, 0, GL_DEPTH_COMPONENT, GL_FLOAT,
                 nullptr);
    setShadowSampling(GL_TEXTURE_2D_ARRAY);
    // Outside the light's frustum: depth 1.0, i.e. never in shadow.
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, border);

    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, texture_, 0, 0);
    glDrawBuffer(GL_NONE); // depth only
    glReadBuffer(GL_NONE);
    try {
        checkFramebuffer("Shadow map");
    } catch (...) {
        glDeleteFramebuffers(1, &fbo_);
        glDeleteTextures(1, &texture_);
        throw;
    }
}

DepthMapArray::~DepthMapArray() {
    glDeleteFramebuffers(1, &fbo_);
    glDeleteTextures(1, &texture_);
}

void DepthMapArray::begin(int layer) const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, texture_, 0, layer);
    glViewport(0, 0, size_, size_);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void DepthMapArray::bindTexture(int unit) const {
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_);
}

// ---- CubeDepthMap ------------------------------------------------------------

CubeDepthMap::CubeDepthMap(int size, float nearPlane, float farPlane) : size_(size), near_(nearPlane), far_(farPlane) {
    glGenTextures(1, &cubeMap_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubeMap_);
    for (int face = 0; face < 6; ++face) {
        glTexImage2D(static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), 0, GL_DEPTH_COMPONENT24, size_, size_,
                     0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    }
    setShadowSampling(GL_TEXTURE_CUBE_MAP);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_CUBE_MAP_POSITIVE_X, cubeMap_, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    try {
        checkFramebuffer("Cube shadow map");
    } catch (...) {
        glDeleteFramebuffers(1, &fbo_);
        glDeleteTextures(1, &cubeMap_);
        throw;
    }
}

CubeDepthMap::~CubeDepthMap() {
    glDeleteFramebuffers(1, &fbo_);
    glDeleteTextures(1, &cubeMap_);
}

std::array<glm::mat4, 6> CubeDepthMap::faceMatrices(const glm::vec3& light) const {
    // 90-degree FOV and square aspect: the six frusta tile the full sphere.
    const glm::mat4 projection = glm::perspective(glm::radians(90.0f), 1.0f, near_, far_);
    // Directions/up vectors follow the cube-map face convention (face images
    // are addressed with t pointing down, hence the -Y "up" vectors).
    return {
        projection * glm::lookAt(light, light + glm::vec3(1, 0, 0), glm::vec3(0, -1, 0)),
        projection * glm::lookAt(light, light + glm::vec3(-1, 0, 0), glm::vec3(0, -1, 0)),
        projection * glm::lookAt(light, light + glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)),
        projection * glm::lookAt(light, light + glm::vec3(0, -1, 0), glm::vec3(0, 0, -1)),
        projection * glm::lookAt(light, light + glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)),
        projection * glm::lookAt(light, light + glm::vec3(0, 0, -1), glm::vec3(0, -1, 0)),
    };
}

void CubeDepthMap::beginFace(int face) const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                           static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), cubeMap_, 0);
    glViewport(0, 0, size_, size_);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void CubeDepthMap::bindTexture(int unit) const {
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubeMap_);
}
