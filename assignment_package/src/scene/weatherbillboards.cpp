#include "weatherbillboards.h"
#include <cmath>
#include <vector>

namespace {
float hash2(float x, float z) {
    float v = std::sin(x * 127.1f + z * 311.7f) * 43758.5453123f;
    return v - std::floor(v);
}

void pushVertex(std::vector<float> *verts,
                const glm::vec3 &p,
                const glm::vec4 &c,
                const glm::vec2 &uv,
                float anim) {
    verts->push_back(p.x);
    verts->push_back(p.y);
    verts->push_back(p.z);
    verts->push_back(1.f);
    verts->push_back(0.f);
    verts->push_back(0.f);
    verts->push_back(1.f);
    verts->push_back(0.f);
    verts->push_back(c.r);
    verts->push_back(c.g);
    verts->push_back(c.b);
    verts->push_back(c.a);
    verts->push_back(uv.x);
    verts->push_back(uv.y);
    verts->push_back(anim);
}
}

WeatherBillboards::WeatherBillboards(OpenGLContext *context)
    : Drawable(context)
{}

void WeatherBillboards::createVBOdata() {
    std::vector<float> verts;
    std::vector<GLuint> indices;
    bufferInterleavedData(verts, indices);
}

void WeatherBillboards::updateVBOdata(const glm::vec3 &cameraPos,
                                      const glm::vec3 &cameraForward,
                                      float time,
                                      float rainIntensity,
                                      float snowIntensity) {
    std::vector<float> verts;
    std::vector<GLuint> indices;
    glm::vec3 flatForward(cameraForward.x, 0.f, cameraForward.z);
    if(glm::length(flatForward) < 0.001f) {
        flatForward = glm::vec3(0.f, 0.f, -1.f);
    }
    flatForward = glm::normalize(flatForward);
    glm::vec3 right = glm::normalize(glm::cross(flatForward, glm::vec3(0.f, 1.f, 0.f)));
    glm::vec3 up(0.f, 1.f, 0.f);
    const int radius = 9;
    for(int x = -radius; x <= radius; ++x) {
        for(int z = -radius; z <= radius; ++z) {
            float hx = hash2(static_cast<float>(x + 97), static_cast<float>(z - 13));
            float hz = hash2(static_cast<float>(x - 41), static_cast<float>(z + 59));
            float hphase = hash2(static_cast<float>(x + 7), static_cast<float>(z + 3));
            glm::vec3 base = cameraPos + right * ((static_cast<float>(x) + hx - 0.5f) * 4.0f)
                            + flatForward * ((static_cast<float>(z) + hz - 0.5f) * 4.0f);
            if(rainIntensity > 0.02f) {
                float fall = std::fmod(time * 28.f + hphase * 24.f, 24.f);
                glm::vec3 center(base.x + 8.f * rainIntensity, cameraPos.y + 13.f - fall, base.z - 4.f * rainIntensity);
                float w = 0.035f;
                float h = 1.45f;
                glm::vec4 col(0.55f, 0.68f, 0.84f, 0.22f + 0.34f * rainIntensity);
                GLuint start = static_cast<GLuint>(verts.size() / 15);
                pushVertex(&verts, center - right * w + up * h, col, glm::vec2(0.f, 1.f), 1.f);
                pushVertex(&verts, center + right * w + up * h, col, glm::vec2(1.f, 1.f), 1.f);
                pushVertex(&verts, center + right * w - up * h, col, glm::vec2(1.f, 0.f), 1.f);
                pushVertex(&verts, center - right * w - up * h, col, glm::vec2(0.f, 0.f), 1.f);
                indices.push_back(start);
                indices.push_back(start + 1);
                indices.push_back(start + 2);
                indices.push_back(start);
                indices.push_back(start + 2);
                indices.push_back(start + 3);
            }
            if(snowIntensity > 0.02f && ((x + z) & 1) == 0) {
                float fall = std::fmod(time * 5.4f + hphase * 20.f, 20.f);
                float sway = std::sin(time * 1.7f + hphase * 6.28318f) * 0.75f;
                glm::vec3 center(base.x + sway, cameraPos.y + 11.f - fall, base.z + sway * 0.4f);
                float s = 0.18f + 0.14f * hphase;
                glm::vec4 col(0.93f, 0.97f, 1.f, 0.32f + 0.38f * snowIntensity);
                GLuint start = static_cast<GLuint>(verts.size() / 15);
                pushVertex(&verts, center - right * s + up * s, col, glm::vec2(0.f, 1.f), 2.f);
                pushVertex(&verts, center + right * s + up * s, col, glm::vec2(1.f, 1.f), 2.f);
                pushVertex(&verts, center + right * s - up * s, col, glm::vec2(1.f, 0.f), 2.f);
                pushVertex(&verts, center - right * s - up * s, col, glm::vec2(0.f, 0.f), 2.f);
                indices.push_back(start);
                indices.push_back(start + 1);
                indices.push_back(start + 2);
                indices.push_back(start);
                indices.push_back(start + 2);
                indices.push_back(start + 3);
            }
        }
    }
    bufferInterleavedData(verts, indices);
}
