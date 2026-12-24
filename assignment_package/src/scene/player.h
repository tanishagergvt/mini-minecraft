#pragma once
#include "entity.h"
#include "camera.h"
#include "terrain.h"

class Player : public Entity {
private:
    glm::vec3 m_velocity, m_acceleration;
    Camera m_camera;
    Terrain &mcr_terrain;
    bool m_flightMode;
    bool m_fHeld;
    bool m_jumpPressed;
    bool m_spaceHeld;
    float m_yaw;
    float m_pitch;

    void processInputs(InputBundle &inputs);
    void computePhysics(float dT);
    bool gridMarch(const glm::vec3 &origin, const glm::vec3 &dir, float maxLen, glm::ivec3 *outBlock, glm::ivec3 *outPrev) const;
    void updateCameraAxes();
    float computeAxisMovement(float amount, int axis) const;
    bool onGround() const;

public:
    // Readonly public reference to our camera
    // for easy access from MyGL
    const Camera& mcr_camera;

    Player(glm::vec3 pos, Terrain &terrain);
    virtual ~Player() override;

    void setCameraWidthHeight(unsigned int w, unsigned int h);

    void tick(float dT, InputBundle &input) override;
    void removeBlock();
    void placeBlock(BlockType t);

    // Player overrides all of Entity's movement
    // functions so that it transforms its camera
    // by the same amount as it transforms itself.
    void moveAlongVector(glm::vec3 dir) override;

    // For sending the Player's data to the GUI
    // for display
    QString posAsQString() const;
    QString velAsQString() const;
    QString accAsQString() const;
    QString lookAsQString() const;
};
