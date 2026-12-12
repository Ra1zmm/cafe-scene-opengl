#pragma once

#include <glad/glad.h>

// Off-screen colour + depth framebuffer the mirror's reflection is rendered
// into. It always has the size of the window, so the mirror can look it up
// with its own screen position (gl_FragCoord / viewport size).
class ReflectionTarget {
public:
    ReflectionTarget();
    ~ReflectionTarget();

    ReflectionTarget(const ReflectionTarget&) = delete;
    ReflectionTarget& operator=(const ReflectionTarget&) = delete;
    ReflectionTarget(ReflectionTarget&&) = delete;
    ReflectionTarget& operator=(ReflectionTarget&&) = delete;

    // Reallocate the attachments when the window size changed, then bind the FBO.
    void bind(int width, int height);
    void bindTexture(int unit) const;

private:
    GLuint fbo_ = 0;
    GLuint color_ = 0;
    GLuint depth_ = 0;
    int width_ = 0;
    int height_ = 0;
};
