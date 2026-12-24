#version 150

in vec4 fs_Col;
in vec2 fs_UV;
in float fs_Anim;

out vec4 out_Col;

void main() {
    vec2 p = fs_UV * 2.0 - 1.0;
    float a = fs_Col.a;
    if(fs_Anim < 1.5) {
        float core = 1.0 - smoothstep(0.08, 0.58, abs(p.x));
        float tip = smoothstep(-1.0, -0.55, p.y) * (1.0 - smoothstep(0.72, 1.0, p.y));
        a *= core * tip;
    } else {
        float r = length(p);
        float flake = smoothstep(1.0, 0.2, r);
        flake += (1.0 - smoothstep(0.03, 0.12, abs(p.x))) * (1.0 - smoothstep(0.0, 0.92, abs(p.y)));
        flake += (1.0 - smoothstep(0.03, 0.12, abs(p.y))) * (1.0 - smoothstep(0.0, 0.92, abs(p.x)));
        a *= clamp(flake, 0.0, 1.0);
    }
    if(a < 0.01) {
        discard;
    }
    out_Col = vec4(fs_Col.rgb, a);
}
