#pragma once
#include "smartpointerhelp.h"
#include "glm_includes.h"
#include <array>
#include <unordered_map>
#include <cstddef>
#include "../drawable.h"


//using namespace std;

// C++ 11 allows us to define the size of an enum. This lets us use only one byte
// of memory to store our different block types. By default, the size of a C++ enum
// is that of an int (so, usually four bytes). This *does* limit us to only 256 different
// block types, but in the scope of this project we'll never get anywhere near that many.
enum BlockType : unsigned char
{
    EMPTY, GRASS, DIRT, MOUNTAINDARK, MOUNTAINMID, MOUNTAINLIGHT, WATER, LAVA, SNOW, BEDROCK, SAND, PEBBLE,
    RAINBOW_RED, RAINBOW_ORANGE, RAINBOW_YELLOW, RAINBOW_GREEN, RAINBOW_BLUE, RAINBOW_PURPLE,
    CLOUD_WHITE, CLOUD_GREY,
    FLOWER_DANDELION, FLOWER_DAISY, FLOWER_PURPLE, FLOWER_PINK, FLOWER_FORGETMENOT, ALGAE,
    TINY_MUSHROOM_RED, TINY_MUSHROOM_BROWN,
    TALL_GRASS_SHORT, TALL_GRASS_MED, TALL_GRASS_TALL,
    MUSHROOM_RED_SPECK, MUSHROOM_WHITE_SPOT, MUSHROOM_WHITE_STEM, MUSHROOM_BROWNSTEM, MUSHROOM_BROWN,
    SHROOM_RED, SHROOM_BROWN,
    BIRCH_TRUNK, BIRCH_LEAVES,
    WILLOW_TRUNK, WILLOW_LEAVES,
    JUNGLE_LEAVES, JUNGLE_TRUNK, JUNGLE_HANGING
};

// The six cardinal directions in 3D space
enum Direction : unsigned char
{
    XPOS, XNEG, YPOS, YNEG, ZPOS, ZNEG
};

// Lets us use any enum class as the key of a
// std::unordered_map
struct EnumHash {
    template <typename T>
    size_t operator()(T t) const {
        return static_cast<size_t>(t);
    }
};

// One Chunk is a 16 x 256 x 16 section of the world,
// containing all the Minecraft blocks in that area.
// We divide the world into Chunks in order to make
// recomputing its VBO data faster by not having to
// render all the world at once, while also not having
// to render the world block by block.

// TODO have Chunk inherit from Drawable
class Chunk : public Drawable {
private:
    // All of the blocks contained within this Chunk
    std::array<BlockType, 65536> m_blocks;
    // This Chunk's four neighbors to the north, south, east, and west
    // The third input to this map just lets us use a Direction as
    // a key for this map.
    // These allow us to properly determine
    std::unordered_map<Direction, Chunk*, EnumHash> m_neighbors;

    BlockType neighborBlockAt(int x, int y, int z) const;
    bool isTransparent(BlockType t) const;

public:
    Chunk(OpenGLContext* context, int x, int z);

    // The coordinates of the chunk's lower-left corner in world space
    int minX, minZ;

    void createVBOdata() override;
    void generateVBOdata(std::vector<float>& opaqueVerts,
            std::vector<GLuint>& opaqueIndices,
            std::vector<float>& transparentVerts,
            std::vector<GLuint>& transparentIndices);

    void sendVBOdata(std::vector<float>& opaqueVerts,
            std::vector<GLuint>& opaqueIndices,
            std::vector<float>& transparentVerts,
            std::vector<GLuint>& transparentIndices);
    void destroyVBOdata() override;

    BlockType getLocalBlockAt(unsigned int x, unsigned int y, unsigned int z) const;
    BlockType getLocalBlockAt(int x, int y, int z) const;
    void setLocalBlockAt(unsigned int x, unsigned int y, unsigned int z, BlockType t);
    void linkNeighbor(uPtr<Chunk>& neighbor, Direction dir);
    bool m_hasBlockData = false;   // BlockTypeWorker has filled m_blocks
    bool m_hasVBOData   = false;   // createVBOdata-on-GPU has happened
    bool m_vboInFlight = false;
};

struct ChunkVBOData {
    Chunk* mp_chunk;
    std::vector<float> m_vboDataOpaque;
    std::vector<GLuint> m_idxDataOpaque;
    std::vector<float> m_vboDataTransparent;
    std::vector<GLuint> m_idxDataTransparent;

    ChunkVBOData(Chunk* c) : mp_chunk(c) {}
};
