#version 150

uniform mat4 u_LightSpaceMatrix; // light proj * view from computeLightSpaceMatrix()
uniform mat4 u_Model;            // just identity for terrain

in vec4 vs_Pos;

void main() {
    // transform vertex into the lights clip space
    // this decides which texel on the shadow map gets written
    gl_Position = u_LightSpaceMatrix * u_Model * vs_Pos;
}
