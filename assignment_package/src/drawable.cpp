#include "drawable.h"
#include <glm_includes.h>

Drawable::Drawable(OpenGLContext* context)
    : bufHandles(),
      bufGenerated(),
      indexCounts(),
      mp_context(context)
{
    // Initialize the index count to -1 to prevent
    // attempting to draw a Drawable that has not
    // been fully initialized.
    indexCounts[INDEX] = -1;
    indexCounts[INDEX_TRANSPARENT] = -1;
}

Drawable::~Drawable() {
    destroyVBOdata();
}

void Drawable::destroyVBOdata() {
    for(auto &kvp : bufHandles) {
        mp_context->glDeleteBuffers(1, &(kvp.second));
    }
    bufHandles.clear();
    bufGenerated.clear();
}

GLenum Drawable::drawMode() {
    // Since we want every three indices in bufIdx to be
    // read to draw our Drawable, we tell that the draw mode
    // of this Drawable is GL_TRIANGLES

    // If we wanted to draw a wireframe, we would return GL_LINES

    return GL_TRIANGLES;
}

int Drawable::elemCount(BufferType t) {
    return indexCounts[t];
}

void Drawable::generateBuffer(BufferType buf) {
    if(bufGenerated[buf]) {
        return;
    }
    bufGenerated[buf] = true;
    mp_context->glGenBuffers(1, &bufHandles[buf]);
}

bool Drawable::bindBuffer(BufferType buf) {
    if(bufGenerated[buf]) {
        // Should you have more than one kind of index buffer,
        // make sure to update this conditional to include them.
        (buf == INDEX || buf == INDEX_TRANSPARENT) ?
        mp_context->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, bufHandles[buf]) :
        mp_context->glBindBuffer(GL_ARRAY_BUFFER, bufHandles[buf]);
    }
    return bufGenerated[buf];
}

InstancedDrawable::InstancedDrawable(OpenGLContext *context)
    : Drawable(context), m_numInstances(0)
{}

InstancedDrawable::~InstancedDrawable(){}

int InstancedDrawable::instanceCount() const {
    return m_numInstances;
}

void InstancedDrawable::clearOffsetBuf() {
    if(bufGenerated[INSTANCED_OFFSET]) {
        mp_context->glDeleteBuffers(1, &bufHandles[INSTANCED_OFFSET]);
        bufGenerated[INSTANCED_OFFSET] = false;
    }
}
void InstancedDrawable::clearColorBuf() {
    if(bufGenerated[COLOR]) {
        mp_context->glDeleteBuffers(1, &bufHandles[COLOR]);
        bufGenerated[COLOR] = false;
    }
}

void Drawable::bufferInterleavedData(
    const std::vector<float>& verts,
    const std::vector<GLuint>& indices
) {
    bufferInterleavedData(INTERLEAVED, INDEX, verts, indices);
}

void Drawable::bufferInterleavedData(
    BufferType interleavedBuf,
    BufferType indexBuf,
    const std::vector<float>& verts,
    const std::vector<GLuint>& indices
) {
    // Vertex buffer
    generateBuffer(interleavedBuf);
    if (bindBuffer(interleavedBuf)) {
        mp_context->glBufferData(
            GL_ARRAY_BUFFER,
            verts.size() * sizeof(float),
            verts.data(),
            GL_STATIC_DRAW
        );
    }

    // Index buffer
    generateBuffer(indexBuf);
    if (bindBuffer(indexBuf)) {
        mp_context->glBufferData(
            GL_ELEMENT_ARRAY_BUFFER,
            indices.size() * sizeof(GLuint),
            indices.data(),
            GL_STATIC_DRAW
        );
    }

    indexCounts[indexBuf] = static_cast<int>(indices.size());
}
