#include "chunk.h"


Chunk::Chunk(OpenGLContext* context, int x, int z) : Drawable(context), m_blocks(), minX(x), minZ(z), m_neighbors{{XPOS, nullptr}, {XNEG, nullptr}, {ZPOS, nullptr}, {ZNEG, nullptr}}
{
    std::fill_n(m_blocks.begin(), 65536, EMPTY);
}

struct FaceData {
    Direction  dir;
    glm::ivec3 neighborOffset;
    glm::vec4  normal;
    glm::vec4  verts[4];
};

static const std::array<FaceData, 6> FACES {{
    // +X
    {
        XPOS, { 1, 0, 0 },
        { 1, 0, 0, 0 },
        {{1,0,1,1}, {1,1,1,1}, {1,1,0,1}, {1,0,0,1}}
    },
    // -X
    {
        XNEG, { -1, 0, 0 },
        { -1, 0, 0, 0 },
        {{0,0,0,1}, {0,1,0,1}, {0,1,1,1}, {0,0,1,1}}
    },
    // +Y
    {
        YPOS, { 0, 1, 0 },
        { 0, 1, 0, 0 },
        {{0,1,0,1}, {0,1,1,1}, {1,1,1,1}, {1,1,0,1}}
    },
    // -Y
    {
        YNEG, { 0, -1, 0 },
        { 0, -1, 0, 0 },
        {{0,0,1,1}, {0,0,0,1}, {1,0,0,1}, {1,0,1,1}}
    },
    // +Z
    {
        ZPOS, { 0, 0, 1 },
        { 0, 0, 1, 0 },
        {{0,0,1,1}, {0,1,1,1}, {1,1,1,1}, {1,0,1,1}}
    },
    // -Z
    {
        ZNEG, { 0, 0, -1 },
        { 0, 0, -1, 0 },
        {{1,0,0,1}, {1,1,0,1}, {0,1,0,1}, {0,0,0,1}}
    }
}};

namespace {

bool isPlantBlock(BlockType t) {
    switch(t) {
    case FLOWER_DANDELION:
    case FLOWER_DAISY:
    case FLOWER_PURPLE:
    case FLOWER_PINK:
    case FLOWER_FORGETMENOT:
    case ALGAE:
    case TINY_MUSHROOM_RED:
    case TINY_MUSHROOM_BROWN:
    case TALL_GRASS_SHORT:
    case TALL_GRASS_MED:
    case TALL_GRASS_TALL:
    case SHROOM_RED:
    case SHROOM_BROWN:
    case JUNGLE_HANGING:
        return true;
    default:
        return false;
    }
}

bool isBlendedTransparentBlock(BlockType t) {
    return t == WATER || t == LAVA;
}

}

void Chunk::generateVBOdata(std::vector<float>& opaqueVerts,
                            std::vector<GLuint>& opaqueIndices,
                            std::vector<float>& transparentVerts,
                            std::vector<GLuint>& transparentIndices) {

    // Interleaved vertex layout: pos(4) | nor(4) | col(4) | uv(2) | anim(1)
    constexpr int kFloatsPerVertex = 15;

    // Atlas is 16x16 tiles packed into a 256x256 image.
    constexpr float kAtlasTiles = 16.f;

    auto tileFor = [](BlockType t, Direction dir) -> glm::ivec2 {
        switch (t) {
        case GRASS:
            if (dir == YPOS) return { 8, 2 }; // grass top
            if (dir == YNEG) return { 2, 0 }; // grass bottom (dirt)
            return { 3, 0 };                  // grass side
        case DIRT:  return { 2, 0 };
        case MOUNTAINDARK:  return { 8, 10 };
        case MOUNTAINMID:   return { 8, 11 };
        case MOUNTAINLIGHT: return { 8, 12 };
        case WATER: return { 14, 12 };
        case LAVA:  return { 15, 15 };
        case SNOW:    return { 2, 4 };
        case BEDROCK: return { 1, 1 };
        case SAND:    return { 2, 1 };
        case PEBBLE:  return { 9, 10 };
        case RAINBOW_RED: return { 2, 7 };
        case RAINBOW_ORANGE: return { 2, 8 };
        case RAINBOW_YELLOW: return { 2, 9 };
        case RAINBOW_GREEN: return { 2, 10 };
        case RAINBOW_BLUE: return { 2, 11 };
        case RAINBOW_PURPLE: return { 2, 12 };
        case CLOUD_WHITE: return { 2, 13 };
        case CLOUD_GREY: return { 2, 14 };
        case FLOWER_DANDELION: return { 11, 10 };
        case FLOWER_DAISY: return { 12, 10 };
        case FLOWER_PURPLE: return { 13, 10 };
        case FLOWER_PINK: return { 14, 10 };
        case FLOWER_FORGETMENOT: return { 12, 11 };
        case ALGAE: return { 11, 15 };
        case TINY_MUSHROOM_RED: return { 12, 1 };
        case TINY_MUSHROOM_BROWN: return { 13, 1 };
        case TALL_GRASS_SHORT: return { 9, 5 };
        case TALL_GRASS_MED: return { 11, 5 };
        case TALL_GRASS_TALL: return { 14, 5 };
        case MUSHROOM_RED_SPECK: return { 13, 7 };
        case MUSHROOM_WHITE_SPOT: return { 12, 7 };
        case MUSHROOM_WHITE_STEM: return { 13, 8 };
        case MUSHROOM_BROWNSTEM: return { 14, 8 };
        case MUSHROOM_BROWN: return { 14, 7 };
        case SHROOM_RED: return { 12, 1 };
        case SHROOM_BROWN: return { 13, 1 };
        case BIRCH_TRUNK:
            return (dir == YPOS || dir == YNEG) ? glm::ivec2(5, 15) : glm::ivec2(4, 15);
        case BIRCH_LEAVES: return { 7, 14 };
        case WILLOW_TRUNK:
            return (dir == YPOS || dir == YNEG) ? glm::ivec2(6, 15) : glm::ivec2(5, 14);
        case WILLOW_LEAVES: return { 8, 14 };
        case JUNGLE_TRUNK: return { 12, 14 };
        case JUNGLE_LEAVES: return { 11, 14 };
        case JUNGLE_HANGING: return { 11, 15 };
        default:      return { 15, 0 }; // debug tile
        }
    };

    auto uvsForTile = [kAtlasTiles](const glm::ivec2& tile) -> std::array<glm::vec2, 4> {
        const float u0 = tile.x / kAtlasTiles;
        const float u1 = (tile.x + 1) / kAtlasTiles;
        const float v0 = (tile.y + 1) / kAtlasTiles;
        const float v1 = tile.y / kAtlasTiles;
        return {{
            {u0, v0}, {u0, v1}, {u1, v1}, {u1, v0}
        }};
    };

    auto insetUVsForTile = [kAtlasTiles](const glm::ivec2& tile) -> std::array<glm::vec2, 4> {
        constexpr float kInsetTexels = 0.5f;
        const float du = kInsetTexels / (16.f * kAtlasTiles);
        const float dv = kInsetTexels / (16.f * kAtlasTiles);
        const float u0 = tile.x / kAtlasTiles + du;
        const float u1 = (tile.x + 1) / kAtlasTiles - du;
        const float v0 = (tile.y + 1) / kAtlasTiles - dv;
        const float v1 = tile.y / kAtlasTiles + dv;
        return {{
            {u0, v0}, {u0, v1}, {u1, v1}, {u1, v0}
        }};
    };

    auto blockColor = [](BlockType t) -> glm::vec4 {
        switch (t) {
        case GRASS: return { 95.f/255.f, 159.f/255.f, 53.f/255.f, 1.f };
        case DIRT:  return { 121.f/255.f, 85.f/255.f, 58.f/255.f, 1.f };
        case MOUNTAINDARK:  return { 0.48f, 0.47f, 0.47f, 1.f };
        case MOUNTAINMID:   return { 0.64f, 0.64f, 0.64f, 1.f };
        case MOUNTAINLIGHT: return { 0.82f, 0.82f, 0.82f, 1.f };
        case WATER:   return { 0.f, 0.f, 0.75f, 1.f };
        case LAVA:    return { 1.f, 0.35f, 0.05f, 1.f };
        case SNOW:    return { 1.f, 1.f, 1.f, 1.f };
        case BEDROCK: return { 0.3f, 0.3f, 0.3f, 1.f };
        case SAND:    return { 203.f/255.f, 184.f/255.f, 122.f/255.f, 1.f };
        case PEBBLE:  return { 0.68f, 0.68f, 0.64f, 1.f };
        case RAINBOW_RED: return { 0.9f, 0.1f, 0.08f, 1.f };
        case RAINBOW_ORANGE: return { 1.f, 0.48f, 0.08f, 1.f };
        case RAINBOW_YELLOW: return { 1.f, 0.9f, 0.1f, 1.f };
        case RAINBOW_GREEN: return { 0.1f, 0.75f, 0.22f, 1.f };
        case RAINBOW_BLUE: return { 0.12f, 0.42f, 0.95f, 1.f };
        case RAINBOW_PURPLE: return { 0.45f, 0.2f, 0.9f, 1.f };
        case CLOUD_WHITE: return { 0.95f, 0.95f, 0.98f, 1.f };
        case CLOUD_GREY: return { 0.68f, 0.72f, 0.76f, 1.f };
        case FLOWER_DANDELION: return { 0.95f, 0.82f, 0.16f, 1.f };
        case FLOWER_DAISY: return { 0.95f, 0.94f, 0.86f, 1.f };
        case FLOWER_PURPLE: return { 0.55f, 0.22f, 0.78f, 1.f };
        case FLOWER_PINK: return { 0.95f, 0.46f, 0.68f, 1.f };
        case FLOWER_FORGETMENOT: return { 0.36f, 0.58f, 0.95f, 1.f };
        case ALGAE: return { 0.07f, 0.42f, 0.24f, 1.f };
        case TINY_MUSHROOM_RED: return { 0.85f, 0.08f, 0.06f, 3.f };
        case TINY_MUSHROOM_BROWN: return { 0.45f, 0.27f, 0.15f, 1.f };
        case TALL_GRASS_SHORT: return { 0.30f, 0.58f, 0.16f, 1.f };
        case TALL_GRASS_MED: return { 0.25f, 0.52f, 0.13f, 1.f };
        case TALL_GRASS_TALL: return { 0.20f, 0.46f, 0.11f, 1.f };
        case MUSHROOM_RED_SPECK: return { 0.90f, 0.08f, 0.05f, 1.f };
        case MUSHROOM_WHITE_SPOT: return { 0.96f, 0.91f, 0.78f, 2.f };
        case MUSHROOM_WHITE_STEM: return { 0.86f, 0.80f, 0.68f, 2.f };
        case MUSHROOM_BROWNSTEM: return { 0.52f, 0.34f, 0.20f, 1.f };
        case MUSHROOM_BROWN: return { 0.43f, 0.26f, 0.16f, 1.f };
        case SHROOM_RED: return { 0.85f, 0.08f, 0.06f, 3.f };
        case SHROOM_BROWN: return { 0.45f, 0.27f, 0.15f, 1.f };
        case BIRCH_TRUNK: return { 0.86f, 0.82f, 0.73f, 1.f };
        case BIRCH_LEAVES: return { 0.36f, 0.52f, 0.16f, 1.f };
        case WILLOW_TRUNK: return { 0.42f, 0.28f, 0.14f, 1.f };
        case WILLOW_LEAVES: return { 0.28f, 0.48f, 0.18f, 1.f };
        case JUNGLE_TRUNK: return { 0.34f, 0.22f, 0.13f, 1.f };
        case JUNGLE_LEAVES: return { 0.06f, 0.42f, 0.18f, 1.f };
        case JUNGLE_HANGING: return { 0.08f, 0.36f, 0.12f, 1.f };
        default:      return { 1.f, 0.f, 1.f, 1.f };  // debug purple
        }
    };

    auto appendFace = [kFloatsPerVertex](
            std::vector<float>& verts,
            std::vector<GLuint>& indices,
            const FaceData& face,
            const glm::vec4& col,
            const std::array<glm::vec2, 4>& faceUVs,
            float animFlag,
            bool insetFace,
            float wx,
            float wy,
            float wz
    ) {
        auto base = static_cast<GLuint>(verts.size() / kFloatsPerVertex);
        const float inset = insetFace ? 0.02f : 0.f;

        for (int i = 0; i < 4; ++i) {
            glm::vec4 corner = face.verts[i] - face.normal * inset;
            const glm::vec2& uv = faceUVs[i];

            verts.push_back(corner.x + wx);
            verts.push_back(corner.y + wy);
            verts.push_back(corner.z + wz);
            verts.push_back(corner.w);

            verts.push_back(face.normal.x);
            verts.push_back(face.normal.y);
            verts.push_back(face.normal.z);
            verts.push_back(face.normal.w);

            verts.push_back(col.r);
            verts.push_back(col.g);
            verts.push_back(col.b);
            verts.push_back(col.a);

            // Keep the tile choice in the VBO so the shader can sample the atlas,
            // and tag water faces so the fragment shader can treat them specially.
            verts.push_back(uv.x);
            verts.push_back(uv.y);
            verts.push_back(animFlag);
        }

        indices.insert(indices.end(), {
                base, base + 1, base + 2,
                base, base + 2, base + 3
                });
    };

    auto appendCrossedPlant = [kFloatsPerVertex](
            std::vector<float>& verts,
            std::vector<GLuint>& indices,
            const glm::vec4& col,
            const std::array<glm::vec2, 4>& faceUVs,
            float wx,
            float wy,
            float wz
    ) {
        const std::array<std::array<glm::vec4, 4>, 2> planes = {{
            {{
                {0.f, 0.f, 0.f, 1.f},
                {0.f, 1.f, 0.f, 1.f},
                {1.f, 1.f, 1.f, 1.f},
                {1.f, 0.f, 1.f, 1.f}
            }},
            {{
                {1.f, 0.f, 0.f, 1.f},
                {1.f, 1.f, 0.f, 1.f},
                {0.f, 1.f, 1.f, 1.f},
                {0.f, 0.f, 1.f, 1.f}
            }}
        }};

        const std::array<glm::vec3, 2> normals = {{
            glm::normalize(glm::vec3(1.f, 0.f, -1.f)),
            glm::normalize(glm::vec3(1.f, 0.f,  1.f))
        }};
        for(int p = 0; p < 2; ++p) {
            glm::vec3 normal = normals[p];
            auto base = static_cast<GLuint>(verts.size() / kFloatsPerVertex);

            for(int i = 0; i < 4; ++i) {
                const glm::vec4& corner = planes[p][i];
                const glm::vec2& uv = faceUVs[i];

                verts.push_back(corner.x + wx);
                verts.push_back(corner.y + wy + 0.01f);
                verts.push_back(corner.z + wz);
                verts.push_back(corner.w);

                verts.push_back(normal.x);
                verts.push_back(normal.y);
                verts.push_back(normal.z);
                verts.push_back(0.f);

                verts.push_back(col.r);
                verts.push_back(col.g);
                verts.push_back(col.b);
                verts.push_back(col.a);

                verts.push_back(uv.x);
                verts.push_back(uv.y);
                verts.push_back(0.f);
            }

            indices.insert(indices.end(), {
                base, base + 1, base + 2,
                base, base + 2, base + 3
            });
        }
    };

    //  Main loop

    for (int x = 0; x < 16; ++x) {
        for (int y = 0; y < 256; ++y) {
            for (int z = 0; z < 16; ++z) {

                BlockType t = getLocalBlockAt(x, y, z);
                if (t == EMPTY) continue;

                glm::vec4 col = blockColor(t);
                bool currTransparent = isBlendedTransparentBlock(t);
                float animFlag = (t == WATER) ? 1.f : 0.f;
                // world position -> local pos + bottom left of chunk
                float wx = static_cast<float>(x + minX);
                float wy = static_cast<float>(y);
                float wz = static_cast<float>(z + minZ);

                if(isPlantBlock(t)) {
                    const auto faceUVs = insetUVsForTile(tileFor(t, YPOS));
                    appendCrossedPlant(opaqueVerts, opaqueIndices, col, faceUVs,
                                       wx, wy, wz);
                    continue;
                }

                for (const FaceData& face : FACES) {
                    int nx = x + face.neighborOffset.x;
                    int ny = y + face.neighborOffset.y;
                    int nz = z + face.neighborOffset.z;

                    BlockType neighbor = neighborBlockAt(nx, ny, nz);
                    bool neighborTransparent = isTransparent(neighbor);
                    bool shouldDrawFace = false;

                    if(currTransparent) {
                        // Water only needs faces against air. If we also draw the water
                        // face against solid terrain, it lands on the exact same plane
                        // as the terrain face and the two surfaces flicker.
                        shouldDrawFace = (neighbor == EMPTY);
                    } else {
                        // Solid terrain should still render when touching water so the
                        // riverbed remains visible through the transparent surface.
                        shouldDrawFace = (neighbor == EMPTY) || neighborTransparent;
                    }

                    if(!shouldDrawFace) continue;

                    const auto faceUVs = uvsForTile(tileFor(t, face.dir));
                    if(currTransparent) {
                        appendFace(transparentVerts, transparentIndices, face, col, faceUVs,
                                   animFlag, true, wx, wy, wz);
                    } else {
                        appendFace(opaqueVerts, opaqueIndices, face, col, faceUVs,
                                   animFlag, false, wx, wy, wz);
                    }
                }
            }
        }
    }
}

void Chunk::sendVBOdata(std::vector<float>& opaqueVerts,
                        std::vector<GLuint>& opaqueIndices,
                        std::vector<float>& transparentVerts,
                        std::vector<GLuint>& transparentIndices) {
    bufferInterleavedData(INTERLEAVED, INDEX,
                          opaqueVerts, opaqueIndices);
    bufferInterleavedData(INTERLEAVED_TRANSPARENT, INDEX_TRANSPARENT,
                          transparentVerts, transparentIndices);
}

void Chunk::createVBOdata() {
    std::vector<float> opaqueVerts, transparentVerts;
    std::vector<GLuint> opaqueIndices, transparentIndices;
    generateVBOdata(opaqueVerts, opaqueIndices,
                    transparentVerts, transparentIndices);
    sendVBOdata(opaqueVerts, opaqueIndices,
                transparentVerts, transparentIndices);
    m_hasVBOData = true;
}

void Chunk::destroyVBOdata() {
    Drawable::destroyVBOdata();
    indexCounts[INDEX] = 0;
    indexCounts[INDEX_TRANSPARENT] = 0;
}

// Does bounds checking with at()
BlockType Chunk::getLocalBlockAt(unsigned int x, unsigned int y, unsigned int z) const {
    return m_blocks.at(x + 16 * y + 16 * 256 * z);
}

// Exists to get rid of compiler warnings about int -> unsigned int implicit conversion
BlockType Chunk::getLocalBlockAt(int x, int y, int z) const {
    return getLocalBlockAt(static_cast<unsigned int>(x), static_cast<unsigned int>(y), static_cast<unsigned int>(z));
}

// Does bounds checking with at()
void Chunk::setLocalBlockAt(unsigned int x, unsigned int y, unsigned int z, BlockType t) {
    m_blocks.at(x + 16 * y + 16 * 256 * z) = t;
}


const static std::unordered_map<Direction, Direction, EnumHash> oppositeDirection {
    {XPOS, XNEG},
    {XNEG, XPOS},
    {YPOS, YNEG},
    {YNEG, YPOS},
    {ZPOS, ZNEG},
    {ZNEG, ZPOS}
};

void Chunk::linkNeighbor(uPtr<Chunk> &neighbor, Direction dir) {
    if(neighbor != nullptr) {
        this->m_neighbors[dir] = neighbor.get();
        neighbor->m_neighbors[oppositeDirection.at(dir)] = this;
    }
}


BlockType Chunk::neighborBlockAt(int x, int y, int z) const {
    // There are no vertical chunk neighbors in this project, so above/below
    // the world is always treated like empty space.
    if (y < 0 || y > 255) {
        return EMPTY;
    }

    if (x < 0) {
        const Chunk* nb = m_neighbors.at(XNEG);
        return nb == nullptr ? EMPTY : nb->getLocalBlockAt(15, y, z);
    }
    if (x > 15) {
        const Chunk* nb = m_neighbors.at(XPOS);
        return nb == nullptr ? EMPTY : nb->getLocalBlockAt(0, y, z);
    }

    if (z < 0) {
        const Chunk* nb = m_neighbors.at(ZNEG);
        return nb == nullptr ? EMPTY : nb->getLocalBlockAt(x, y, 15);
    }
    if (z > 15) {
        const Chunk* nb = m_neighbors.at(ZPOS);
        return nb == nullptr ? EMPTY : nb->getLocalBlockAt(x, y, 0);
    }

    return getLocalBlockAt(x, y, z);
}

bool Chunk::isTransparent(BlockType t) const {
    return t == WATER || t == LAVA || isPlantBlock(t);
}
