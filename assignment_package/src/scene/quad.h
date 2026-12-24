#pragma once
#include "../drawable.h"

// A screen-spanning quadrangle used by the post-process pipeline.
class Quad : public Drawable {
public:
    Quad(OpenGLContext* context);
    void createVBOdata() override;
};
