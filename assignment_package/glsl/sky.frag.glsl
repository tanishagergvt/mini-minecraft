#version 150

uniform mat4 u_ViewProjInv;
uniform vec3 u_CameraPos;
uniform vec3 u_SunDir;
uniform vec3 u_SunColor;
uniform vec3 u_SkyZenith;
uniform vec3 u_SkyHorizon;
uniform float u_RainIntensity;
uniform float u_SnowIntensity;

in vec2 fs_UV;

out vec4 out_Col;

vec3 rayDirFromUV(vec2 uv) {
    vec2 ndc = uv * 2.0 - 1.0;
    vec4 farPoint = u_ViewProjInv * vec4(ndc, 1.0, 1.0);
    farPoint.xyz /= farPoint.w;
    return normalize(farPoint.xyz - u_CameraPos);
}

void main() {
    vec3 rayDir = rayDirFromUV(fs_UV);
    float heightT = clamp(rayDir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 sky = mix(u_SkyHorizon, u_SkyZenith, pow(heightT, 0.72));

    float sunDot = max(dot(rayDir, normalize(u_SunDir)), 0.0);
    float horizonSun = 1.0 - smoothstep(0.08, 0.45, abs(u_SunDir.y));
    float sunAbove = smoothstep(-0.12, 0.06, u_SunDir.y);
    float duskAway = horizonSun * (1.0 - smoothstep(0.0, 0.35, sunDot));
    float glow = pow(sunDot, mix(12.0, 48.0, 1.0 - horizonSun)) * sunAbove;
    float disk = smoothstep(0.997, 1.0, sunDot) * sunAbove;
    float night = 1.0 - smoothstep(-0.30, 0.0, u_SunDir.y);
    float starSeed = fract(sin(dot(floor(rayDir.xz * 420.0), vec2(12.9898, 78.233))) * 43758.5453);
    float stars = step(0.9975, starSeed) * smoothstep(0.12, 0.75, rayDir.y) * night;

    sky = mix(sky, vec3(0.18, 0.15, 0.25), duskAway * 0.55);
    sky += u_SunColor * glow * mix(0.35, 1.15, horizonSun);
    sky = mix(sky, u_SunColor * 1.35, disk);
    sky += vec3(stars);
    sky = mix(sky, mix(vec3(0.35, 0.39, 0.43), vec3(0.55, 0.58, 0.61), heightT), u_RainIntensity * 0.82);
    sky = mix(sky, mix(vec3(0.66, 0.71, 0.78), vec3(0.88, 0.92, 0.96), heightT), u_SnowIntensity * 0.76);

    out_Col = vec4(sky, 1.0);
}
