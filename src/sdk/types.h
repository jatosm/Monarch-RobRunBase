#pragma once
#include <cmath>

namespace rust
{
    struct vector3 final
    {
        float x{ 0.0f };
        float y{ 0.0f };
        float z{ 0.0f };

        bool sane() const
        {
            return x > -1.0e5f && x < 1.0e5f
                && y > -1.0e5f && y < 1.0e5f
                && z > -1.0e5f && z < 1.0e5f
                && (x != 0.0f || y != 0.0f || z != 0.0f);
        }
    };
}
