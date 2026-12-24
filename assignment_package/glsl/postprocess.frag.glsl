#version 150

uniform int u_InWater;
uniform int u_InLava;
uniform float u_RainIntensity;
uniform float u_SnowIntensity;
uniform float u_Time;
uniform vec2 u_Resolution;

in vec2 fs_UV;

out vec4 out_Col;

float hash2(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

float streak(vec2 uv, vec2 center, float width, float height) {
    vec2 p = abs(uv - center);
    float x = 1.0 - smoothstep(width * 0.35, width, p.x);
    float y = 1.0 - smoothstep(height * 0.15, height, p.y);
    return x * y;
}

void main() {
    vec4 weather = vec4(0.0);
    float weatherAmount = max(u_RainIntensity, u_SnowIntensity);
    if(weatherAmount > 0.01) {
        float accum = 0.0;
        for(int i = 0; i < 18; ++i) {
            vec2 seed = vec2(float(i) * 19.37, float(i) * 7.91);
            float phase = fract(u_Time * mix(0.42, 0.86, hash2(seed)) + hash2(seed + 2.0));
            vec2 center = vec2(hash2(seed + floor(u_Time * 0.3)), phase);
            float rainLine = streak(fs_UV, center, 0.0025, 0.060) * u_RainIntensity;
            float snowDot = streak(fs_UV, center, 0.0065, 0.0065) * u_SnowIntensity;
            accum += max(rainLine, snowDot) * (1.0 - smoothstep(0.78, 1.0, phase));
        }
        vec3 rainColor = vec3(0.62, 0.76, 0.95);
        vec3 snowColor = vec3(0.93, 0.97, 1.0);
        vec3 wc = mix(rainColor, snowColor, smoothstep(0.05, 0.6, u_SnowIntensity));
        weather = vec4(wc, clamp(accum * (0.10 + weatherAmount * 0.26), 0.0, 0.22));
    }
    if (u_InWater == 1) {
        out_Col = vec4(0.05, 0.22, 0.95, 0.35) + weather * (1.0 - 0.35);
    } else if (u_InLava == 1) {
        out_Col = vec4(0.95, 0.18, 0.05, 0.45) + weather * (1.0 - 0.45);
    } else {
        out_Col = weather;
    }
}
