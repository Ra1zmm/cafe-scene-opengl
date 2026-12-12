#version 330 core
// Every visible object of the cafe (opaque and glass) goes through this pair.

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;

uniform mat4 uModel;
uniform mat3 uNormalMatrix; // inverse transpose of the model's 3x3
uniform mat4 uView;
uniform mat4 uProjection;
uniform vec4 uClipPlane;    // mirror pass: keep what lies in front of the mirror

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorldPos = world.xyz;
    vNormal = uNormalMatrix * aNormal;
    vUV = aUV;
    gl_ClipDistance[0] = dot(world, uClipPlane); // only active while GL_CLIP_DISTANCE0 is enabled
    gl_Position = uProjection * uView * world;
}
