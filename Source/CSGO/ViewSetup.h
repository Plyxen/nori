#pragma once

#include "Vector.h"

#include <Utils/Pad.h>

namespace csgo
{

struct ViewSetup {
    PAD(172);
    void* csm;
    float fov;
    PAD(4);
    Vector origin;
    PAD(16);
    float farZ;
};

}
