#pragma once

#include <raylib.h>

namespace demo {
void drawSlash(Vector2 center, float age);
void drawTarget(Vector2 feet, float time);
struct IcePath {
    Vector2 source, target;
    float lift;
    Vector2 at(float t) const {
        return {source.x + (target.x - source.x)*t,
                source.y + (target.y - source.y)*t - 4*lift*t*(1-t)};
    }
};
void drawIce(const IcePath& path, float time);
void drawDamage(Font font, Vector2 feet, float height, float age, bool frost);
} // namespace demo
