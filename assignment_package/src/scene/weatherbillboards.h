#pragma once
#include "../drawable.h"

class WeatherBillboards : public Drawable {
public:
    WeatherBillboards(OpenGLContext *context);
    void createVBOdata() override;
    void updateVBOdata(const glm::vec3 &cameraPos,
                       const glm::vec3 &cameraForward,
                       float time,
                       float rainIntensity,
                       float snowIntensity);
};
