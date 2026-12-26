#pragma once

#include <raylib.h>

namespace demo::effects {
inline constexpr Color ice{87, 229, 255, 255};
inline constexpr Color blue{37, 110, 224, 255};
inline constexpr Color gold{255, 190, 63, 255};
inline constexpr Color ink{45, 25, 56, 255};

Vector2 offset(Vector2 p, float angle, float radius);
void glow(Vector2 p, float radius, Color color, float alpha);
void shard(Vector2 p, float angle, float length, float width, Color color, float opacity);
void burst(Vector2 p, float age, bool frost);

void drawVacancy(Vector2 p);
void drawDefeat(Vector2 feet, float age);
void drawStatus(Vector2 feet, float height, float age, bool stun);
void drawDamage(Font font, Vector2 feet, float height, float age, bool frost, int damage);
} // namespace demo::effects
