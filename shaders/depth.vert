#version 330 core
// Shadow pass for the sun/moon (orthographic) and the spotlights (perspective).

layout(location = 0) in vec3 aPosition;

uniform mat4 uModel;
uniform mat4 uLightSpace; // light projection * light view

void main() {
    gl_Position = uLightSpace * uModel * vec4(aPosition, 1.0);
}
