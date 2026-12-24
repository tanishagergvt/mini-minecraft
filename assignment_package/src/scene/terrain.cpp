#include "terrain.h"
#include <stdexcept>
#include <iostream>
#include <glm/gtc/noise.hpp>
#include <cmath>
#include <mutex>
#include <limits>
#include "blocktypeworker.h"
#include "vboworker.h"

namespace {

constexpr float kBasinDryThreshold = 0.001f;
constexpr float kBasinFloorThreshold = 0.82f;

bool isGiantMushroomBlock(BlockType t) {
    return t == MUSHROOM_RED_SPECK ||
           t == MUSHROOM_WHITE_SPOT ||
           t == MUSHROOM_WHITE_STEM ||
           t == MUSHROOM_BROWNSTEM ||
           t == MUSHROOM_BROWN;
}

bool canGiantMushroomReplace(BlockType t) {
    return t == EMPTY ||
           t == GRASS ||
           t == FLOWER_DANDELION ||
           t == FLOWER_DAISY ||
           t == FLOWER_PURPLE ||
           t == FLOWER_PINK ||
           t == FLOWER_FORGETMENOT ||
           t == ALGAE ||
           t == TINY_MUSHROOM_RED ||
           t == TINY_MUSHROOM_BROWN ||
           t == TALL_GRASS_SHORT ||
           t == TALL_GRASS_MED ||
           t == TALL_GRASS_TALL ||
           t == SHROOM_RED ||
           t == SHROOM_BROWN ||
           t == JUNGLE_HANGING;
}

float remapNoise01(float n) {
    // Convert Perlin noise from [-1, 1] to [0, 1] so it is easier to use for blending.
    return 0.5f * (n + 1.f);
}

float smoothInterp(float edge0, float edge1, float x) {
    // C++ version of GLSL smoothstep for softer biome transitions.
    float t = glm::clamp((x - edge0) / (edge1 - edge0), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

float columnRandom01(int x, int z) {
    unsigned int h = static_cast<unsigned int>(x) * 374761393u
                   + static_cast<unsigned int>(z) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h = h ^ (h >> 16);
    return static_cast<float>(h & 0x00ffffffu) / static_cast<float>(0x01000000u);
}

float fbm(glm::vec2 p, int octaves, float persistence) {
    // Fractal Brownian motion: stack several Perlin octaves to get richer terrain shapes.
    float total = 0.f;
    float amplitude = 1.f;
    float frequency = 1.f;
    float norm = 0.f;

    for(int i = 0; i < octaves; ++i) {
        total += amplitude * glm::perlin(p * frequency);
        norm += amplitude;
        amplitude *= persistence;
        frequency *= 2.f;
    }

    return total / norm;
}

float fbm3D(glm::vec3 p, int octaves, float persistence) {
    float total = 0.f;
    float amplitude = 1.f;
    float frequency = 1.f;
    float norm = 0.f;

    for(int i = 0; i < octaves; ++i) {
        total += amplitude * glm::perlin(p * frequency);
        norm += amplitude;
        amplitude *= persistence;
        frequency *= 2.f;
    }

    return total / norm;
}

struct RiverInfo {
    float channel;
    float valley;
    float bank;
    float edgeDistance;
};

float maskFromDistance(float d, float width, float power) {
    float mask = 1.f - smoothInterp(width * 0.35f, width, d);
    return std::pow(glm::clamp(mask, 0.f, 1.f), power);
}

float alpineRiverSuppression(glm::vec2 p) {
    float broad = 0.5f + 0.5f * glm::perlin(p / 240.f);
    float base = 0.5f + 0.5f * glm::perlin((p + glm::vec2(41.f, -23.f)) / 72.f);
    float biome = 0.5f + 0.5f * glm::perlin((p + glm::vec2(211.f, -87.f)) / 320.f);
    biome += 0.20f * glm::perlin((p + glm::vec2(-53.f, 129.f)) / 140.f);
    biome += 0.06f * glm::perlin((p + glm::vec2(-171.f, 63.f)) / 24.f);
    biome = glm::clamp(biome, 0.f, 1.f);

    float mountainCore = smoothInterp(0.56f, 0.82f, biome);
    float altitudeBias = smoothInterp(0.62f, 0.90f, 0.55f * broad + 0.45f * base);
    float breakup = remapNoise01(glm::perlin((p + glm::vec2(480.f, -210.f)) / 58.f));
    float suppression = mountainCore * altitudeBias * smoothInterp(0.28f, 0.76f, breakup);
    return glm::clamp(suppression, 0.f, 1.f);
}

RiverInfo buildRiverInfo(glm::vec2 p,
                         glm::vec2 axisDir,
                         float centerOffset,
                         float bendScaleA,
                         float bendScaleB,
                         float bendScaleC,
                         float bendAmpA,
                         float bendAmpB,
                         float bendAmpC,
                         float noiseScale,
                         float noiseAmp,
                         float widthMin,
                         float widthMax,
                         float shoulderMin,
                         float shoulderMax,
                         float widthNoiseScale,
                         float shoulderNoiseScale,
                         float widthNoiseSeed,
                         float shoulderNoiseSeed) {
    axisDir = glm::normalize(axisDir);
    glm::vec2 crossDir(-axisDir.y, axisDir.x);
    float along = glm::dot(p, axisDir);
    float across = glm::dot(p, crossDir);

    float center = bendAmpA * std::sin(along / bendScaleA)
                 + bendAmpB * std::sin(along / bendScaleB + 1.7f)
                 + bendAmpC * std::sin(along / bendScaleC + 2.9f)
                 + noiseAmp * glm::perlin(glm::vec2(along / noiseScale, widthNoiseSeed))
                 + centerOffset;

    float d = std::abs(across - center);
    float widthNoise = remapNoise01(glm::perlin(glm::vec2(along / widthNoiseScale, widthNoiseSeed)));
    float channelWidth = glm::mix(widthMin, widthMax, widthNoise);
    float valleyShoulder = glm::mix(shoulderMin, shoulderMax,
                                    remapNoise01(glm::perlin(glm::vec2(along / shoulderNoiseScale,
                                                                        shoulderNoiseSeed))));
    float outsideChannel = glm::max(0.f, d - channelWidth);

    float channel = maskFromDistance(d, channelWidth, 0.70f);
    float valley = 1.f - smoothInterp(0.f, valleyShoulder, outsideChannel);
    float bank = 1.f - smoothInterp(0.f, 8.f, outsideChannel);
    bank *= 1.f - smoothInterp(0.58f, 0.95f, channel);

    return {channel, valley, glm::clamp(bank, 0.f, 1.f), outsideChannel};
}

RiverInfo primaryRiverInfoAt(glm::vec2 p) {
    return buildRiverInfo(p,
                          glm::vec2(0.78f, 0.63f),
                          -250.f,
                          86.f, 31.f, 11.f,
                          24.f, 10.f, 4.f,
                          18.f, 3.f,
                          8.f, 13.5f,
                          12.f, 19.f,
                          52.f, 38.f,
                          5.4f, -8.6f);
}

RiverInfo secondaryRiverInfoAt(glm::vec2 p) {
    RiverInfo info = buildRiverInfo(p,
                                    glm::vec2(-0.32f, 0.95f),
                                    35.f,
                                    52.f, 19.f, 7.f,
                                    34.f, 14.f, 6.f,
                                    10.f, 5.f,
                                    5.5f, 9.0f,
                                    9.f, 14.f,
                                    30.f, 22.f,
                                    17.3f, -41.8f);

    float suppression = alpineRiverSuppression(p);
    float carveKeep = 1.f - 0.88f * suppression;
    float valleyKeep = 1.f - 0.72f * suppression;

    info.channel *= carveKeep;
    info.valley *= valleyKeep;
    info.bank *= glm::mix(1.f, 0.78f, suppression);
    info.edgeDistance += 10.f * suppression;
    return info;
}

RiverInfo riverInfoAt(glm::vec2 p) {
    RiverInfo primary = primaryRiverInfoAt(p);
    RiverInfo secondary = secondaryRiverInfoAt(p);
    return secondary.channel > primary.channel ? secondary : primary;
}

int baseGrasslandHeight(int x, int z) {
    glm::vec2 p(x, z);
    float broad = fbm(p / 192.f, 4, 0.5f);
    float detail = fbm((p + glm::vec2(100.f, -70.f)) / 72.f, 3, 0.55f);
    float bumps = fbm((p + glm::vec2(-220.f, 145.f)) / 34.f, 3, 0.56f);
    float h = 145.f + 18.f * broad + 8.f * detail + 5.25f * bumps;
    return glm::clamp(static_cast<int>(std::round(h)), 129, 190);
}

int baseMountainHeight(int x, int z) {
    glm::vec2 p(x, z);
    float broad = 0.5f + 0.5f * glm::perlin(p / 240.f);
    float base = 0.5f + 0.5f * glm::perlin((p + glm::vec2(41.f, -23.f)) / 72.f);
    float jag = 1.f - std::abs(glm::perlin((p + glm::vec2(37.f, -19.f)) / 20.f));

    broad = std::pow(glm::clamp(broad, 0.f, 1.f), 1.95f);
    base = std::pow(glm::clamp(base, 0.f, 1.f), 1.55f);
    jag = std::pow(glm::clamp(jag, 0.f, 1.f), 2.2f);

    float h = 108.f + 165.f * broad + 72.f * base + 10.f * (jag - 0.5f);
    if(h > 268.f) {
        h = 268.f + 26.f * (1.f - std::exp(-(h - 268.f) / 34.f));
    }
    return glm::clamp(static_cast<int>(std::round(h)), 135, 255);
}

float baseBiomeBlend(int x, int z) {
    glm::vec2 p(x, z);
    float n0 = glm::perlin((p + glm::vec2(211.f, -87.f)) / 320.f);
    float n1 = 0.20f * glm::perlin((p + glm::vec2(-53.f, 129.f)) / 140.f);
    float n2 = 0.06f * glm::perlin((p + glm::vec2(-171.f, 63.f)) / 24.f);
    float t = glm::clamp(0.5f + 0.5f * (n0 + n1 + n2), 0.f, 1.f);
    return smoothInterp(0.35f, 0.65f, t);
}

int baseTerrainSurfaceHeight(int x, int z) {
    float t = smoothInterp(0.16f, 0.86f, baseBiomeBlend(x, z));
    float heightT = std::pow(smoothInterp(0.22f, 0.92f, t), 0.95f);
    float h = glm::mix(static_cast<float>(baseGrasslandHeight(x, z)),
                       static_cast<float>(baseMountainHeight(x, z)),
                       heightT);
    return glm::clamp(static_cast<int>(std::round(h)), 128, 255);
}

int baseLakeHeight(int x, int z) {
    int h = 4 * baseTerrainSurfaceHeight(x, z)
          + 2 * (baseTerrainSurfaceHeight(x + 1, z) + baseTerrainSurfaceHeight(x - 1, z) +
                 baseTerrainSurfaceHeight(x, z + 1) + baseTerrainSurfaceHeight(x, z - 1))
          + (baseTerrainSurfaceHeight(x + 1, z + 1) + baseTerrainSurfaceHeight(x - 1, z + 1) +
             baseTerrainSurfaceHeight(x + 1, z - 1) + baseTerrainSurfaceHeight(x - 1, z - 1));
    return static_cast<int>(std::round(static_cast<float>(h) / 16.f));
}

struct BasinCandidate {
    bool enabled;
    glm::vec2 center;
    float radius;
    int waterLevel;
    float angle;
    float stretch;
};

bool basinFootprintClearOfWater(glm::vec2 center, float radius) {
    constexpr float kRiverBuffer = 3.f;
    constexpr float kLakeBuffer = 3.f;
    constexpr float kSampleStep = 4.f;
    float maxNoisyRim = radius * 1.16f + 22.f;
    float rejectRadius = maxNoisyRim + glm::max(kRiverBuffer, kLakeBuffer);

    for(float z = -rejectRadius; z <= rejectRadius; z += kSampleStep) {
        for(float x = -rejectRadius; x <= rejectRadius; x += kSampleStep) {
            glm::vec2 offset(x, z);
            if(glm::length(offset) > rejectRadius) {
                continue;
            }

            RiverInfo river = riverInfoAt(center + offset);
            if(river.channel > 0.02f || river.edgeDistance < kRiverBuffer) {
                return false;
            }

            glm::ivec2 sample = glm::round(center + offset);
            if(baseLakeHeight(sample.x, sample.y) < 138) {
                return false;
            }
        }
    }

    return true;
}

int rawMushroomBasinHeight(int x, int z) {
    glm::vec2 p(x, z);

    float broad = fbm((p + glm::vec2(-720.f, -1160.f)) / 44.f, 4, 0.52f);
    float middle = fbm((p + glm::vec2(980.f, -440.f)) / 19.f, 3, 0.58f);
    float fine = glm::perlin((p + glm::vec2(-135.f, 620.f)) / 7.5f);
    float h = 96.0f + 6.5f * broad + 4.25f * middle + 2.0f * fine;
    return glm::clamp(static_cast<int>(std::round(h)), 82, 118);
}

glm::vec2 basinRidgeCoords(glm::vec2 p, const BasinCandidate &candidate);
float basinRidgeDistance(glm::vec2 p, const BasinCandidate &candidate);
float noisyBasinRadius(glm::vec2 p, const BasinCandidate &candidate, int cx, int cz);

BasinCandidate buildBasinCandidate(int cx, int cz) {
    constexpr int kCellSize = 160;

    float jitterX = columnRandom01(cx + 221, cz - 971);
    float jitterZ = columnRandom01(cx - 1409, cz + 503);
    glm::vec2 center((static_cast<float>(cx) + 0.25f + 0.50f * jitterX) * kCellSize,
                     (static_cast<float>(cz) + 0.25f + 0.50f * jitterZ) * kCellSize);
    float radius = glm::mix(32.f, 50.f, columnRandom01(cx + 6113, cz + 2843));
    float angle = columnRandom01(cx - 811, cz + 4291) * 6.2831853f;
    float stretch = glm::mix(1.65f, 2.10f, columnRandom01(cx + 1777, cz - 5903));
    if(!basinFootprintClearOfWater(center, radius * stretch)) {
        return {false, center, 0.f, 0, angle, stretch};
    }

    BasinCandidate candidate{true, center, radius, 0, angle, stretch};
    int minFloorHeight = 255;
    int searchRadius = static_cast<int>(std::ceil(radius + 26.f));
    for(int dz = -searchRadius; dz <= searchRadius; dz += 2) {
        for(int dx = -searchRadius; dx <= searchRadius; dx += 2) {
            glm::vec2 p = center + glm::vec2(dx, dz);
            float d = basinRidgeDistance(p, candidate);
            float noisyRadius = noisyBasinRadius(p, candidate, cx, cz);
            float amount = 1.f - smoothInterp(noisyRadius - 36.f, noisyRadius - 4.f, d);
            if(amount >= kBasinFloorThreshold) {
                minFloorHeight = glm::min(minFloorHeight,
                                          rawMushroomBasinHeight(static_cast<int>(std::round(p.x)),
                                                                 static_cast<int>(std::round(p.y))));
            }
        }
    }

    candidate.waterLevel = minFloorHeight + 6;
    return candidate;
}

BasinCandidate basinCandidateForCell(int cx, int cz) {
    static std::mutex cacheMutex;
    static std::unordered_map<int64_t, BasinCandidate> cache;
    int64_t key = toKey(cx, cz);

    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto it = cache.find(key);
        if(it != cache.end()) {
            return it->second;
        }
    }

    BasinCandidate candidate = buildBasinCandidate(cx, cz);

    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        cache.emplace(key, candidate);
    }

    return candidate;
}

glm::vec2 basinRidgeCoords(glm::vec2 p, const BasinCandidate &candidate) {
    glm::vec2 toP = p - candidate.center;
    float c = std::cos(candidate.angle);
    float s = std::sin(candidate.angle);
    return glm::vec2(c * toP.x + s * toP.y,
                     -s * toP.x + c * toP.y);
}

float basinRidgeDistance(glm::vec2 p, const BasinCandidate &candidate) {
    glm::vec2 ridge = basinRidgeCoords(p, candidate);
    ridge.x /= candidate.stretch;
    return glm::length(ridge);
}

float noisyBasinRadius(glm::vec2 p, const BasinCandidate &candidate, int cx, int cz) {
    glm::vec2 ridge = basinRidgeCoords(p, candidate);
    float angle = std::atan2(ridge.y, ridge.x);
    float angleWarp = 1.f + 0.30f * glm::perlin(glm::vec2(angle * 2.9f,
                                                         static_cast<float>(cx - cz)));
    float lobeWarp = 10.f * std::sin(angle * 3.0f + static_cast<float>(cx) * 0.73f)
                    + 6.f * std::sin(angle * 5.0f + static_cast<float>(cz) * 0.41f)
                    + 4.f * std::sin(angle * 8.0f + static_cast<float>(cx + cz) * 0.29f);
    float ridgeRib = 4.f * std::sin(ridge.x / 8.5f + 1.9f * glm::perlin((p + glm::vec2(615.f, -240.f)) / 26.f));
    float localNoise = fbm((p + glm::vec2(-2320.f, 1540.f)) / 30.f, 5, 0.60f);
    return candidate.radius * angleWarp + lobeWarp + ridgeRib + 18.f * localNoise;
}

int mushroomBasinWaterLevelAt(int x, int z) {
    glm::vec2 p(x, z);
    constexpr int kCellSize = 160;
    int cellX = static_cast<int>(std::floor(static_cast<float>(x) / static_cast<float>(kCellSize)));
    int cellZ = static_cast<int>(std::floor(static_cast<float>(z) / static_cast<float>(kCellSize)));
    float strongest = 0.f;
    int waterLevel = 0;

    for(int dz = -1; dz <= 1; ++dz) {
        for(int dx = -1; dx <= 1; ++dx) {
            int cx = cellX + dx;
            int cz = cellZ + dz;
            BasinCandidate candidate = basinCandidateForCell(cx, cz);
            if(!candidate.enabled) {
                continue;
            }

            float d = basinRidgeDistance(p, candidate);
            float noisyRadius = noisyBasinRadius(p, candidate, cx, cz);
            float amount = 1.f - smoothInterp(noisyRadius - 36.f, noisyRadius - 4.f, d);
            if(amount > kBasinDryThreshold && amount > strongest) {
                strongest = amount;
                waterLevel = candidate.waterLevel;
            }
        }
    }

    return waterLevel;
}

// ---------- 3D Perlin Noise (surflet formulation) ----------

// 12 edge-center gradient directions from the original Perlin noise paper.
static const glm::vec3 kGradients3D[12] = {
    { 1, 1, 0}, {-1, 1, 0}, { 1,-1, 0}, {-1,-1, 0},
    { 1, 0, 1}, {-1, 0, 1}, { 1, 0,-1}, {-1, 0,-1},
    { 0, 1, 1}, { 0,-1, 1}, { 0, 1,-1}, { 0,-1,-1}
};

// Hash three integer coordinates into a single integer for gradient lookup.
// Uses unsigned arithmetic to avoid signed integer overflow (undefined behavior).
unsigned int hash3D(int x, int y, int z) {
    unsigned int h = static_cast<unsigned int>(x) * 374761393u
                   + static_cast<unsigned int>(y) * 668265263u
                   + static_cast<unsigned int>(z) * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h = h ^ (h >> 16);
    return h;
}

glm::vec3 gradient3D(int ix, int iy, int iz) {
    unsigned int idx = hash3D(ix, iy, iz) % 12u;
    return kGradients3D[idx];
}

// Quintic fade curve: 6t^5 - 15t^4 + 10t^3
float fade(float t) {
    return t * t * t * (t * (t * 6.f - 15.f) + 10.f);
}

// One surflet contribution from cube corner (ix, iy, iz) for sample point (x, y, z).
float surflet3D(float x, float y, float z, int ix, int iy, int iz) {
    float dx = x - static_cast<float>(ix);
    float dy = y - static_cast<float>(iy);
    float dz = z - static_cast<float>(iz);

    float wx = 1.f - fade(std::abs(dx));
    float wy = 1.f - fade(std::abs(dy));
    float wz = 1.f - fade(std::abs(dz));

    glm::vec3 grad = gradient3D(ix, iy, iz);
    return wx * wy * wz * glm::dot(grad, glm::vec3(dx, dy, dz));
}

// 3D Perlin noise: sum 8 surflets from the corners of the enclosing unit cube.
float perlinNoise3D(float x, float y, float z) {
    int x0 = static_cast<int>(std::floor(x));
    int y0 = static_cast<int>(std::floor(y));
    int z0 = static_cast<int>(std::floor(z));

    float result = 0.f;
    for (int dx = 0; dx <= 1; ++dx) {
        for (int dy = 0; dy <= 1; ++dy) {
            for (int dz = 0; dz <= 1; ++dz) {
                result += surflet3D(x, y, z, x0 + dx, y0 + dy, z0 + dz);
            }
        }
    }
    return result;
}

}

// helperfcn for grassland biome heightmap
int Terrain::grasslandHeight(int x, int z) const {
    glm::vec2 p(x, z);

    // Broad rolling hills for the main grassland silhouette.
    float broad = fbm(p / 192.f, 4, 0.5f);
    // Smaller variation so the grassland does not look too uniform.
    float detail = fbm((p + glm::vec2(100.f, -70.f)) / 72.f, 3, 0.55f);
    float bumps = fbm((p + glm::vec2(-220.f, 145.f)) / 34.f, 3, 0.56f);

    // Keep the grassland above the stone base while staying lower and softer than mountains.
    float h = 145.f + 18.f * broad + 8.f * detail + 5.25f * bumps;
    return glm::clamp(static_cast<int>(std::round(h)), 129, 190);
}

// helperfcn for mountain biome heightmap
int Terrain::mountainHeight(int x, int z) const {
    glm::vec2 p(x, z);

    float broad = 0.5f + 0.5f * glm::perlin(p / 240.f);
    float base = 0.5f + 0.5f * glm::perlin((p + glm::vec2(41.f, -23.f)) / 72.f);
    float jag = 1.f - std::abs(glm::perlin((p + glm::vec2(37.f, -19.f)) / 20.f));

    broad = std::pow(glm::clamp(broad, 0.f, 1.f), 1.95f);
    base = std::pow(glm::clamp(base, 0.f, 1.f), 1.55f);
    jag = std::pow(glm::clamp(jag, 0.f, 1.f), 2.2f);

    float h = 108.f;
    h += 165.f * broad;
    h += 72.f * base;
    h += 10.f * (jag - 0.5f);

    if(h > 268.f) {
        // Let the tallest alpine peaks keep climbing, just with a gentler slowdown near the top.
        h = 268.f + 26.f * (1.f - std::exp(-(h - 268.f) / 34.f));
    }
    return glm::clamp(static_cast<int>(std::round(h)), 135, 255);
}

float Terrain::biomeBlend(int x, int z) const {
    glm::vec2 p(x, z);

    float n0 = glm::perlin((p + glm::vec2(211.f, -87.f)) / 320.f);
    float n1 = 0.20f * glm::perlin((p + glm::vec2(-53.f, 129.f)) / 140.f);
    float n2 = 0.06f * glm::perlin((p + glm::vec2(-171.f, 63.f)) / 24.f);
    float t = glm::clamp(0.5f + 0.5f * (n0 + n1 + n2), 0.f, 1.f);
    return smoothInterp(0.35f, 0.65f, t);
}

float Terrain::mountainAmountAt(int x, int z) const {
    return smoothInterp(0.16f, 0.86f, biomeBlend(x, z));
}

float Terrain::mushroomBasinAmountAt(int x, int z) const {
    glm::vec2 p(x, z);
    constexpr int kCellSize = 160;
    float strongest = 0.f;

    int cellX = static_cast<int>(std::floor(static_cast<float>(x) / static_cast<float>(kCellSize)));
    int cellZ = static_cast<int>(std::floor(static_cast<float>(z) / static_cast<float>(kCellSize)));

    for(int dz = -1; dz <= 1; ++dz) {
        for(int dx = -1; dx <= 1; ++dx) {
            int cx = cellX + dx;
            int cz = cellZ + dz;
            BasinCandidate candidate = basinCandidateForCell(cx, cz);
            if(!candidate.enabled) {
                continue;
            }

            float d = basinRidgeDistance(p, candidate);
            if(d > candidate.radius + 66.f) {
                continue;
            }

            float noisyRadius = noisyBasinRadius(p, candidate, cx, cz);

            // Keep the basin wall crisp so the basin reads as a distinct carved-out bowl.
            float amount = 1.f - smoothInterp(noisyRadius - 36.f, noisyRadius - 4.f, d);
            strongest = glm::max(strongest, glm::clamp(amount, 0.f, 1.f));
        }
    }

    return strongest;
}

float Terrain::mushroomBasinSurroundAmountAt(int x, int z) const {
    glm::vec2 p(x, z);
    constexpr int kCellSize = 160;
    float strongest = 0.f;

    int cellX = static_cast<int>(std::floor(static_cast<float>(x) / static_cast<float>(kCellSize)));
    int cellZ = static_cast<int>(std::floor(static_cast<float>(z) / static_cast<float>(kCellSize)));

    for(int dz = -2; dz <= 2; ++dz) {
        for(int dx = -2; dx <= 2; ++dx) {
            int cx = cellX + dx;
            int cz = cellZ + dz;
            BasinCandidate candidate = basinCandidateForCell(cx, cz);
            if(!candidate.enabled) {
                continue;
            }

            float d = basinRidgeDistance(p, candidate);
            float noisyRadius = noisyBasinRadius(p, candidate, cx, cz);
            float outerRadius = noisyRadius + 62.f;
            float outsideRim = d - noisyRadius;
            float outsideOnly = smoothInterp(-10.f, 36.f, outsideRim);
            float amount = outsideOnly * (1.f - smoothInterp(28.f, outerRadius - noisyRadius, outsideRim));
            strongest = glm::max(strongest, glm::clamp(amount, 0.f, 1.f));
        }
    }

    return strongest;
}

int Terrain::mushroomBasinHeight(int x, int z) const {
    return rawMushroomBasinHeight(x, z);
}

int Terrain::terrainSurfaceHeight(int x, int z) const {
    int grassH = grasslandHeight(x, z);
    int mountainH = mountainHeight(x, z);
    float t = mountainAmountAt(x, z);
    float heightT = smoothInterp(0.22f, 0.92f, t);
    heightT = std::pow(heightT, 0.95f);
    float h = glm::mix(static_cast<float>(grassH),
                       static_cast<float>(mountainH),
                       heightT);

    float basinAmount = mushroomBasinAmountAt(x, z);
    if(basinAmount > 0.f) {
        float basinH = static_cast<float>(mushroomBasinHeight(x, z));
        if(basinAmount >= kBasinFloorThreshold) {
            h = glm::min(h, basinH);
        } else {
            float wallCarve = std::pow(smoothInterp(0.f, kBasinFloorThreshold, basinAmount), 0.58f);
            h = glm::mix(h, glm::min(h, basinH), wallCarve);
        }
    }

    h = std::round(h);
    return static_cast<int>(glm::clamp(h, 42.f, 255.f));
}

float Terrain::terrainSlopeAt(int x, int z) const {
    const int e = 3;
    float hXp = static_cast<float>(terrainSurfaceHeight(x + e, z));
    float hXm = static_cast<float>(terrainSurfaceHeight(x - e, z));
    float hZp = static_cast<float>(terrainSurfaceHeight(x, z + e));
    float hZm = static_cast<float>(terrainSurfaceHeight(x, z - e));
    return glm::length(glm::vec2(hXp - hXm, hZp - hZm)) / static_cast<float>(2 * e);
}

float Terrain::riverMask(int x, int z) const {
    return riverInfoAt(glm::vec2(x, z)).channel;
}

void Terrain::fillChunkBlockData(Chunk* c) {
    int chunkX = c->minX;
    int chunkZ = c->minZ;
    std::unordered_map<int64_t, int> surfaceHeightCache;
    std::unordered_map<int64_t, int> lakeHeightCache;
    std::unordered_map<int64_t, RiverInfo> riverInfoCache;
    std::unordered_map<int64_t, float> basinAmountCache;
    constexpr int waterTop = 138;

    auto cachedNaturalHeight = [&](int sx, int sz) {
        int64_t key = toKey(sx, sz);
        auto it = surfaceHeightCache.find(key);
        if(it != surfaceHeightCache.end()) {
            return it->second;
        }

        int h = terrainSurfaceHeight(sx, sz);
        surfaceHeightCache.emplace(key, h);
        return h;
    };

    auto cachedRiverInfo = [&](int sx, int sz) {
        int64_t key = toKey(sx, sz);
        auto it = riverInfoCache.find(key);
        if(it != riverInfoCache.end()) {
            return it->second;
        }

        RiverInfo info = riverInfoAt(glm::vec2(sx, sz));
        riverInfoCache.emplace(key, info);
        return info;
    };

    auto cachedBasinAmount = [&](int sx, int sz) {
        int64_t key = toKey(sx, sz);
        auto it = basinAmountCache.find(key);
        if(it != basinAmountCache.end()) {
            return it->second;
        }

        float amount = mushroomBasinAmountAt(sx, sz);
        basinAmountCache.emplace(key, amount);
        return amount;
    };

    auto cachedLakeHeight = [&](int sx, int sz) {
        int64_t key = toKey(sx, sz);
        auto it = lakeHeightCache.find(key);
        if(it != lakeHeightCache.end()) {
            return it->second;
        }

        if(cachedBasinAmount(sx, sz) > kBasinDryThreshold) {
            lakeHeightCache.emplace(key, waterTop + 1);
            return waterTop + 1;
        }

        int h = 4 * cachedNaturalHeight(sx, sz)
              + 2 * (cachedNaturalHeight(sx + 1, sz) + cachedNaturalHeight(sx - 1, sz) +
                     cachedNaturalHeight(sx, sz + 1) + cachedNaturalHeight(sx, sz - 1))
              + (cachedNaturalHeight(sx + 1, sz + 1) + cachedNaturalHeight(sx - 1, sz + 1) +
                 cachedNaturalHeight(sx + 1, sz - 1) + cachedNaturalHeight(sx - 1, sz - 1));
        int smoothed = static_cast<int>(std::round(static_cast<float>(h) / 16.f));
        lakeHeightCache.emplace(key, smoothed);
        return smoothed;
    };

    for (int lx = 0; lx < 16; ++lx) {
        for (int lz = 0; lz < 16; ++lz) {
            int wx = chunkX + lx;
            int wz = chunkZ + lz;
            const int stoneBase = 128;

            auto shapedHeight = [&](int sx, int sz) {
                int natural = cachedNaturalHeight(sx, sz);
                int lakeNatural = cachedLakeHeight(sx, sz);
                bool basinColumn = cachedBasinAmount(sx, sz) > kBasinDryThreshold;
                int shaped = glm::clamp(natural, basinColumn ? 42 : stoneBase, 255);
                if(basinColumn) {
                    return shaped;
                }

                float localMountain = mountainAmountAt(sx, sz);
                RiverInfo riverInfo = cachedRiverInfo(sx, sz);
                float lakeCenterStrength = 0.f;
                float lakeDepthTarget = 0.f;

                if(lakeNatural < waterTop) {
                    float localDepth = static_cast<float>(waterTop - lakeNatural);
                    float lakeRiverBlend = smoothInterp(0.12f, 0.58f, riverInfo.channel);
                    lakeCenterStrength = smoothInterp(2.f, glm::mix(22.5f, 16.5f, localMountain), localDepth);
                    lakeCenterStrength = std::pow(glm::clamp(lakeCenterStrength, 0.f, 1.f), 1.08f);
                    lakeCenterStrength = glm::max(lakeCenterStrength, 0.72f * lakeRiverBlend);

                    float broadNoise = remapNoise01(fbm((glm::vec2(sx, sz) + glm::vec2(80.f, -320.f)) / 46.f, 3, 0.55f));
                    float detailNoise = remapNoise01(glm::perlin((glm::vec2(sx, sz) + glm::vec2(-240.f, 95.f)) / 13.f));
                    float fineNoise = remapNoise01(glm::perlin((glm::vec2(sx, sz) + glm::vec2(360.f, -210.f)) / 7.f));
                    float bedNoise = 0.55f * broadNoise + 0.30f * detailNoise + 0.15f * fineNoise;

                    float centerDepth = glm::mix(0.f, glm::mix(24.f, 16.f, localMountain), lakeCenterStrength);
                    lakeDepthTarget = 1.f + centerDepth;
                    lakeDepthTarget += glm::mix(-1.f, 4.5f, bedNoise) * (0.25f + 0.75f * lakeCenterStrength);
                    lakeDepthTarget = glm::max(lakeDepthTarget, 1.f + glm::min(localDepth, 1.f));
                    lakeDepthTarget = glm::max(lakeDepthTarget, 1.f);

                    int lakeBed = waterTop - static_cast<int>(std::round(lakeDepthTarget));
                    float lakeCarve = glm::mix(0.16f, 0.84f, lakeCenterStrength);
                    int lakeCarved = static_cast<int>(std::round(glm::mix(static_cast<float>(natural),
                                                                           static_cast<float>(lakeBed),
                                                                           lakeCarve)));
                    shaped = glm::clamp(glm::min(shaped, lakeCarved), 80, waterTop - 1);
                }

                if(riverInfo.valley > 0.f || riverInfo.channel > 0.f) {
                    float channelPower = smoothInterp(0.34f, 1.f, riverInfo.channel);

                    float lakeBlend = lakeNatural < waterTop ? glm::max(lakeCenterStrength,
                                                                    riverInfo.channel * 0.35f)
                                                         : 0.f;
                    float shallowRiverDepth = glm::mix(2.f, 5.f, localMountain) + 2.f * channelPower;
                    float bedNoise = remapNoise01(glm::perlin((glm::vec2(sx, sz) + glm::vec2(-370.f, 815.f)) / 15.f));
                    shallowRiverDepth += glm::mix(-1.f, 2.f, bedNoise);
                    float lakeDepth = lakeDepthTarget > 0.f
                                      ? lakeDepthTarget
                                      : 13.f + 5.f * remapNoise01(glm::perlin((glm::vec2(sx, sz) + glm::vec2(330.f, -775.f)) / 42.f));
                    float bedDepth = glm::mix(shallowRiverDepth, lakeDepth, lakeBlend);
                    int riverBed = waterTop - static_cast<int>(std::round(bedDepth));

                    float mountainValley = smoothInterp(0.35f, 0.82f, localMountain) *
                                           riverInfo.valley *
                                           smoothInterp(0.10f, 0.70f, riverInfo.bank);
                    if(mountainValley > 0.f) {
                        float wallNoise = remapNoise01(glm::perlin((glm::vec2(sx, sz) + glm::vec2(155.f, -505.f)) / 48.f));
                        float wallSlope = glm::mix(0.95f, 2.35f, localMountain) * glm::mix(0.85f, 1.15f, wallNoise);
                        float valleyCore = 1.f - smoothInterp(glm::mix(5.f, 7.f, localMountain),
                                                              glm::mix(15.f, 24.f, localMountain),
                                                              riverInfo.edgeDistance);
                        float ridgeNoise = remapNoise01(glm::perlin((glm::vec2(sx, sz) + glm::vec2(-220.f, 410.f)) / 20.f));
                        ridgeNoise = 0.65f * ridgeNoise +
                                     0.35f * remapNoise01(glm::perlin((glm::vec2(sx, sz) + glm::vec2(480.f, -125.f)) / 11.f));
                        float ridgeLift = glm::mix(-3.f, 8.f, ridgeNoise) *
                                          smoothInterp(0.25f, 0.85f, localMountain) *
                                          (1.f - 0.55f * channelPower);
                        int vWall = riverBed + static_cast<int>(std::round(riverInfo.edgeDistance * wallSlope + ridgeLift));
                        int valleyCarved = static_cast<int>(std::round(glm::mix(static_cast<float>(shaped),
                                                                                 static_cast<float>(vWall),
                                                                                 0.30f * mountainValley * valleyCore)));
                        shaped = glm::clamp(glm::min(shaped, valleyCarved), 112, 255);
                    }

                    int carvedHeight = static_cast<int>(std::round(glm::mix(static_cast<float>(shaped),
                                                                             static_cast<float>(riverBed),
                                                                             channelPower)));
                    shaped = glm::clamp(glm::min(shaped, carvedHeight), 112, 255);
                }

                return shaped;
            };

            int lakeNaturalHeight = cachedLakeHeight(wx, wz);
            int finalHeight = shapedHeight(wx, wz);
            RiverInfo riverInfo = cachedRiverInfo(wx, wz);
            float t = mountainAmountAt(wx, wz);
            float basinAmount = cachedBasinAmount(wx, wz);
            bool basinColumn = basinAmount > kBasinDryThreshold;

            bool lakeWater = lakeNaturalHeight < waterTop;
            float river = riverInfo.channel;
            bool mountainRiver = t >= 0.35f;
            bool riverWater = river > (mountainRiver ? 0.24f : 0.18f) && finalHeight < waterTop + 2;
            bool mountainRiverbed = mountainRiver && river > 0.18f && finalHeight < waterTop + 3;
            if(basinColumn) {
                lakeWater = false;
                riverWater = false;
                mountainRiverbed = false;
            }

            const int slopeStep = 3;
            float hXp = static_cast<float>(shapedHeight(wx + slopeStep, wz));
            float hXm = static_cast<float>(shapedHeight(wx - slopeStep, wz));
            float hZp = static_cast<float>(shapedHeight(wx, wz + slopeStep));
            float hZm = static_cast<float>(shapedHeight(wx, wz - slopeStep));
            float slope = glm::length(glm::vec2(hXp - hXm, hZp - hZm)) / static_cast<float>(2 * slopeStep);

            constexpr int mountainGrassLine = 160;
            constexpr int mountainGrassFadeTop = 180;
            bool plainsMaterial = t < 0.22f;
            bool foothillMaterial = t < 0.38f;
            float grassFade = 1.f - smoothInterp(static_cast<float>(mountainGrassLine),
                                                 static_cast<float>(mountainGrassFadeTop),
                                                 static_cast<float>(finalHeight));
            grassFade = std::pow(glm::clamp(grassFade, 0.f, 1.f), 2.f);
            float flatShelfBoost = 1.f - smoothInterp(0.55f, 2.2f, slope);
            flatShelfBoost = std::pow(glm::clamp(flatShelfBoost, 0.f, 1.f), 0.7f);
            float grassShelfLineNoise = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(-260.f, 140.f)) / 85.f));
            float grassShelfCeiling = glm::mix(182.f, 196.f, grassShelfLineNoise);
            float shelfGrassAllowance = 1.f - smoothInterp(grassShelfCeiling - 10.f,
                                                           grassShelfCeiling + 4.f,
                                                           static_cast<float>(finalHeight));
            shelfGrassAllowance = glm::pow(glm::clamp(shelfGrassAllowance, 0.f, 1.f), 0.75f);
            grassFade = glm::clamp(glm::max(grassFade, 0.9f * flatShelfBoost * shelfGrassAllowance), 0.f, 1.f);
            bool grassFadeTop = columnRandom01(wx, wz) < grassFade;
            bool grassyMountainTop = finalHeight <= mountainGrassLine || grassFadeTop;

            auto mountainStoneAt = [wx, wz](int y) {
                float octaveA = glm::perlin((glm::vec2(wx, wz) + glm::vec2(180.f, -95.f)) / 92.f);
                float octaveB = glm::perlin((glm::vec2(wx, wz) + glm::vec2(-250.f, 160.f)) / 56.f);
                float octaveC = glm::perlin((glm::vec2(wx, wz) + glm::vec2(70.f, 330.f)) / 180.f);
                float layerOffset = 20.f * octaveA + 11.f * octaveB + 18.f * octaveC;

                float lightStart = 210.f + layerOffset;
                float midStart = 176.f + 0.72f * layerOffset;
                if(static_cast<float>(y) >= lightStart) return MOUNTAINLIGHT;
                if(static_cast<float>(y) >= midStart) return MOUNTAINMID;
                return MOUNTAINDARK;
            };

            for(int y = 0; y <= finalHeight; ++y) {
                c->setLocalBlockAt(lx, y, lz, MOUNTAINDARK);
            }

            if(!lakeWater) {
                if(foothillMaterial) {
                    int dirtDepth = plainsMaterial ? finalHeight - (stoneBase + 1)
                                                   : glm::min(5, glm::max(2, finalHeight - stoneBase));
                    int dirtStart = glm::max(stoneBase + 1, finalHeight - dirtDepth);
                    for(int y = dirtStart; y < finalHeight; ++y) {
                        c->setLocalBlockAt(lx, y, lz, DIRT);
                    }
                    if(finalHeight > stoneBase) {
                        c->setLocalBlockAt(lx, finalHeight, lz, GRASS);
                    }
                } else {
                    for(int y = stoneBase + 1; y <= finalHeight; ++y) {
                        c->setLocalBlockAt(lx, y, lz, mountainStoneAt(y));
                    }

                    float snowStart = 202.f + 12.f * (remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(300.f, -140.f)) / 130.f)) - 0.5f);
                    float snowChance = smoothInterp(snowStart, snowStart + 44.f, static_cast<float>(finalHeight));
                    snowChance = std::pow(glm::clamp(snowChance, 0.f, 1.f), 0.72f);
                    float snowPatchNoise = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(-130.f, 260.f)) / 58.f));
                    bool guaranteedFlatSnow = finalHeight >= snowStart + 6.f && slope < 0.95f;
                    bool snowyTop = t >= 0.38f && (guaranteedFlatSnow || snowPatchNoise < snowChance);

                    if(snowyTop) {
                        c->setLocalBlockAt(lx, finalHeight, lz, SNOW);
                        if(finalHeight - 1 > stoneBase && (guaranteedFlatSnow || snowChance > 0.70f)) {
                            c->setLocalBlockAt(lx, finalHeight - 1, lz, SNOW);
                        }
                    } else if(grassyMountainTop) {
                        c->setLocalBlockAt(lx, finalHeight, lz, GRASS);
                    }
                }
            }

            bool shouldFillWater = lakeWater || riverWater;
            if(shouldFillWater) {
                for(int y = finalHeight + 1; y <= waterTop; ++y) {
                    c->setLocalBlockAt(lx, y, lz, WATER);
                }
            }

            if(finalHeight >= 1 && finalHeight < waterTop) {
                BlockType topBlock = c->getLocalBlockAt(lx, finalHeight, lz);
                if(topBlock == GRASS || topBlock == DIRT) {
                    c->setLocalBlockAt(lx, finalHeight, lz, DIRT);
                }
            }

            if(lakeWater) {
                float lakePebbleNoiseA = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(140.f, -260.f)) / 10.5f));
                float lakePebbleNoiseB = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(-420.f, 95.f)) / 24.f));
                float lakePebbleNoiseC = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(310.f, 170.f)) / 4.8f));
                float lakePebbleMix = 0.48f * lakePebbleNoiseA + 0.34f * lakePebbleNoiseB + 0.18f * lakePebbleNoiseC;

                int liningDepth = glm::clamp(waterTop - finalHeight + 2, 10, 14);
                int liningStart = glm::max(1, finalHeight - liningDepth + 1);
                for(int y = liningStart; y <= finalHeight; ++y) {
                    float yT = static_cast<float>(y - liningStart) / glm::max(1, finalHeight - liningStart);
                    float pebbleThreshold = glm::mix(0.78f, 0.52f, yT);
                    c->setLocalBlockAt(lx, y, lz,
                                       lakePebbleMix > pebbleThreshold ? PEBBLE : SAND);
                }
            }
            if(finalHeight >= 1 && mountainRiverbed) {
                c->setLocalBlockAt(lx, finalHeight, lz, DIRT);
            }

            if(!basinColumn) {
                const float caveFreq = 0.04f;
                const int caveMaxY = 128;
                for (int y = 1; y <= std::min(finalHeight, caveMaxY); ++y) {
                    BlockType curr = c->getLocalBlockAt(lx, y, lz);
                    if (curr == EMPTY || curr == WATER) continue;

                    float n = glm::perlin(glm::vec3(wx * caveFreq,
                                                    y * caveFreq,
                                                    wz * caveFreq));
                    if (n < 0.f) {
                        if (y < 25) {
                            c->setLocalBlockAt(lx, y, lz, LAVA);
                        } else {
                            c->setLocalBlockAt(lx, y, lz, EMPTY);
                        }
                    }
                }
            }

            if(lakeWater) {
                float lakePebbleNoiseA = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(140.f, -260.f)) / 10.5f));
                float lakePebbleNoiseB = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(-420.f, 95.f)) / 24.f));
                float lakePebbleNoiseC = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(310.f, 170.f)) / 4.8f));
                float lakePebbleMix = 0.48f * lakePebbleNoiseA + 0.34f * lakePebbleNoiseB + 0.18f * lakePebbleNoiseC;

                int bedDepth = glm::clamp(waterTop - finalHeight + 10, 10, 18);
                int bedStart = glm::max(1, finalHeight - bedDepth + 1);
                for(int y = bedStart; y <= finalHeight; ++y) {
                    float yT = static_cast<float>(y - bedStart) / glm::max(1, finalHeight - bedStart);
                    float pebbleThreshold = glm::mix(0.82f, 0.48f, yT);
                    c->setLocalBlockAt(lx, y, lz,
                                       lakePebbleMix > pebbleThreshold ? PEBBLE : SAND);
                }
            }

            if(riverWater && finalHeight >= 1) {
                int riverBedDepth = glm::clamp(8 + static_cast<int>(std::round(4.f * river)), 8, 12);
                int riverBedStart = glm::max(1, finalHeight - riverBedDepth + 1);
                for(int y = riverBedStart; y <= finalHeight; ++y) {
                    c->setLocalBlockAt(lx, y, lz, DIRT);
                }
            }

            if(basinColumn && finalHeight >= 1) {
                int basinWaterLevel = mushroomBasinWaterLevelAt(wx, wz);
                float basinDepthT = smoothInterp(0.08f, kBasinFloorThreshold, basinAmount);
                float basinElevationT = smoothInterp(static_cast<float>(basinWaterLevel - 20),
                                                     static_cast<float>(basinWaterLevel + 16),
                                                     static_cast<float>(finalHeight));
                float basinGrassNoise = remapNoise01(fbm((glm::vec2(wx, wz) + glm::vec2(530.f, -690.f)) / 18.f,
                                                         3,
                                                         0.55f));
                float basinGrassChance = glm::mix(0.90f, 0.06f, basinDepthT);
                basinGrassChance *= glm::mix(0.38f, 1.05f, basinElevationT);
                basinGrassChance += 0.16f * (basinGrassNoise - 0.5f);
                float preBasinElevationFade = 1.f - smoothInterp(150.f,
                                                                  205.f,
                                                                  static_cast<float>(cachedNaturalHeight(wx, wz)));
                float mountainBiomeFade = 1.f - 0.85f * smoothInterp(0.24f, 0.72f, t);
                basinGrassChance *= glm::clamp(preBasinElevationFade * mountainBiomeFade, 0.f, 1.f);
                if(basinAmount >= kBasinFloorThreshold) {
                    basinGrassChance = glm::min(basinGrassChance, 0.10f);
                }
                if(finalHeight < basinWaterLevel) {
                    basinGrassChance = 0.f;
                }
                basinGrassChance = glm::clamp(basinGrassChance, 0.f, 0.92f);

                BlockType basinSurface = columnRandom01(wx - 2447, wz + 3911) < basinGrassChance
                                         ? GRASS
                                         : PEBBLE;
                c->setLocalBlockAt(lx, finalHeight, lz, basinSurface);

                for(int y = finalHeight + 1; y <= basinWaterLevel; ++y) {
                    c->setLocalBlockAt(lx, y, lz, WATER);
                }
            }

            int algaeWaterTop = -1;
            if(shouldFillWater && finalHeight + 1 <= waterTop) {
                algaeWaterTop = waterTop;
            }
            if(basinColumn) {
                int basinWaterLevel = mushroomBasinWaterLevelAt(wx, wz);
                if(finalHeight + 1 <= basinWaterLevel) {
                    algaeWaterTop = glm::max(algaeWaterTop, basinWaterLevel);
                }
            }

            bool canGrowAlgae = finalHeight >= 1
                                && finalHeight + 2 < 256
                                && algaeWaterTop >= finalHeight + 2
                                && c->getLocalBlockAt(lx, finalHeight + 1, lz) == WATER;
            if(canGrowAlgae) {
                float algaePatch = remapNoise01(fbm((glm::vec2(wx, wz) + glm::vec2(715.f, -1040.f)) / 34.f,
                                                    3,
                                                    0.56f));
                float algaeDetail = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(-180.f, 905.f)) / 7.5f));
                float algaeDepth = glm::clamp(static_cast<float>(algaeWaterTop - finalHeight) / 10.f, 0.f, 1.f);
                float algaeDensity = glm::clamp(0.025f
                                                + 0.22f * smoothInterp(0.48f, 0.78f, algaePatch)
                                                + 0.06f * algaeDetail
                                                + 0.08f * algaeDepth
                                                + (riverWater ? 0.05f : 0.f)
                                                + (basinColumn ? 0.07f : 0.f),
                                                0.f,
                                                0.40f);
                bool algaeRegion = algaePatch > 0.43f && algaeDetail > 0.22f;
                if(algaeRegion && columnRandom01(wx + 1193, wz - 2711) < algaeDensity) {
                    c->setLocalBlockAt(lx, finalHeight + 1, lz, ALGAE);
                }
            }

            BlockType finalTopBlock = c->getLocalBlockAt(lx, finalHeight, lz);
            if(basinColumn && finalHeight + 1 < 256) {
                int basinWaterLevel = mushroomBasinWaterLevelAt(wx, wz);
                bool dryBasinSurface = finalHeight >= basinWaterLevel;
                bool canPlantBasinHere = dryBasinSurface
                                         && (finalTopBlock == GRASS || finalTopBlock == PEBBLE)
                                         && c->getLocalBlockAt(lx, finalHeight + 1, lz) == EMPTY;
                if(canPlantBasinHere) {
                    float basinPlantPatch = remapNoise01(fbm((glm::vec2(wx, wz) + glm::vec2(-420.f, 1180.f)) / 24.f,
                                                            3,
                                                            0.57f));
                    float basinPlantDetail = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(260.f, -940.f)) / 8.f));
                    float basinPlantChance = glm::clamp(0.08f
                                                        + 0.28f * smoothInterp(0.42f, 0.78f, basinPlantPatch)
                                                        + 0.10f * basinPlantDetail,
                                                        0.f,
                                                        0.46f);
                    float basinPlantRoll = columnRandom01(wx + 4817, wz - 2309);
	                    if(basinPlantRoll < basinPlantChance) {
	                        float speciesNoise = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(-122.f, 407.f)) / 12.f));
	                        float heightAboveWater = static_cast<float>(finalHeight - basinWaterLevel);
	                        float prePlantElevationFade = 1.f - smoothInterp(150.f,
	                                                                          205.f,
	                                                                          static_cast<float>(cachedNaturalHeight(wx, wz)));
	                        float plantMountainBiomeFade = 1.f - 0.85f * smoothInterp(0.24f, 0.72f, t);
	                        float greenElevationFade = glm::clamp(prePlantElevationFade * plantMountainBiomeFade, 0.f, 1.f);
	                        BlockType basinPlantType;
                        if(heightAboveWater < 14.f) {
                            basinPlantType = TINY_MUSHROOM_RED;
                        } else if(greenElevationFade > 0.f && (finalTopBlock == PEBBLE || speciesNoise > 0.46f)) {
                            basinPlantType = TINY_MUSHROOM_BROWN;
                        } else if(speciesNoise > 0.66f) {
                            basinPlantType = FLOWER_PINK;
                        } else {
                            basinPlantType = speciesNoise > 0.23f ? FLOWER_PINK : FLOWER_PURPLE;
                        }
                        c->setLocalBlockAt(lx, finalHeight + 1, lz, basinPlantType);
                    }
                }
            }

            bool canPlantHere = finalHeight + 1 < 256
                                && finalTopBlock == GRASS
                                && c->getLocalBlockAt(lx, finalHeight + 1, lz) == EMPTY
                                && !lakeWater
                                && !riverWater
                                && !basinColumn;
            bool flowerBiome = canPlantHere
                               && slope < 2.35f;

            if(canPlantHere) {
                float moistureFromWater = glm::clamp(riverInfo.bank, 0.f, 1.f);
                moistureFromWater = glm::clamp(moistureFromWater, 0.f, 1.f);
                float elevationFade = 1.f - smoothInterp(144.f, 176.f, static_cast<float>(finalHeight));
                float grassFieldNoise = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(320.f, -140.f)) / 24.f));
                float grassDetailNoise = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(-90.f, 420.f)) / 9.f));
                float grassSwathMask = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(-520.f, 260.f)) / 96.f));
                float barePatchMask = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(860.f, -510.f)) / 58.f));
                float grassLikelihood = 0.025f
                                        + 0.24f * moistureFromWater
                                        + 0.04f * elevationFade
                                        + 0.08f * grassFieldNoise;
                float grassSwathKeep = smoothInterp(0.42f, 0.70f, grassSwathMask);
                float barePatchKeep = smoothInterp(0.30f, 0.78f, barePatchMask);
                grassLikelihood *= glm::mix(0.18f, 1.05f, grassSwathKeep * barePatchKeep);
                grassLikelihood = glm::clamp(grassLikelihood, 0.f, 0.42f);

                float flowerCluster = remapNoise01(fbm((glm::vec2(wx, wz) + glm::vec2(110.f, 65.f)) / 42.f, 3, 0.58f));
                float flowerPatch = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(-250.f, 175.f)) / 15.f));
                float flowerSwathMask = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(640.f, -220.f)) / 170.f));
                float flowerSpread = smoothInterp(0.50f, 0.76f, flowerCluster);
                float flowerDensity = glm::clamp(0.10f
                                                 + 0.14f * moistureFromWater
                                                 + 0.32f * flowerSpread,
                                                 0.f, 0.55f);
                float swathKeep = smoothInterp(0.30f, 0.62f, flowerSwathMask);
                flowerDensity *= swathKeep;
                if(!flowerBiome) {
                    flowerDensity = 0.f;
                }
                bool flowerRegion = flowerBiome
                                    && flowerSwathMask > 0.34f
                                    && flowerCluster > 0.48f
                                    && flowerPatch > 0.34f;
                float placementRoll = columnRandom01(wx, wz);

                if(flowerRegion && placementRoll < flowerDensity * 0.62f) {
                    float colorMix = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(28.f, -360.f)) / 11.f));
                    float speciesNoise = remapNoise01(glm::perlin((glm::vec2(wx, wz) + glm::vec2(420.f, 90.f)) / 19.f));
                    BlockType flowerType;

                    if(speciesNoise > 0.52f) {
                        flowerType = FLOWER_DAISY;
                    } else if(speciesNoise > 0.40f) {
                        flowerType = FLOWER_DANDELION;
                    } else if(speciesNoise > 0.28f) {
                        flowerType = FLOWER_FORGETMENOT;
                    } else {
                        flowerType = colorMix > 0.50f ? FLOWER_PINK : FLOWER_PURPLE;
                    }
                    c->setLocalBlockAt(lx, finalHeight + 1, lz, flowerType);
                } else if(placementRoll < grassLikelihood) {
                    float grassHeightNoise = glm::clamp(0.55f * grassFieldNoise + 0.45f * grassDetailNoise, 0.f, 1.f);
                    BlockType grassType = TALL_GRASS_SHORT;
                    if(grassHeightNoise > 0.74f) {
                        grassType = TALL_GRASS_TALL;
                    } else if(grassHeightNoise > 0.40f) {
                        grassType = TALL_GRASS_MED;
                    }
                    c->setLocalBlockAt(lx, finalHeight + 1, lz, grassType);
                }
            }

            c->setLocalBlockAt(lx, 0, lz, BEDROCK);
        }
    }

    {
        auto setStructureBlock = [&](int wx, int wy, int wz, BlockType type) {
            if(wy <= 0 || wy >= 256) {
                return;
            }
            if(wx < chunkX || wx >= chunkX + 16 || wz < chunkZ || wz >= chunkZ + 16) {
                return;
            }
            unsigned int lx = static_cast<unsigned int>(wx - chunkX);
            unsigned int ly = static_cast<unsigned int>(wy);
            unsigned int lz = static_cast<unsigned int>(wz - chunkZ);
            if(!canGiantMushroomReplace(c->getLocalBlockAt(lx, ly, lz))) {
                return;
            }
            c->setLocalBlockAt(lx, ly, lz, type);
        };

        auto canPlaceChunkyMushroom = [&](glm::ivec2 pos) {
            int mx = pos.x;
            int mz = pos.y;
            int stemHeight = 9;
            int baseY = terrainSurfaceHeight(mx, mz);
            int capBaseY = baseY + stemHeight + 1;

            if(mx < chunkX + 5 || mx >= chunkX + 11 ||
               mz < chunkZ + 5 || mz >= chunkZ + 11) {
                return false;
            }

            auto localHasGiantMushroom = [&](int wx, int wy, int wz) {
                if(wy <= 0 || wy >= 256 ||
                   wx < chunkX || wx >= chunkX + 16 ||
                   wz < chunkZ || wz >= chunkZ + 16) {
                    return false;
                }
                return isGiantMushroomBlock(c->getLocalBlockAt(wx - chunkX, wy, wz - chunkZ));
            };

            auto touchesExistingMushroom = [&](int wx, int wy, int wz) {
                for(int oz = -1; oz <= 1; ++oz) {
                    for(int oy = -1; oy <= 1; ++oy) {
                        for(int ox = -1; ox <= 1; ++ox) {
                            if(localHasGiantMushroom(wx + ox, wy + oy, wz + oz)) {
                                return true;
                            }
                        }
                    }
                }
                return false;
            };

            for(int y = baseY + 1; y <= baseY + stemHeight; ++y) {
                if(y <= 0 || y >= 256) {
                    return false;
                }
                BlockType existing = c->getLocalBlockAt(mx - chunkX, y, mz - chunkZ);
                if(!canGiantMushroomReplace(existing) || touchesExistingMushroom(mx, y, mz)) {
                    return false;
                }
            }

            auto capTouchesMushroom = [&](int cy, int radius) {
                int r2 = radius * radius;
                for(int dz = -radius; dz <= radius; ++dz) {
                    for(int dx = -radius; dx <= radius; ++dx) {
                        if((std::abs(dx) == radius && dz == 0) ||
                           (dx == 0 && std::abs(dz) == radius)) {
                            continue;
                        }
                        if(dx * dx + dz * dz <= r2 &&
                           touchesExistingMushroom(mx + dx, cy, mz + dz)) {
                            return true;
                        }
                    }
                }
                return false;
            };

            if(capTouchesMushroom(capBaseY, 5)) {
                return false;
            }

            return true;
        };

        auto placeChunkyMushroom = [&](glm::ivec2 pos, bool wallVariant) {
            if(!canPlaceChunkyMushroom(pos)) {
                return;
            }

            int mx = pos.x;
            int mz = pos.y;
            int stemHeight = 9;
            BlockType stemBlock = wallVariant ? MUSHROOM_WHITE_STEM : MUSHROOM_BROWNSTEM;
            BlockType capBlock = wallVariant ? MUSHROOM_RED_SPECK : MUSHROOM_BROWN;
            int baseY = terrainSurfaceHeight(mx, mz);
            int capBaseY = baseY + stemHeight + 1;

            for(int y = baseY + 1; y <= baseY + stemHeight; ++y) {
                setStructureBlock(mx, y, mz, stemBlock);
            }

            auto placeDisk = [&](int cy, int radius, BlockType block) {
                int r2 = radius * radius;
                for(int dz = -radius; dz <= radius; ++dz) {
                    for(int dx = -radius; dx <= radius; ++dx) {
                        if((std::abs(dx) == radius && dz == 0) ||
                           (dx == 0 && std::abs(dz) == radius)) {
                            continue;
                        }
                        if(dx * dx + dz * dz <= r2) {
                            setStructureBlock(mx + dx, cy, mz + dz, block);
                        }
                    }
                }
            };

            std::vector<glm::ivec3> whiteSpots;

            auto placeRedCapDisk = [&](int cy, int radius) {
                int r2 = radius * radius;
                auto touchesWhiteSpot = [&](int wx, int wy, int wz) {
                    for(const glm::ivec3& spot : whiteSpots) {
                        if(std::abs(spot.x - wx) <= 1 &&
                           std::abs(spot.y - wy) <= 1 &&
                           std::abs(spot.z - wz) <= 1) {
                            return true;
                        }
                    }
                    return false;
                };

                for(int dz = -radius; dz <= radius; ++dz) {
                    for(int dx = -radius; dx <= radius; ++dx) {
                        if((std::abs(dx) == radius && dz == 0) ||
                           (dx == 0 && std::abs(dz) == radius)) {
                            continue;
                        }
                        if(dx * dx + dz * dz <= r2) {
                            int bx = mx + dx;
                            int bz = mz + dz;
                            bool whiteSpot = columnRandom01(bx + 1187, bz + cy * 37) < (1.f / 9.f) &&
                                             !touchesWhiteSpot(bx, cy, bz);
                            if(whiteSpot) {
                                whiteSpots.push_back(glm::ivec3(bx, cy, bz));
                            }
                            setStructureBlock(bx, cy, bz,
                                              whiteSpot ? MUSHROOM_WHITE_SPOT : MUSHROOM_RED_SPECK);
                        }
                    }
                }
            };

            if(wallVariant) {
                placeRedCapDisk(capBaseY, 5);
                placeRedCapDisk(capBaseY + 1, 5);
                placeRedCapDisk(capBaseY + 2, 5);
                placeRedCapDisk(capBaseY + 3, 4);
                placeRedCapDisk(capBaseY + 4, 4);
                placeRedCapDisk(capBaseY + 5, 4);
            } else {
                placeDisk(capBaseY, 5, capBlock);
            }
        };

        constexpr int kGiantMushroomSpacing = 6;
        int minCellX = static_cast<int>(std::floor(static_cast<float>(chunkX + 5) /
                                                   static_cast<float>(kGiantMushroomSpacing)));
        int maxCellX = static_cast<int>(std::floor(static_cast<float>(chunkX + 10) /
                                                   static_cast<float>(kGiantMushroomSpacing)));
        int minCellZ = static_cast<int>(std::floor(static_cast<float>(chunkZ + 5) /
                                                   static_cast<float>(kGiantMushroomSpacing)));
        int maxCellZ = static_cast<int>(std::floor(static_cast<float>(chunkZ + 10) /
                                                   static_cast<float>(kGiantMushroomSpacing)));
        for(int cellZ = minCellZ; cellZ <= maxCellZ; ++cellZ) {
            for(int cellX = minCellX; cellX <= maxCellX; ++cellX) {
                float jitterX = columnRandom01(cellX + 3301, cellZ - 1723);
                float jitterZ = columnRandom01(cellX - 701, cellZ + 5209);
                int mx = static_cast<int>(std::floor((static_cast<float>(cellX) + 0.18f + 0.64f * jitterX) *
                                                     static_cast<float>(kGiantMushroomSpacing)));
                int mz = static_cast<int>(std::floor((static_cast<float>(cellZ) + 0.18f + 0.64f * jitterZ) *
                                                     static_cast<float>(kGiantMushroomSpacing)));

                float bestScore = 0.f;
                glm::ivec2 bestPos(mx, mz);
                bool bestRedMushroom = false;
                for(int dz = -14; dz <= 14; dz += 2) {
                    for(int dx = -14; dx <= 14; dx += 2) {
                        int sx = mx + dx;
                        int sz = mz + dz;
                        if(sx < chunkX + 5 || sx >= chunkX + 11 ||
                           sz < chunkZ + 5 || sz >= chunkZ + 11) {
                            continue;
                        }
                        float basinAmount = mushroomBasinAmountAt(sx, sz);
                        int baseY = terrainSurfaceHeight(sx, sz);
                        int waterLevel = mushroomBasinWaterLevelAt(sx, sz);
                        if(baseY < waterLevel) {
                            continue;
                        }
                        BlockType baseBlock = c->getLocalBlockAt(sx - chunkX, baseY, sz - chunkZ);
                        float wallFavor = smoothInterp(0.08f, 0.40f, basinAmount) *
                                          (1.f - smoothInterp(0.72f, 0.96f, basinAmount));
                        bool groveSurface = (baseBlock == PEBBLE || baseBlock == GRASS) &&
                                            basinAmount > kBasinDryThreshold &&
                                            baseY <= waterLevel + 26;
                        float shelfFavor = groveSurface
                                            ? 1.f - smoothInterp(static_cast<float>(waterLevel + 4),
                                                                 static_cast<float>(waterLevel + 26),
                                                                 static_cast<float>(baseY))
                                            : 0.f;
                        shelfFavor = glm::max(shelfFavor, groveSurface ? 0.42f : 0.f);
                        float spawnFavor = glm::max(wallFavor, shelfFavor);
                        if(spawnFavor <= 0.f) {
                            continue;
                        }

                        float shroomField = remapNoise01(fbm((glm::vec2(sx, sz) + glm::vec2(-780.f, 315.f)) / 30.f,
                                                             3, 0.58f));
                        float preBasinElevationFade = 1.f - smoothInterp(150.f,
                                                                          205.f,
                                                                          static_cast<float>(cachedNaturalHeight(sx, sz)));
                        float mountainBiomeFade = 1.f - 0.85f * smoothInterp(0.24f, 0.72f, mountainAmountAt(sx, sz));
                        float mushroomElevationFade = glm::clamp(preBasinElevationFade * mountainBiomeFade, 0.f, 1.f);
                        float baseScore = spawnFavor * (0.65f + 0.35f * shroomField);
                        float heightAboveWater = static_cast<float>(baseY - waterLevel);
                        bool redCandidate = heightAboveWater < 14.f;
                        float score = redCandidate ? baseScore : baseScore * mushroomElevationFade;
                        if(!redCandidate && mushroomElevationFade <= 0.f) {
                            continue;
                        }
                        if(!canPlaceChunkyMushroom(glm::ivec2(sx, sz))) {
                            continue;
                        }
                        if(score > bestScore) {
                            bestScore = score;
                            bestPos = glm::ivec2(sx, sz);
                            bestRedMushroom = redCandidate;
                        }
                    }
                }

                if(bestScore > 0.006f &&
                   columnRandom01(cellX + 901, cellZ - 337) < glm::clamp(0.72f + 0.95f * bestScore, 0.f, 0.98f)) {
                    placeChunkyMushroom(bestPos, bestRedMushroom);
                }
            }
        }
    }
}

Terrain::Terrain(OpenGLContext *context)
    : m_chunks(), m_generatedTerrain(),
       mp_context(context)
{}

Terrain::~Terrain() {
}

// Combine two 32-bit ints into one 64-bit int
// where the upper 32 bits are X and the lower 32 bits are Z
int64_t toKey(int x, int z) {
    int64_t xz = 0xffffffffffffffff;
    int64_t x64 = x;
    int64_t z64 = z;

    // Set all lower 32 bits to 1 so we can & with Z later
    xz = (xz & (x64 << 32)) | 0x00000000ffffffff;

    // Set all upper 32 bits to 1 so we can & with XZ
    z64 = z64 | 0xffffffff00000000;

    // Combine
    xz = xz & z64;
    return xz;
}

glm::ivec2 toCoords(int64_t k) {
    // Z is lower 32 bits
    int64_t z = k & 0x00000000ffffffff;
    // If the most significant bit of Z is 1, then it's a negative number
    // so we have to set all the upper 32 bits to 1.
    // Note the 8    V
    if(z & 0x0000000080000000) {
        z = z | 0xffffffff00000000;
    }
    int64_t x = (k >> 32);

    return glm::ivec2(x, z);
}

// Surround calls to this with try-catch if you don't know whether
// the coordinates at x, y, z have a corresponding Chunk
BlockType Terrain::getGlobalBlockAt(int x, int y, int z) const
{
    if(hasChunkAt(x, z)) {
        // Just disallow action below or above min/max height,
        // but don't crash the game over it.
        if(y < 0 || y >= 256) {
            return EMPTY;
        }
        const uPtr<Chunk> &c = getChunkAt(x, z);
        glm::vec2 chunkOrigin = glm::vec2(floor(x / 16.f) * 16, floor(z / 16.f) * 16);
        return c->getLocalBlockAt(static_cast<unsigned int>(x - chunkOrigin.x),
                                  static_cast<unsigned int>(y),
                                  static_cast<unsigned int>(z - chunkOrigin.y));
    }
    else {
        throw std::out_of_range("Coordinates " + std::to_string(x) +
                                " " + std::to_string(y) + " " +
                                std::to_string(z) + " have no Chunk!");
    }
}

BlockType Terrain::getGlobalBlockAt(glm::vec3 p) const {
    return getGlobalBlockAt(p.x, p.y, p.z);
}

bool Terrain::hasChunkAt(int x, int z) const {
    // Map x and z to their nearest Chunk corner
    // By flooring x and z, then multiplying by 16,
    // we clamp (x, z) to its nearest Chunk-space corner,
    // then scale back to a world-space location.
    // Note that floor() lets us handle negative numbers
    // correctly, as floor(-1 / 16.f) gives us -1, as
    // opposed to (int)(-1 / 16.f) giving us 0 (incorrect!).
    int xFloor = static_cast<int>(glm::floor(x / 16.f));
    int zFloor = static_cast<int>(glm::floor(z / 16.f));
    return m_chunks.find(toKey(16 * xFloor, 16 * zFloor)) != m_chunks.end();
}


uPtr<Chunk>& Terrain::getChunkAt(int x, int z) {
    int xFloor = static_cast<int>(glm::floor(x / 16.f));
    int zFloor = static_cast<int>(glm::floor(z / 16.f));
    return m_chunks[toKey(16 * xFloor, 16 * zFloor)];
}


const uPtr<Chunk>& Terrain::getChunkAt(int x, int z) const {
    int xFloor = static_cast<int>(glm::floor(x / 16.f));
    int zFloor = static_cast<int>(glm::floor(z / 16.f));
    return m_chunks.at(toKey(16 * xFloor, 16 * zFloor));
}

void Terrain::setGlobalBlockAt(int x, int y, int z, BlockType t)
{
    if(hasChunkAt(x, z)) {
        uPtr<Chunk> &c = getChunkAt(x, z);
        glm::vec2 chunkOrigin = glm::vec2(floor(x / 16.f) * 16, floor(z / 16.f) * 16);
        int localX = static_cast<int>(x - chunkOrigin.x);
        int localZ = static_cast<int>(z - chunkOrigin.y);

        c->setLocalBlockAt(static_cast<unsigned int>(localX),
                           static_cast<unsigned int>(y),
                           static_cast<unsigned int>(localZ),
                           t);
    }
    else {
        throw std::out_of_range("Coordinates " + std::to_string(x) +
                                " " + std::to_string(y) + " " +
                                std::to_string(z) + " have no Chunk!");
    }
}

Chunk* Terrain::instantiateChunkAt(int x, int z) {
    uPtr<Chunk> chunk = mkU<Chunk>(mp_context, x, z);
    Chunk *cPtr = chunk.get();
    m_chunks[toKey(x, z)] = std::move(chunk);
    // Set the neighbor pointers of itself and its neighbors
    if(hasChunkAt(x, z + 16)) {
        auto &chunkNorth = m_chunks[toKey(x, z + 16)];
        cPtr->linkNeighbor(chunkNorth, ZPOS);
    }
    if(hasChunkAt(x, z - 16)) {
        auto &chunkSouth = m_chunks[toKey(x, z - 16)];
        cPtr->linkNeighbor(chunkSouth, ZNEG);
    }
    if(hasChunkAt(x + 16, z)) {
        auto &chunkEast = m_chunks[toKey(x + 16, z)];
        cPtr->linkNeighbor(chunkEast, XPOS);
    }
    if(hasChunkAt(x - 16, z)) {
        auto &chunkWest = m_chunks[toKey(x - 16, z)];
        cPtr->linkNeighbor(chunkWest, XNEG);
    }
    return cPtr;
}

// TODO: When you make Chunk inherit from Drawable, change this code so
// it draws each Chunk with the given ShaderProgram
void Terrain::draw(int minX, int maxX, int minZ, int maxZ, ShaderProgram *shaderProgram) {
    // Opaque geometry first gives the depth buffer solid terrain to work with.
    for (int x = minX; x < maxX; x += 16) {
        for (int z = minZ; z < maxZ; z += 16) {
            if (!hasChunkAt(x, z)) continue;
            uPtr<Chunk>& chunk = getChunkAt(x, z);
            if (!chunk->m_hasVBOData) continue;  // not ready
            // build mesh on first draw if not yet uploaded
            if (chunk->elemCount(INDEX) <= 0) continue;
            shaderProgram->drawInterleaved(*chunk, INTERLEAVED, INDEX);
        }
    }

    // Transparent geometry draws second so blended water layers over terrain
    // instead of punching strange holes through it.
    for (int x = minX; x < maxX; x += 16) {
        for (int z = minZ; z < maxZ; z += 16) {
            if (!hasChunkAt(x, z)) continue;
            uPtr<Chunk>& chunk = getChunkAt(x, z);
            if (!chunk->m_hasVBOData) continue;  // not ready
            if (chunk->elemCount(INDEX_TRANSPARENT) <= 0) continue;
            shaderProgram->drawInterleaved(
                *chunk, INTERLEAVED_TRANSPARENT,
                INDEX_TRANSPARENT
            );
        }
    }
}

void Terrain::drawOpaque(int minX, int maxX, int minZ, int maxZ,
                         ShaderProgram *ShaderProgram) {
    for (int x = minX; x < maxX; x += 16) {
        for (int z = minZ; z < maxZ; z += 16) {
            if (!hasChunkAt(x, z)) continue;
            uPtr<Chunk>& chunk = getChunkAt(x, z);
            if (!chunk->m_hasVBOData) continue;
            ShaderProgram->drawInterleaved(*chunk, INTERLEAVED, INDEX);
        }
    }
}

void Terrain::multithreadedWork(glm::vec3 playerPos) {
    tryExpansionThreaded(playerPos);
    checkThreadResults();
}

void Terrain::tryExpansionThreaded(glm::vec3 playerPos) {
    glm::vec2 pPos(playerPos.x, playerPos.z);
    constexpr int zoneSize = 64;
    constexpr int zoneRadius = 1;
    glm::ivec2 currZone(zoneSize * glm::ivec2(glm::floor(pPos / static_cast<float>(zoneSize))));

    // Keep initial terrain generation small enough to show up quickly.
    for (int dx = -zoneRadius * zoneSize; dx <= zoneRadius * zoneSize; dx += zoneSize) {
        for (int dz = -zoneRadius * zoneSize; dz <= zoneRadius * zoneSize; dz += zoneSize) {
            int zx = currZone.x + dx;
            int zz = currZone.y + dz;
            int64_t key = toKey(zx, zz);

            if (m_generatedTerrain.find(key) == m_generatedTerrain.end()) {
                // Zone doesn't exist yet -> BlockTypeWorker
                m_generatedTerrain.insert(key); // mark so we don't spawn twice

                // Instantiate empty chunks on main thread (touches m_chunks map)
                std::vector<Chunk*> chunks;
                for (int x = zx; x < zx + zoneSize; x += 16) {
                    for (int z = zz; z < zz + zoneSize; z += 16) {
                        if (!hasChunkAt(x, z)) {
                            chunks.push_back(instantiateChunkAt(x, z));
                        } else {
                            chunks.push_back(getChunkAt(x, z).get());
                        }
                    }
                }
                spawnBlockTypeWorker(zx, zz, chunks);
            } else {
                // Zone exists -> check its chunks for missing VBO data
                for (int x = zx; x < zx + zoneSize; x += 16) {
                    for (int z = zz; z < zz + zoneSize; z += 16) {
                        if (hasChunkAt(x, z)) {
                            Chunk* c = getChunkAt(x, z).get();
                            if (c->m_hasBlockData && !c->m_hasVBOData
                                && !c->m_vboInFlight) {
                                c->m_vboInFlight = true;
                                spawnVBOWorker(c);
                            }
                        }
                    }
                }
            }
        }
    }
}

void Terrain::spawnBlockTypeWorker(int zx, int zz, std::vector<Chunk*> chunks) {
    BlockTypeWorker* w = new BlockTypeWorker(zx, zz, std::move(chunks), this);
    QThreadPool::globalInstance()->start(w);
}

void Terrain::spawnVBOWorker(Chunk* c) {
    VBOWorker* w = new VBOWorker(c, this);
    QThreadPool::globalInstance()->start(w);
}

void Terrain::checkThreadResults() {
    // 1) Chunks whose blocks finished -> spawn VBOWorkers
    m_chunksThatHaveBlockDataLock.lock();
    std::unordered_set<Chunk*> blockReady = std::move(m_chunksThatHaveBlockData);
    m_chunksThatHaveBlockData.clear();
    m_chunksThatHaveBlockDataLock.unlock();

    for (Chunk* c : blockReady) {
        spawnVBOWorker(c);
    }

    // 2) Chunks whose VBO data finished -> upload on main thread
    m_chunksThatHaveVBOsLock.lock();
    std::vector<ChunkVBOData> vboReady = std::move(m_chunksThatHaveVBOs);
    m_chunksThatHaveVBOs.clear();
    m_chunksThatHaveVBOsLock.unlock();

    for (ChunkVBOData& data : vboReady) {
        data.mp_chunk->sendVBOdata(data.m_vboDataOpaque,
                data.m_idxDataOpaque,
                data.m_vboDataTransparent,
                data.m_idxDataTransparent);
        data.mp_chunk->m_hasVBOData = true;
        data.mp_chunk->m_vboInFlight = false;
    }
}
