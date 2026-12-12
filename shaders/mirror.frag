#version 330 core
// Planar reflection: the reflection texture was rendered from the camera
// mirrored in the mirror plane, with the same projection and size as the
// screen. So the reflected colour for this pixel sits at this pixel's own
// screen position - no flip, no extra matrix.

uniform sampler2D uReflection;
uniform vec2 uViewportSize;

out vec4 fragColor;

void main() {
    vec3 reflected = texture(uReflection, gl_FragCoord.xy / uViewportSize).rgb;
    fragColor = vec4(reflected * vec3(0.90, 0.93, 0.95) + vec3(0.012), 1.0); // silvered glass: slight tint and loss
}
