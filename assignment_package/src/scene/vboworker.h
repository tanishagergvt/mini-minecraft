#pragma once
#include <QRunnable>
#include "chunk.h"

class Terrain;

class VBOWorker : public QRunnable {
private:
    Chunk* mp_chunk;
    Terrain* mp_terrain;
public:
    VBOWorker(Chunk* c, Terrain* t);
    void run() override;
};
