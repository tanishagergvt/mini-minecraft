#include "blocktypeworker.h"
#include "terrain.h"

BlockTypeWorker::BlockTypeWorker(int zoneX, int zoneZ,
                                 std::vector<Chunk*> chunks,
                                 Terrain* terrain)
    : m_zoneX(zoneX), m_zoneZ(zoneZ),
      m_chunksToFill(std::move(chunks)), mp_terrain(terrain) {}

void BlockTypeWorker::run() {
    // Fill all 16 chunks' m_blocks using existing noise logic
    // calling a version that writes directly to the Chunk*
    // rather than going through Terrain::setGlobalBlockAt
    for (Chunk* c : m_chunksToFill) {
        mp_terrain->fillChunkBlockData(c);
        c->m_hasBlockData = true;
    }

    // hand chunks to the main thread for VBO dispatch
    mp_terrain->m_chunksThatHaveBlockDataLock.lock();
    for (Chunk* c : m_chunksToFill) {
        mp_terrain->m_chunksThatHaveBlockData.insert(c);
    }
    mp_terrain->m_chunksThatHaveBlockDataLock.unlock();
}
