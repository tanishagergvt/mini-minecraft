#include "player.h"
#include <QString>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
bool isSolid(BlockType t) {
    return t != EMPTY && t != WATER && t != LAVA
           && t != ALGAE
           && t != TINY_MUSHROOM_RED
           && t != TINY_MUSHROOM_BROWN;
}

BlockType getBlockOrEmpty(const Terrain &terrain, int x, int y, int z) {
    try {
        return terrain.getGlobalBlockAt(x, y, z);
    } catch(const std::out_of_range &) {
        return EMPTY;
    }
}

glm::vec3 safeNormalize(const glm::vec3 &v) {
    float len = glm::length(v);
    if(len < 1e-6f) {
        return glm::vec3(0.f);
    }
    return v / len;
}

glm::vec3 playerMin(const glm::vec3 &pos) {
    return pos + glm::vec3(-0.5f, 0.f, -0.5f);
}

glm::vec3 playerMax(const glm::vec3 &pos) {
    return pos + glm::vec3(0.5f, 2.f, 0.5f);
}

bool cubeIntersectsPlayer(const glm::ivec3 &block, const glm::vec3 &playerPos) {
    glm::vec3 minA = playerMin(playerPos);
    glm::vec3 maxA = playerMax(playerPos);
    glm::vec3 minB(block);
    glm::vec3 maxB = minB + glm::vec3(1.f);

    return minA.x < maxB.x && maxA.x > minB.x &&
           minA.y < maxB.y && maxA.y > minB.y &&
           minA.z < maxB.z && maxA.z > minB.z;
}

std::array<glm::vec3, 8> playerCorners(const glm::vec3 &pos) {
    glm::vec3 minCorner = playerMin(pos);
    glm::vec3 maxCorner = playerMax(pos);
    return {glm::vec3(minCorner.x, minCorner.y, minCorner.z),
            glm::vec3(maxCorner.x, minCorner.y, minCorner.z),
            glm::vec3(minCorner.x, minCorner.y, maxCorner.z),
            glm::vec3(maxCorner.x, minCorner.y, maxCorner.z),
            glm::vec3(minCorner.x, maxCorner.y, minCorner.z),
            glm::vec3(maxCorner.x, maxCorner.y, minCorner.z),
            glm::vec3(minCorner.x, maxCorner.y, maxCorner.z),
            glm::vec3(maxCorner.x, maxCorner.y, maxCorner.z)};
}
}

Player::Player(glm::vec3 pos, Terrain &terrain)
    : Entity(pos), m_velocity(0,0,0), m_acceleration(0,0,0),
      m_camera(pos + glm::vec3(0, 1.5f, 0)), mcr_terrain(terrain),
      m_flightMode(true), m_fHeld(false), m_jumpPressed(false), m_spaceHeld(false),
      m_yaw(-90.f), m_pitch(0.f),
      mcr_camera(m_camera)
{
    updateCameraAxes();
}

Player::~Player()
{}

void Player::tick(float dT, InputBundle &input) {
    processInputs(input);
    computePhysics(dT);
}

void Player::processInputs(InputBundle &inputs) {
    if(inputs.fPressed && !m_fHeld) {
        m_flightMode = !m_flightMode;
        if(m_flightMode) {
            m_velocity.y = 0.f;
        }
    }
    m_fHeld = inputs.fPressed;

    const float mouseSensitivity = 0.50f; // sensitivity = .50 for testing purposes: change back to .25 (or greater)
    m_yaw -= inputs.mouseX * mouseSensitivity;
    m_pitch = glm::clamp(m_pitch - inputs.mouseY * mouseSensitivity, -89.f, 89.f);
    updateCameraAxes();

    inputs.mouseX = 0.f;
    inputs.mouseY = 0.f;

    glm::vec3 accel(0.f);
    float accelMag = m_flightMode ? 80.f : 55.f;

    if(m_flightMode) {
        if(inputs.wPressed) {
            accel += safeNormalize(m_forward);
        }
        if(inputs.sPressed) {
            accel -= safeNormalize(m_forward);
        }
        if(inputs.dPressed) {
            accel += safeNormalize(m_right);
        }
        if(inputs.aPressed) {
            accel -= safeNormalize(m_right);
        }
        if(inputs.ePressed) {
            accel += glm::vec3(0.f, 1.f, 0.f);
        }
        if(inputs.qPressed) {
            accel -= glm::vec3(0.f, 1.f, 0.f);
        }
    } else {
        glm::vec3 flatForward = safeNormalize(glm::vec3(m_forward.x, 0.f, m_forward.z));
        glm::vec3 flatRight = safeNormalize(glm::vec3(m_right.x, 0.f, m_right.z));

        if(inputs.wPressed) {
            accel += flatForward;
        }
        if(inputs.sPressed) {
            accel -= flatForward;
        }
        if(inputs.dPressed) {
            accel += flatRight;
        }
        if(inputs.aPressed) {
            accel -= flatRight;
        }
    }

    if(glm::length(accel) > 0.f) {
        accel = glm::normalize(accel) * accelMag;
    }
    m_acceleration = accel;
    m_jumpPressed = inputs.spacePressed;
}

void Player::updateCameraAxes() {
    float yawRad = glm::radians(m_yaw);
    float pitchRad = glm::radians(m_pitch);

    glm::vec3 forward(
        std::cos(yawRad) * std::cos(pitchRad),
        std::sin(pitchRad),
        std::sin(yawRad) * std::cos(pitchRad)
    );

    glm::vec3 newForward = safeNormalize(forward);
    glm::vec3 newRight = safeNormalize(glm::cross(newForward, glm::vec3(0.f, 1.f, 0.f)));
    glm::vec3 newUp = safeNormalize(glm::cross(newRight, newForward));

    setAxes(newForward, newRight, newUp);
    m_camera.setAxes(newForward, newRight, newUp);
    m_camera.moveAlongVector(m_position + glm::vec3(0.f, 1.5f, 0.f) - m_camera.mcr_position);
}

void Player::computePhysics(float dT) {
    // Determine if the player's body is in a fluid
    glm::vec3 feetPos = m_position;
    BlockType feetBlock = getBlockOrEmpty(mcr_terrain,
                                         static_cast<int>(std::floor(feetPos.x)),
                                         static_cast<int>(std::floor(feetPos.y)),
                                         static_cast<int>(std::floor(feetPos.z)));
    bool inFluid = (feetBlock == WATER || feetBlock == LAVA);
    float fluidFactor = inFluid ? (2.f / 3.f) : 1.f;

    float damping = std::pow(m_flightMode ? 0.88f : 0.78f, dT * 60.f);
    m_velocity *= damping;
    m_velocity += m_acceleration * dT;

    if(!m_flightMode) {
        if (inFluid) {
            // In fluid: swim upward on space, reduced gravity
            if (m_jumpPressed) {
                m_velocity.y = 3.f;
            }
            m_velocity.y += -25.f * fluidFactor * dT;
            m_velocity.x *= fluidFactor;
            m_velocity.z *= fluidFactor;
        } else {
            if(onGround() && m_jumpPressed && !m_spaceHeld) {
                m_velocity.y = 9.5f;
            }
            m_velocity.y += -25.f * dT;
        }
    }
    m_spaceHeld = m_jumpPressed;

    glm::vec3 move = m_velocity * dT;

    if(m_flightMode) {
        moveAlongVector(move);
        return;
    }

    for(int axis = 0; axis < 3; ++axis) {
        float allowed = computeAxisMovement(move[axis], axis);
        if(allowed != move[axis]) {
            m_velocity[axis] = 0.f;
        }
        moveAlongVector(glm::vec3(axis == 0 ? allowed : 0.f,
                                  axis == 1 ? allowed : 0.f,
                                  axis == 2 ? allowed : 0.f));
    }
}

float Player::computeAxisMovement(float amount, int axis) const {
    if(amount == 0.f) {
        return 0.f;
    }

    float direction = amount > 0.f ? 1.f : -1.f;
    glm::vec3 marchDir(0.f);
    marchDir[axis] = direction;
    float allowed = amount;
    float eps = 0.001f;
    std::array<glm::vec3, 8> corners = playerCorners(m_position);

    for(const glm::vec3 &corner : corners) {
        glm::ivec3 hitBlock;
        glm::ivec3 prevBlock;
        if(gridMarch(corner, marchDir, std::abs(amount), &hitBlock, &prevBlock)) {
            float candidate = amount;
            if(axis == 0) {
                candidate = direction > 0.f ? hitBlock.x - corner.x - eps
                                            : hitBlock.x + 1.f - corner.x + eps;
            } else if(axis == 1) {
                candidate = direction > 0.f ? hitBlock.y - corner.y - eps
                                            : hitBlock.y + 1.f - corner.y + eps;
            } else if(axis == 2) {
                candidate = direction > 0.f ? hitBlock.z - corner.z - eps
                                            : hitBlock.z + 1.f - corner.z + eps;
            }

            if(direction > 0.f) {
                allowed = std::min(allowed, candidate);
            } else {
                allowed = std::max(allowed, candidate);
            }
        }
    }

    if(direction > 0.f) {
        return std::max(0.f, allowed);
    }
    return std::min(0.f, allowed);
}

bool Player::onGround() const {
    glm::vec3 down(0.f, -1.f, 0.f);
    for(const glm::vec3 &corner : playerCorners(m_position)) {
        if(corner.y != m_position.y) {
            continue;
        }
        glm::ivec3 hitBlock;
        glm::ivec3 prevBlock;
        if(gridMarch(corner, down, 0.05f, &hitBlock, &prevBlock)) {
            return true;
        }
    }
    return false;
}

bool Player::gridMarch(const glm::vec3 &origin, const glm::vec3 &dir, float maxLen, glm::ivec3 *outBlock, glm::ivec3 *outPrev) const {
    glm::vec3 rayDir = safeNormalize(dir);
    if(glm::length(rayDir) == 0.f) {
        return false;
    }

    glm::ivec3 currCell(glm::floor(origin));
    glm::ivec3 prevCell = currCell;
    glm::ivec3 step(
        rayDir.x >= 0.f ? 1 : -1,
        rayDir.y >= 0.f ? 1 : -1,
        rayDir.z >= 0.f ? 1 : -1
    );

    glm::vec3 nextBoundary(
        currCell.x + (rayDir.x >= 0.f ? 1.f : 0.f),
        currCell.y + (rayDir.y >= 0.f ? 1.f : 0.f),
        currCell.z + (rayDir.z >= 0.f ? 1.f : 0.f)
    );

    glm::vec3 tMax;
    glm::vec3 tDelta;

    for(int i = 0; i < 3; ++i) {
        if(std::abs(rayDir[i]) < 1e-6f) {
            tMax[i] = std::numeric_limits<float>::infinity();
            tDelta[i] = std::numeric_limits<float>::infinity();
        } else {
            tMax[i] = (nextBoundary[i] - origin[i]) / rayDir[i];
            tDelta[i] = std::abs(1.f / rayDir[i]);
        }
    }

    float dist = 0.f;
    while(dist <= maxLen) {
        if(isSolid(getBlockOrEmpty(mcr_terrain, currCell.x, currCell.y, currCell.z))) {
            if(outBlock != nullptr) {
                *outBlock = currCell;
            }
            if(outPrev != nullptr) {
                *outPrev = prevCell;
            }
            return true;
        }

        prevCell = currCell;
        if(tMax.x < tMax.y && tMax.x < tMax.z) {
            currCell.x += step.x;
            dist = tMax.x;
            tMax.x += tDelta.x;
        } else if(tMax.y < tMax.z) {
            currCell.y += step.y;
            dist = tMax.y;
            tMax.y += tDelta.y;
        } else {
            currCell.z += step.z;
            dist = tMax.z;
            tMax.z += tDelta.z;
        }
    }

    return false;
}

void Player::removeBlock() {
    glm::ivec3 hitBlock;
    glm::ivec3 prevBlock;
    if(gridMarch(m_camera.mcr_position, m_forward, 3.f, &hitBlock, &prevBlock)) {
        try {
            BlockType t = mcr_terrain.getGlobalBlockAt(hitBlock.x, hitBlock.y, hitBlock.z);
            if (t == BEDROCK) return;
            mcr_terrain.setGlobalBlockAt(hitBlock.x, hitBlock.y, hitBlock.z, EMPTY);
        } catch(const std::out_of_range &) {
        }
    }
}

void Player::placeBlock(BlockType t) {
    glm::ivec3 hitBlock;
    glm::ivec3 prevBlock;
    if(gridMarch(m_camera.mcr_position, m_forward, 3.f, &hitBlock, &prevBlock)) {
        if(cubeIntersectsPlayer(prevBlock, m_position)) {
            return;
        }
        if(getBlockOrEmpty(mcr_terrain, prevBlock.x, prevBlock.y, prevBlock.z) != EMPTY) {
            return;
        }
        try {
            mcr_terrain.setGlobalBlockAt(prevBlock.x, prevBlock.y, prevBlock.z, t);
        } catch(const std::out_of_range &) {
        }
    }
}

void Player::setCameraWidthHeight(unsigned int w, unsigned int h) {
    m_camera.setWidthHeight(w, h);
}

void Player::moveAlongVector(glm::vec3 dir) {
    Entity::moveAlongVector(dir);
    m_camera.moveAlongVector(dir);
}

QString Player::posAsQString() const {
    std::string str("( " + std::to_string(m_position.x) + ", " + std::to_string(m_position.y) + ", " + std::to_string(m_position.z) + ")");
    return QString::fromStdString(str);
}
QString Player::velAsQString() const {
    std::string str("( " + std::to_string(m_velocity.x) + ", " + std::to_string(m_velocity.y) + ", " + std::to_string(m_velocity.z) + ")");
    return QString::fromStdString(str);
}
QString Player::accAsQString() const {
    std::string str("( " + std::to_string(m_acceleration.x) + ", " + std::to_string(m_acceleration.y) + ", " + std::to_string(m_acceleration.z) + ")");
    return QString::fromStdString(str);
}
QString Player::lookAsQString() const {
    std::string str("( " + std::to_string(m_forward.x) + ", " + std::to_string(m_forward.y) + ", " + std::to_string(m_forward.z) + ")");
    return QString::fromStdString(str);
}
