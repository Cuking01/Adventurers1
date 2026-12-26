#pragma once

#include <raylib.h>

namespace demo::effects::ice_stick {
struct IcePath {
    Vector2 source, target;
    float lift;
    Vector2 at(float t) const {
        return {source.x + (target.x - source.x)*t,
                source.y + (target.y - source.y)*t - 4*lift*t*(1-t)};
    }
};

void drawTarget(Vector2 feet, float time, float progress);
void drawCast(Vector2 wand, float time);
void drawIce(const IcePath& path, float time);
void drawRain(Vector2 feet, float height, float age, int index, bool occupied, bool ultimate);
void drawUltimate(Vector2 first, Vector2 last, Vector2 wand, float time,
                  Texture2D caster, Texture2D pop, bool enemy);
} // namespace demo::effects::ice_stick
