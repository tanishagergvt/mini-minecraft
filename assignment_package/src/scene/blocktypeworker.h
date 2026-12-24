#pragma once
#include <QRunnable>
#include <vector>
#include "chunk.h"

class Terrain;

class BlockTypeWorker : public QRunnable {
private:
    int m_zoneX, m_zoneZ;
    std::vector<Chunk*> m_chunksToFill; // the 16 chunks in this zone
    Terrain* mp_terrain;

public:
    BlockTypeWorker(int zoneX, int zoneZ,
                    std::vector<Chunk*> chunks,
                    Terrain* terrain);
    void run() override;
};
