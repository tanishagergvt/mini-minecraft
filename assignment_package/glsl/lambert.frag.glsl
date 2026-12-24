#version 150
// ^ Change this to version 130 if you have compatibility issues

// This is a fragment shader. If you've opened this file first, please
// open and read lambert.vert.glsl before reading on.
// Unlike the vertex shader, the fragment shader actually does compute
// the shading of geometry. For every pixel in your program's output
// screen, the fragment shader is run for every bit of geometry that
// particular pixel overlaps. By implicitly interpolating the position
// data passed into the fragment shader by the vertex shader, the fragment shader
// can compute what color to apply to its pixel based on things like vertex
// position, light position, and vertex color.

uniform vec4 u_Color; // The color with which to render this instance of geometry.
uniform sampler2D u_Texture; // bound later
uniform float u_Time;        // seconds since start (used later)
uniform sampler2D u_ShadowMap; 

// These are the interpolated values out of the rasterizer, so you can't know
// their specific values without knowing the vertices that contributed to them
in vec4 fs_Pos;
in vec4 fs_Nor;
in vec4 fs_LightVec;
in vec4 fs_Col;
in vec2 fs_UV; // passed through, not used yet
in float fs_Anim; // passed through, not used yet
in vec4 fs_WorldPos;
in vec4 fs_PosLightSpace; // for vertex shader
in vec4 fs_ClipPos;

// fog color matches the sky
const vec3 FOG_COLOR = vec3(0.37, 0.74, 1.0);

// start and end distances for the fog
// before START = no fog, after END = fully fogged out
const float FOG_START = 150.0;
const float FOG_END   = 200.0;

out vec4 out_Col; // This is the final output color that you will see on your
// screen for the pixel that is currently being processed.

float shadowFactor(vec4 fragPosLightSpace, float bias) {
    // perspective divide, goes from clip space to ndc (-1 to 1)
    // w is always 1 for ortho so this doesnt really do anything
    // but its needed for correctness if we ever swap to a perspective light
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;

    // remap from -1,1 to 0,1 so we can use it as a uv into the shadow map
    projCoords = projCoords * 0.5 + 0.5;

    // outside the light frustum = assume its lit, dont shadow it
    if (projCoords.z > 1.0) return 1.0;
    if (projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0) return 1.0;

    // depth of this fragment from the lights perspective
    float currentDepth = projCoords.z;

    // pcf - sample a 3x3 grid around this texel instead of just one sample
    // each sample is 0 (shadowed) or 1 (lit), average them for soft edges
    float shadow = 0.0;
    vec2 texelSize = 1.0 / vec2(textureSize(u_ShadowMap, 0)); // size of one texel in uv space
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            // read what depth the light saw at this spot
            float closestDepth = texture(u_ShadowMap,
                                  projCoords.xy + vec2(x, y) * texelSize).r;
            // are we further than what the light saw? then we're blocked
            shadow += (currentDepth - bias > closestDepth) ? 0.0 : 1.0;
        }
    }
    // average all 9 samples, edges will be between 0 and 1 = soft shadows
    return shadow / 9.0;
}

float fogFactor(vec4 fragPos) {
    // perspective divide to get ndc coords
    // then z is depth in [-1, 1] range
    vec3 ndc = fragPos.xyz / fragPos.w;

    // remap z from [-1,1] to [0,1] so its easier to work with
    float depth = ndc.z * 0.5 + 0.5;

    // linearize the depth so fog increases evenly with distance
    // without this fog ramps up weirdly fast near the far plane
    float linearDepth = (2.0 * 0.1 * 1000.0) /
                        (1000.0 + 0.1 - depth * (1000.0 - 0.1));

    // smoothstep goes from 0 (no fog) to 1 (full fog) between start and end
    return smoothstep(FOG_START, FOG_END, linearDepth);
}

void main() {
    vec4 diffuseColor = texture(u_Texture, fs_UV);
    if (diffuseColor.a < 0.5) discard;

    vec3 toLight = normalize(vec3(0.4, 1.0, 0.3));
    float diffuseTerm = max(dot(normalize(fs_Nor.xyz), toLight), 0.0);

    // steeper surfaces need more bias or they get shadow acne
    // but too much bias makes shadows float off the ground (peter panning)
    float bias = max(0.005 * (1.0 - dot(normalize(fs_Nor.xyz), toLight)), 0.001);

    // 1.0 = fully lit, 0.0 = fully shadowed
    float shadow = shadowFactor(fs_PosLightSpace, bias);

    // ambient so nothing is pitch black even in full shadow
    float ambientTerm = 0.2;

    // shadow only blocks diffuse, ambient always gets through
    float lightIntensity = shadow * diffuseTerm + ambientTerm;

    vec3 shadedColor = diffuseColor.rgb * lightIntensity;

    // Warm emissive accent for mushroom whites. Giant red mushroom white blocks
    // are tagged directly; tiny red mushrooms glow only on their pale texels.
    vec3 warmGlow = vec3(1.0, 0.68, 0.34);
    float whiteTexel = smoothstep(0.58, 0.82, diffuseColor.r)
                     * smoothstep(0.48, 0.74, diffuseColor.g)
                     * (1.0 - smoothstep(0.46, 0.72, diffuseColor.r - diffuseColor.b));
    float giantWhiteGlow = step(1.5, fs_Col.a) * (1.0 - step(2.5, fs_Col.a));
    float babyWhiteGlow = step(2.5, fs_Col.a) * whiteTexel;
    shadedColor += warmGlow * (0.58 * giantWhiteGlow + 0.48 * babyWhiteGlow);

    // mix final shaded color with fog color based on depth
    // fog = 0.0 → no fog, fog = 1.0 → fully fogged out (sky color)
    float fog = fogFactor(fs_ClipPos);
    shadedColor = mix(shadedColor, FOG_COLOR, fog);

    // Compute final shaded color
    out_Col = vec4(shadedColor, diffuseColor.a);
}
