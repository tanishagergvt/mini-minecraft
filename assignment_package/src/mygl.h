#ifndef MYGL_H
#define MYGL_H

#include "openglcontext.h"
#include "shaderprogram.h"
#include "scene/worldaxes.h"
#include "scene/camera.h"
#include "scene/terrain.h"
#include "scene/player.h"
#include "scene/quad.h"
#include "scene/weatherbillboards.h"
#include "framebuffer.h"

#include <QOpenGLVertexArrayObject>
#include <QOpenGLShaderProgram>
#include <QDateTime>
#include <QPoint>
#include <QImage>
#include <smartpointerhelp.h>
#include <vector>


class MyGL : public OpenGLContext
{
    Q_OBJECT
private:
    WorldAxes m_worldAxes; // A wireframe representation of the world axes. It is hard-coded to sit centered at (32, 128, 32).
    ShaderProgram m_progLambert;// A shader program that uses lambertian reflection
    ShaderProgram m_progFlat;// A shader program that uses "flat" reflection (no shadowing at all)
    ShaderProgram m_progInstanced;// A shader program that is designed to be compatible with instanced rendering
    ShaderProgram m_progSky;
    ShaderProgram m_progWeather;
    ShaderProgram m_progPostProcess; // Post-process shader for water/lava/cloud overlays

    GLuint vao; // A handle for our vertex array object. This will store the VBOs created in our geometry classes.
                // Don't worry too much about this. Just know it is necessary in order to render geometry.
    GLuint m_textureAtlas; // GPU handle for the terrain texture atlas

    Terrain m_terrain; // All of the Chunks that currently comprise the world.
    Player m_player; // The entity controlled by the user. Contains a camera to display what it sees as well.
    InputBundle m_inputs; // A collection of variables to be updated in keyPressEvent, mouseMoveEvent, mousePressEvent, etc.

    FrameBuffer m_frameBuffer; // Off-screen render target for the post-process pipeline
    Quad m_quad;               // Fullscreen quad for post-process pass
    WeatherBillboards m_weatherBillboards;

    QTimer m_timer; // Timer linked to tick(). Fires approximately 60 times per second.
    qint64 m_prevTime;
    float m_elapsedTimeSec;
    float m_rainIntensity;
    float m_snowIntensity;
    QPoint m_prevMousePos;
    bool m_hasPrevMousePos;

    void sendPlayerDataToGUI() const;
    void updateWeather(float dT);
    void renderWeather(const glm::mat4 &viewproj);

    GLuint m_shadowFBO;
    GLuint m_shadowDepthTex;
    static constexpr int SHADOW_MAP_RES = 4096;

    glm::mat4 m_lightSpaceMatrix; // light-space transform

    ShaderProgram m_progShadow; // depth-only pass shader


public:
    explicit MyGL(QWidget *parent = nullptr);
    ~MyGL();

    // Called once when MyGL is initialized.
    // Once this is called, all OpenGL function
    // invocations are valid (before this, they
    // will cause segfaults)
    void initializeGL() override;
    // Called whenever MyGL is resized.
    void resizeGL(int w, int h) override;
    // Called whenever MyGL::update() is called.
    // In the base code, update() is called from tick().
    void paintGL() override;

    // Called from paintGL().
    // Calls Terrain::draw().
    void renderTerrainWithShader(ShaderProgram *prog);

    glm::mat4 computeLightSpaceMatrix() const;

protected:
    // Automatically invoked when the user
    // presses a key on the keyboard
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    // Automatically invoked when the user
    // moves the mouse
    void mouseMoveEvent(QMouseEvent *e) override;
    // Automatically invoked when the user
    // presses a mouse button
    void mousePressEvent(QMouseEvent *e) override;

private slots:
    void tick(); // Slot that gets called ~60 times per second by m_timer firing.

signals:
    void sig_sendPlayerPos(QString) const;
    void sig_sendPlayerVel(QString) const;
    void sig_sendPlayerAcc(QString) const;
    void sig_sendPlayerLook(QString) const;
    void sig_sendPlayerChunk(QString) const;
    void sig_sendPlayerTerrainZone(QString) const;
};


#endif // MYGL_H
