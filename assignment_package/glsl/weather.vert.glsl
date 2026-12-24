#version 150

uniform mat4 u_ViewProj;

in vec4 vs_Pos;
in vec4 vs_Col;
in vec2 vs_UV;
in float vs_Anim;

out vec4 fs_Col;
out vec2 fs_UV;
out float fs_Anim;

void main() {
    fs_Col = vs_Col;
    fs_UV = vs_UV;
    fs_Anim = vs_Anim;
    gl_Position = u_ViewProj * vs_Pos;
}
