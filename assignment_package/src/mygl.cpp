#include "mygl.h"
#include <glm_includes.h>

#include <iostream>
#include <cmath>
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <stdexcept>

namespace {
struct DayCycleState {
    glm::vec3 sunDir;
    glm::vec3 sunColor;
    glm::vec3 ambientColor;
    glm::vec3 skyZenith;
    glm::vec3 skyHorizon;
};

struct WeatherState {
    float rain;
    float snow;
};

float smoother(float t) {
    t = glm::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

float wave01(float v) {
    return std::sin(v) * 0.5f + 0.5f;
}

WeatherState weatherAt(const glm::vec2 &pos, float time) {
    glm::vec2 rainP = pos + glm::vec2(time * 7.0f, -time * 4.0f);
    glm::vec2 snowP = pos + glm::vec2(-time * 3.0f, time * 5.0f);
    float rainField = wave01(rainP.x * 0.028f + rainP.y * 0.018f)
                    * 0.55f + wave01(rainP.x * -0.016f + rainP.y * 0.034f + 1.7f) * 0.45f;
    float snowField = wave01(snowP.x * -0.022f + snowP.y * 0.026f + 3.4f)
                    * 0.60f + wave01(snowP.x * 0.031f + snowP.y * 0.011f + 5.1f) * 0.40f;
    float rain = smoother((rainField - 0.50f) / 0.28f);
    float snow = smoother((snowField - 0.56f) / 0.26f);
    glm::vec2 startRainCenter(8.f + time * 4.8f, -88.f - time * 2.7f);
    glm::vec2 startSnowCenter(-90.f - time * 2.4f, -40.f + time * 3.1f);
    rain = glm::max(rain, 1.f - smoother(glm::length(pos - startRainCenter) / 95.f));
    snow = glm::max(snow, 1.f - smoother(glm::length(pos - startSnowCenter) / 80.f));
    float coldBand = smoother((pos.y - 48.f) / 80.f);
    snow *= 0.35f + 0.65f * coldBand;
    rain *= 1.f - snow * 0.65f;
    return {glm::clamp(rain, 0.f, 1.f), glm::clamp(snow, 0.f, 1.f)};
}

glm::vec3 mixVec(const glm::vec3 &a, const glm::vec3 &b, float t) {
    return a * (1.f - t) + b * t;
}

DayCycleState getDayCycleState(float elapsedTimeSec) {
    constexpr float dayLengthSec = 120.f;
    float phase = std::fmod(elapsedTimeSec, dayLengthSec) / dayLengthSec;

    struct Key {
        float t;
        glm::vec3 zenith;
        glm::vec3 horizon;
        glm::vec3 sun;
        glm::vec3 ambient;
    };

    const Key keys[] = {
        {0.00f, glm::vec3(0.30f, 0.18f, 0.36f), glm::vec3(1.00f, 0.43f, 0.20f), glm::vec3(1.00f, 0.50f, 0.25f), glm::vec3(0.34f, 0.24f, 0.26f)},
        {0.15f, glm::vec3(0.28f, 0.50f, 0.86f), glm::vec3(1.00f, 0.70f, 0.34f), glm::vec3(1.00f, 0.76f, 0.45f), glm::vec3(0.46f, 0.42f, 0.36f)},
        {0.30f, glm::vec3(0.23f, 0.58f, 1.00f), glm::vec3(0.62f, 0.84f, 1.00f), glm::vec3(1.00f, 0.96f, 0.82f), glm::vec3(0.56f, 0.56f, 0.52f)},
        {0.48f, glm::vec3(0.38f, 0.62f, 0.92f), glm::vec3(1.00f, 0.52f, 0.25f), glm::vec3(1.00f, 0.50f, 0.24f), glm::vec3(0.42f, 0.34f, 0.30f)},
        {0.58f, glm::vec3(0.09f, 0.10f, 0.23f), glm::vec3(0.43f, 0.24f, 0.28f), glm::vec3(0.42f, 0.32f, 0.55f), glm::vec3(0.16f, 0.15f, 0.22f)},
        {0.78f, glm::vec3(0.01f, 0.02f, 0.08f), glm::vec3(0.03f, 0.04f, 0.12f), glm::vec3(0.16f, 0.20f, 0.34f), glm::vec3(0.06f, 0.07f, 0.12f)},
        {1.00f, glm::vec3(0.30f, 0.18f, 0.36f), glm::vec3(1.00f, 0.43f, 0.20f), glm::vec3(1.00f, 0.50f, 0.25f), glm::vec3(0.34f, 0.24f, 0.26f)}
    };

    const Key *a = &keys[0];
    const Key *b = &keys[1];
    for (int i = 0; i < 6; ++i) {
        if (phase >= keys[i].t && phase <= keys[i + 1].t) {
            a = &keys[i];
            b = &keys[i + 1];
            break;
        }
    }

    float local = smoother((phase - a->t) / (b->t - a->t));
    float angle = phase * 6.28318530718f;

    DayCycleState state;
    state.sunDir = glm::normalize(glm::vec3(std::cos(angle), std::sin(angle), -0.22f));
    state.sunColor = mixVec(a->sun, b->sun, local);
    state.ambientColor = mixVec(a->ambient, b->ambient, local);
    state.skyZenith = mixVec(a->zenith, b->zenith, local);
    state.skyHorizon = mixVec(a->horizon, b->horizon, local);
    return state;
}
}


MyGL::MyGL(QWidget *parent)
    : OpenGLContext(parent),
      m_worldAxes(this),
      m_progLambert(this), m_progFlat(this), m_progInstanced(this),
      m_progSky(this),
      m_progWeather(this),
      m_progPostProcess(this),
      m_textureAtlas(0),
      m_terrain(this), m_player(glm::vec3(8.f, 170.f, -88.f), m_terrain),
      m_frameBuffer(this, this->width(), this->height(), this->devicePixelRatio()),
      m_quad(this),
      m_weatherBillboards(this),
      m_prevTime(QDateTime::currentMSecsSinceEpoch()),
      m_elapsedTimeSec(0.f),
      m_rainIntensity(0.f),
      m_snowIntensity(0.f),
      m_prevMousePos(),
      m_hasPrevMousePos(false),
      m_shadowFBO(0),
      m_shadowDepthTex(0),
      m_lightSpaceMatrix(1.f),
      m_progShadow(this)
{
    // Connect the timer to a function so that when the timer ticks the function is executed
    connect(&m_timer, SIGNAL(timeout()), this, SLOT(tick()));
    // Tell the timer to redraw 60 times per second
    m_timer.start(16);
    setFocusPolicy(Qt::StrongFocus);

    setMouseTracking(true); // MyGL will track the mouse's movements even if a mouse button is not pressed
}

MyGL::~MyGL() {
    makeCurrent();
    glDeleteVertexArrays(1, &vao);
    if (m_textureAtlas != 0) {
        glDeleteTextures(1, &m_textureAtlas);
    }
}


void MyGL::initializeGL()
{
    // Create an OpenGL context using Qt's QOpenGLFunctions_3_2_Core class
    // If you were programming in a non-Qt context you might use GLEW (GL Extension Wrangler)instead
    initializeOpenGLFunctions();
    // Print out some information about the current OpenGL context
    debugContextVersion();

    // Set a few settings/modes in OpenGL rendering
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    // Set the color with which the screen is filled at the start of each render call.
    glClearColor(0.37f, 0.74f, 1.0f, 1);

    printGLErrorLog();

    // Create a Vertex Attribute Object
    glGenVertexArrays(1, &vao);

    //Create the instance of the world axes
    m_worldAxes.createVBOdata();

    // Create and set up the diffuse shader
    m_progLambert.create(":/glsl/lambert.vert.glsl", ":/glsl/lambert.frag.glsl");
    m_progFlat.create(":/glsl/flat.vert.glsl", ":/glsl/flat.frag.glsl");
    m_progInstanced.create(":/glsl/instanced.vert.glsl", ":/glsl/lambert.frag.glsl");
    m_progSky.create(":/glsl/passthrough.vert.glsl", ":/glsl/sky.frag.glsl");
    m_progWeather.create(":/glsl/weather.vert.glsl", ":/glsl/weather.frag.glsl");
    m_progPostProcess.create(":/glsl/passthrough.vert.glsl", ":/glsl/postprocess.frag.glsl");

    // fbo = off screen render target, we render into this instead of the screen
    glGenFramebuffers(1, &m_shadowFBO);

    // depth texture, each pixel stores how far the closest surface was from the light
    glGenTextures(1, &m_shadowDepthTex);
    glBindTexture(GL_TEXTURE_2D, m_shadowDepthTex);
    glTexImage2D(
            GL_TEXTURE_2D,
            0,                    // mip level 0, dont need mipmaps here
            GL_DEPTH_COMPONENT,   // only depth no color
            SHADOW_MAP_RES,       // width
            SHADOW_MAP_RES,       // height
            0,                    // border, has to be 0 just legacy opengl stuff
            GL_DEPTH_COMPONENT,
            GL_FLOAT,             // 32 bit float per texel
            nullptr               // no cpu data, gpu just allocates empty texture
            );

    // nearest neighbor, do NOT interpolate depth values itll mess everything up
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // clamp to border so uvs outside 0-1 return depth=1 (fully lit)
    // without this stuff outside the light frustum would look shadowed or garbage
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float borderColor[] = {1.f, 1.f, 1.f, 1.f}; // depth=1 means nothing blocked the light
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);

    // attach the depth texture to the fbo
    glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
            GL_TEXTURE_2D, m_shadowDepthTex, 0);

    // only writing depth, no color at all, tell opengl so it doesnt freak out
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    glBindFramebuffer(GL_FRAMEBUFFER, 0); // unbind go back to normal

    // Shadow shader
    m_progShadow.create(":/glsl/shadow.vert.glsl", ":/glsl/shadow.frag.glsl");


    // Load the texture atlas into GPU memory.
    QImage atlas(":/textures/minecraft_textures_all.png");
    if (atlas.isNull()) {
        qWarning("Failed to load texture atlas :/textures/minecraft_textures_all.png");
    } else {
        atlas = atlas.convertToFormat(QImage::Format_RGBA8888);
        glGenTextures(1, &m_textureAtlas);
        glBindTexture(GL_TEXTURE_2D, m_textureAtlas);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, atlas.width(), atlas.height(),
                     0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.bits());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }


    // We have to have a VAO bound in OpenGL 3.2 Core. But if we're not
    // using multiple VAOs, we can just bind one once.
    glBindVertexArray(vao);

    // Set up the post-process pipeline
    m_frameBuffer.create();
    m_quad.createVBOdata();
    m_weatherBillboards.createVBOdata();

    setFocus();
}


void MyGL::resizeGL(int w, int h) {
    //This code sets the concatenated view and perspective projection matrices used for
    //our scene's camera view.
    m_player.setCameraWidthHeight(static_cast<unsigned int>(w), static_cast<unsigned int>(h));


    // Recreate framebuffer at the new resolution
    m_frameBuffer.destroy();
    m_frameBuffer.resize(w, h, this->devicePixelRatio());
    m_frameBuffer.create();

    printGLErrorLog();
}


// MyGL's constructor links tick() to a timer that fires 60 times per second.
// We're treating MyGL as our game engine class, so we're going to perform
// all per-frame actions here, such as performing physics updates on all
// entities in the scene.
void MyGL::tick() {
    qint64 currTime = QDateTime::currentMSecsSinceEpoch();
    float dT = static_cast<float>(currTime - m_prevTime) / 1000.f;
    m_prevTime = currTime;
    dT = glm::clamp(dT, 0.f, 0.1f);
    m_elapsedTimeSec += dT;

    m_terrain.multithreadedWork(m_player.mcr_position);
    updateWeather(dT);
    m_player.tick(dT, m_inputs);

    update(); // Calls paintGL() as part of a larger QOpenGLWidget pipeline
    sendPlayerDataToGUI(); // Updates the info in the secondary window displaying player data
}

void MyGL::sendPlayerDataToGUI() const {
    emit sig_sendPlayerPos(m_player.posAsQString());
    emit sig_sendPlayerVel(m_player.velAsQString());
    emit sig_sendPlayerAcc(m_player.accAsQString());
    emit sig_sendPlayerLook(m_player.lookAsQString());
    glm::vec2 pPos(m_player.mcr_position.x, m_player.mcr_position.z);
    glm::ivec2 chunk(16 * glm::ivec2(glm::floor(pPos / 16.f)));
    glm::ivec2 zone(64 * glm::ivec2(glm::floor(pPos / 64.f)));
    emit sig_sendPlayerChunk(QString::fromStdString("( " + std::to_string(chunk.x) + ", " + std::to_string(chunk.y) + " )"));
    emit sig_sendPlayerTerrainZone(QString::fromStdString("( " + std::to_string(zone.x) + ", " + std::to_string(zone.y) + " )"));
}

// This function is called whenever update() is called.
// MyGL's constructor links update() to a timer that fires 60 times per second,
// so paintGL() called at a rate of 60 frames per second.
void MyGL::paintGL() {

    glm::vec2 pPos(m_player.mcr_position.x, m_player.mcr_position.z);
    glm::ivec2 zone(64 * glm::ivec2(glm::floor(pPos / 64.f)));

    // consistent bounds
    int x0 = zone.x - 128, x1 = zone.x + 576;
    int z0 = zone.y - 128, z1 = zone.y + 576;

    // --- Pass 1: Shadow map ---
    m_lightSpaceMatrix = computeLightSpaceMatrix();

    // render into the shadow fbo not the screen
    glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFBO);

    // use shadow map resolution not screen res
    // bigger = sharper shadows but slower
    glViewport(0, 0, SHADOW_MAP_RES, SHADOW_MAP_RES);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);         // make sure depth writing is on
    glClear(GL_DEPTH_BUFFER_BIT); // reset depth to 1.0 everywhere

    m_progShadow.setUnifMat4("u_LightSpaceMatrix", m_lightSpaceMatrix);
    m_progShadow.setUnifMat4("u_Model", glm::mat4(1.f));

    // dont cull anything during shadow pass
    // voxel quads are single sided so culling front faces kills everything
    glDisable(GL_CULL_FACE);

    // draw terrain, gpu writes depth values into m_shadowDepthTex
    // after this the texture has a depth image of the world from the suns pov
    m_terrain.drawOpaque(x0, x1, z0, z1, &m_progShadow);

    // --- Pass 2: render the 3D scene into the framebuffer ---
    m_frameBuffer.bindFrameBuffer();
    glViewport(0, 0, this->width() * this->devicePixelRatio(),
                     this->height() * this->devicePixelRatio());
    glClearColor(0.37f, 0.74f, 1.0f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::mat4 viewproj = m_player.mcr_camera.getViewProj();
    DayCycleState dayCycle = getDayCycleState(m_elapsedTimeSec);

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    m_progSky.setUnifMat4("u_ViewProjInv", glm::inverse(viewproj));
    m_progSky.setUnifVec3("u_CameraPos", m_player.mcr_camera.mcr_position);
    m_progSky.setUnifVec3("u_SunDir", dayCycle.sunDir);
    m_progSky.setUnifVec3("u_SunColor", dayCycle.sunColor);
    m_progSky.setUnifVec3("u_SkyZenith", dayCycle.skyZenith);
    m_progSky.setUnifVec3("u_SkyHorizon", dayCycle.skyHorizon);
    m_progSky.setUnifFloat("u_RainIntensity", m_rainIntensity);
    m_progSky.setUnifFloat("u_SnowIntensity", m_snowIntensity);
    m_progSky.drawInterleaved(m_quad);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);

    m_progLambert.setUnifMat4("u_ViewProj", viewproj);
    m_progLambert.setUnifMat4("u_LightSpaceMatrix", m_lightSpaceMatrix);
    m_progLambert.setUnifMat4("u_Model", glm::mat4(1.f));
    m_progLambert.setUnifMat4("u_ModelInvTr", glm::mat4(1.f));


    // texture unit 0 = block texture atlas as usual
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_textureAtlas);
    m_progLambert.setUnifInt("u_Texture", 0);
    m_progLambert.setUnifFloat("u_Time", m_elapsedTimeSec);

    // texture unit 1 = shadow map so the frag shader can sample it
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_shadowDepthTex);
    m_progLambert.setUnifInt("u_ShadowMap", 1);

    m_terrain.draw(x0, x1, z0, z1, &m_progLambert);
    renderWeather(viewproj);

    // --- Pass 3: copy the framebuffer to screen, then tint it if the camera is in fluid ---
    int fbWidth = this->width() * this->devicePixelRatio();
    int fbHeight = this->height() * this->devicePixelRatio();

    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_frameBuffer.handle());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, this->defaultFramebufferObject());
    glBlitFramebuffer(0, 0, fbWidth, fbHeight,
                      0, 0, fbWidth, fbHeight,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glBindFramebuffer(GL_FRAMEBUFFER, this->defaultFramebufferObject());
    glViewport(0, 0, fbWidth, fbHeight);

    // Sample a small bubble around the camera; exact floor(eye) can miss at voxel boundaries.
    glm::vec3 eye = m_player.mcr_camera.mcr_position;
    auto blockAt = [this](const glm::vec3 &p) {
        try {
            return m_terrain.getGlobalBlockAt(static_cast<int>(std::floor(p.x)),
                                              static_cast<int>(std::floor(p.y)),
                                              static_cast<int>(std::floor(p.z)));
        } catch (const std::out_of_range &) {
            return EMPTY;
        }
    };

    BlockType camBlock = EMPTY;
    const float xzOffsets[] = {0.f, -0.35f, 0.35f};
    const float yOffsets[] = {0.f, -0.25f, 0.25f, -0.6f, 0.6f};
    for (float dy : yOffsets) {
        for (float dx : xzOffsets) {
            for (float dz : xzOffsets) {
                BlockType nearby = blockAt(eye + glm::vec3(dx, dy, dz));
                if (nearby == LAVA) {
                    camBlock = LAVA;
                } else if (nearby == WATER && camBlock != LAVA) {
                    camBlock = WATER;
                }
            }
        }
    }

    if (camBlock == WATER || camBlock == LAVA || m_rainIntensity > 0.02f || m_snowIntensity > 0.02f) {
        if (m_quad.elemCount(INDEX) <= 0) {
            m_quad.destroyVBOdata();
            m_quad.createVBOdata();
        }

        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        m_progPostProcess.setUnifInt("u_InWater",
                camBlock == WATER ? 1 : 0);
        m_progPostProcess.setUnifInt("u_InLava",
                camBlock == LAVA ? 1 : 0);
        m_progPostProcess.setUnifFloat("u_RainIntensity", m_rainIntensity);
        m_progPostProcess.setUnifFloat("u_SnowIntensity", m_snowIntensity);
        m_progPostProcess.setUnifFloat("u_Time", m_elapsedTimeSec);
        m_progPostProcess.setUnifVec2("u_Resolution", glm::vec2(fbWidth, fbHeight));
        m_progPostProcess.drawInterleaved(m_quad);
        glEnable(GL_DEPTH_TEST);
    }
}

void MyGL::updateWeather(float dT) {
    WeatherState state = weatherAt(glm::vec2(m_player.mcr_position.x, m_player.mcr_position.z), m_elapsedTimeSec);
    float rate = 1.f - std::pow(0.02f, dT);
    m_rainIntensity += (state.rain - m_rainIntensity) * rate;
    m_snowIntensity += (state.snow - m_snowIntensity) * rate;
}

void MyGL::renderWeather(const glm::mat4 &viewproj) {
    if(m_rainIntensity <= 0.02f && m_snowIntensity <= 0.02f) {
        return;
    }
    m_weatherBillboards.updateVBOdata(m_player.mcr_camera.mcr_position,
                                      m_player.mcr_camera.forward(),
                                      m_elapsedTimeSec,
                                      m_rainIntensity,
                                      m_snowIntensity);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    m_progWeather.setUnifMat4("u_ViewProj", viewproj);
    m_progWeather.drawInterleaved(m_weatherBillboards);
    glDepthMask(GL_TRUE);
}

void MyGL::keyPressEvent(QKeyEvent *e) {
    if (e->key() == Qt::Key_Escape) {
        QApplication::quit();
        return;
    }
    if(e->isAutoRepeat()) {
        return;
    }
    if (e->key() == Qt::Key_W) {
        m_inputs.wPressed = true;
    } else if (e->key() == Qt::Key_S) {
        m_inputs.sPressed = true;
    } else if (e->key() == Qt::Key_D) {
        m_inputs.dPressed = true;
    } else if (e->key() == Qt::Key_A) {
        m_inputs.aPressed = true;
    } else if (e->key() == Qt::Key_Q) {
        m_inputs.qPressed = true;
    } else if (e->key() == Qt::Key_E) {
        m_inputs.ePressed = true;
    } else if (e->key() == Qt::Key_F) {
        m_inputs.fPressed = true;
    } else if (e->key() == Qt::Key_Space) {
        m_inputs.spacePressed = true;
    }
}

void MyGL::keyReleaseEvent(QKeyEvent *e) {
    if(e->isAutoRepeat()) {
        return;
    } else if (e->key() == Qt::Key_W) {
        m_inputs.wPressed = false;
    } else if (e->key() == Qt::Key_S) {
        m_inputs.sPressed = false;
    } else if (e->key() == Qt::Key_D) {
        m_inputs.dPressed = false;
    } else if (e->key() == Qt::Key_A) {
        m_inputs.aPressed = false;
    } else if (e->key() == Qt::Key_Q) {
        m_inputs.qPressed = false;
    } else if (e->key() == Qt::Key_E) {
        m_inputs.ePressed = false;
    } else if (e->key() == Qt::Key_F) {
        m_inputs.fPressed = false;
    } else if (e->key() == Qt::Key_Space) {
        m_inputs.spacePressed = false;
    }
}

void MyGL::mouseMoveEvent(QMouseEvent *e) {
    QPoint pos = e->pos();
    if(!m_hasPrevMousePos) {
        m_prevMousePos = pos;
        m_hasPrevMousePos = true;
        return;
    }
    QPoint delta = pos - m_prevMousePos;
    m_prevMousePos = pos;
    m_inputs.mouseX += glm::clamp(static_cast<float>(delta.x()), -10.f, 10.f);
    m_inputs.mouseY += glm::clamp(static_cast<float>(delta.y()), -10.f, 10.f);
}

void MyGL::mousePressEvent(QMouseEvent *e) {
    setFocus();
    m_prevMousePos = e->pos();
    m_hasPrevMousePos = true;
    if(e->button() == Qt::LeftButton) {
        m_player.removeBlock();
    } else if(e->button() == Qt::RightButton) {
        m_player.placeBlock(GRASS);
    }
}

glm::mat4 MyGL::computeLightSpaceMatrix() const {
    // sun direction, where its pointing TO
    glm::vec3 lightDir = glm::normalize(glm::vec3(-0.4f, -1.f, -0.3f));

    // make shadows follow the player so they dont disappear
    // bias upward a bit so trees and stuff above us get captured too
    glm::vec3 center = glm::vec3(
        m_player.mcr_position.x,
        m_player.mcr_position.y + 32.f,
        m_player.mcr_position.z
    );

    // put the light camera waaaay back along the light ray
    // so its looking toward center
    glm::vec3 lightPos = center - lightDir * 200.f;

    // same as a normal camera view matrix just from the suns pov
    glm::mat4 lightView = glm::lookAt(lightPos, center, glm::vec3(0, 1, 0));

    // sun is basically infinitely far so all rays are parallel
    // use ortho projection instead of perspective (no distortion)
    float r = 200.f;
    glm::mat4 lightProj = glm::ortho(
        -r, r,    // left right
        -r, r,    // bottom top
        1.f, 500.f  // near far
    );

    // without this the shadows shimmer as the player moves
    // we snap the frustum to texel boundaries to fix it
    float texelSizeNDC = 2.0f / static_cast<float>(SHADOW_MAP_RES);

    // project world origin thru the light matrix
    glm::mat4 shadowMatrix = lightProj * lightView;
    glm::vec4 origin = shadowMatrix * glm::vec4(0, 0, 0, 1);

    // perspective divide (kinda useless for ortho since w=1 but whatever)
    origin.x /= origin.w;
    origin.y /= origin.w;

    // fmod gets the sub-texel leftover, subtract it to snap to nearest texel
    lightProj[3][0] -= std::fmod(origin.x, texelSizeNDC);
    lightProj[3][1] -= std::fmod(origin.y, texelSizeNDC);

    // this matrix transforms world positions into the lights clip space
    // we use it in both passes
    return lightProj * lightView;
}
