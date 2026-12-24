#version 150

in vec4 vs_Pos;
in vec4 vs_Nor;
in vec4 vs_Col;

out vec2 fs_UV;

void main() {
    // Derive texture coordinates from NDC position
    fs_UV = (vs_Pos.xy + vec2(1.0)) * 0.5;
    gl_Position = vs_Pos;
}
