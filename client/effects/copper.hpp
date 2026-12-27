#pragma once
#include <raylib.h>

namespace demo::effects::copper {
enum class Action { sword, charge, wind, taunt };
Vector2 meleeFeet(Vector2 start, Vector2 target, float height, float age, bool enemy, bool charge);
void cleave(Vector2 target, float age, bool enemy, bool charge);
bool drawAction(Texture2D atlas, Vector2 feet, float height, float age, bool enemy, Action action);
void gale(Vector2 feet, float height, Vector2 first, Vector2 last, float age, bool enemy);
void challenge(Vector2 feet, float height, float age, bool enemy);
void crest(Vector2 center, float size);
}
