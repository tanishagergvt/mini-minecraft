#include "quad.h"

Quad::Quad(OpenGLContext* context) : Drawable(context) {}

void Quad::createVBOdata() {
    // Fullscreen quad in NDC: [-1,1] x [-1,1]
    // Interleaved format must match the 15-float stride used by drawInterleaved:
    // pos(4) + nor(4) + col(4) + uv(2) + anim(1)
    std::vector<float> verts = {
        // pos                nor              col (unused)       uv      anim
        -1.f, -1.f, 0.f, 1.f,  0,0,1,0,  0,0,0,1,  0,0,  0,
         1.f, -1.f, 0.f, 1.f,  0,0,1,0,  1,0,0,1,  1,0,  0,
         1.f,  1.f, 0.f, 1.f,  0,0,1,0,  1,1,0,1,  1,1,  0,
        -1.f,  1.f, 0.f, 1.f,  0,0,1,0,  0,1,0,1,  0,1,  0
    };

    std::vector<GLuint> indices = {0, 1, 2, 0, 2, 3};

    bufferInterleavedData(verts, indices);
}
