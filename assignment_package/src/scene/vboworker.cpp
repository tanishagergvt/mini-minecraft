#include "vboworker.h"
#include "terrain.h"

VBOWorker::VBOWorker(Chunk* c, Terrain* t)
    : mp_chunk(c), mp_terrain(t) {}

void VBOWorker::run() {
    ChunkVBOData data(mp_chunk);
    mp_chunk->generateVBOdata(data.m_vboDataOpaque,
                              data.m_idxDataOpaque,
                              data.m_vboDataTransparent,
                              data.m_idxDataTransparent);

    mp_terrain->m_chunksThatHaveVBOsLock.lock();
    mp_terrain->m_chunksThatHaveVBOs.push_back(std::move(data));
    mp_terrain->m_chunksThatHaveVBOsLock.unlock();
}
