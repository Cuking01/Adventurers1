#pragma once

#include "exchange.hpp"
#include "effects/ice_stick.hpp"
#include <raymath.h>
#include <cmath>

namespace demo::field {
inline constexpr Vector2 speedStart{1460, 121};
inline constexpr float speedWidth = 368;
inline constexpr Rectangle speedBounds{speedStart.x-36, speedStart.y-23, speedWidth+72, 73};

// Layout depends only on initial team size. A death never changes the coordinates.
struct Slot {
    Vector2 feet;
    float height;
    std::array<float, 3> resources;
    int hero;
    bool alive;
    Vector2 chest() const { return {feet.x, feet.y - height*.49f}; }
};

struct Board {
    std::array<std::array<Slot, 5>, 2> rows{};
    const demo::Teams& teams;

    Board(const demo::Teams& t, int rotation) : teams(t) {
        constexpr std::array<float, 3> values[] = {
            {.85f,.52f,.46f}, {.72f,.65f,.28f}, {.94f,.43f,.89f},
            {.58f,.48f,.85f}, {.76f,.72f,.35f}
        };
        for (bool enemy : {false, true}) {
            const int count = teams[enemy].size;
            const float step = count == 5 ? 204 : count == 4 ? 240 : 280;
            const float base = count == 5 ? 224 : count == 4 ? 240 : 257;
            for (int i=0; i<count; ++i) {
                const float offset = i - (count-1)*.5f;
                const float x = (enemy ? 1260 : 610) + offset*step;
                const float y = (enemy ? 536 : 790) + offset*step*.47f;
                int hero = (i + rotation + int(enemy))%3;
                if (count == 3 && enemy) hero = ((i==0 ? 1 : i==1 ? 0 : 2) + rotation)%3;
                rows[enemy][i] = {{x,y}, base + offset*6, values[(i+3*enemy)%5],
                                  hero, teams[enemy].alive(i)};
            }
        }
    }

    // Only the preview may substitute an available actor in a small lineup.
    int find(bool enemy, int hero, int preferred = -1) const {
        if (teams[enemy].alive(preferred) && rows[enemy][preferred].hero == hero)
            return preferred;
        int fallback = -1;
        for (int i=0; i<teams[enemy].size; ++i) {
            const auto& s = rows[enemy][i];
            if (!s.alive) continue;
            if (s.hero == hero) return i;
            if (fallback < 0) fallback = i;
        }
        return fallback;
    }

    Vector2 center(bool enemy) const {
        const auto& row = rows[enemy];
        return Vector2Lerp(row[0].feet, row[teams[enemy].size-1].feet, .5f);
    }
};

using Mode = demo::Playback::Mode;
enum Direction { side, northeast, southwest };
struct Facing {
    Direction direction;
    bool flip;
};

constexpr Facing face(Vector2 from, Vector2 target) {
    const float dx = target.x - from.x;
    const float dy = target.y - from.y;
    // Switch at about 31 degrees in screen space, independent of resolution.
    const float limit = 0.6f * (dx < 0 ? -dx : dx);
    if (dy < -limit) return {northeast, dx < 0};
    if (dy > limit) return {southwest, dx > 0};
    return {side, dx < 0};
}

inline void drawBars(int x, int y, float scale, const Slot& slot, bool enemy) {
    const Color colors[]{enemy ? Color{241, 93, 78, 255} : Color{105, 219, 99, 255},
                         {62, 192, 249, 255}, {255, 202, 69, 255}};
    // Round each logical dimension separately so no shared integer unit jumps.
    const auto px = [scale](int size) { return std::max(1, int(std::round(size * scale))); };
    const int width = px(120);
    const int gap = px(2);
    const int heights[]{px(11), px(7), px(7)};
    const int total = heights[0] + heights[1] + heights[2] + 4 * gap;
    const int left = x - width / 2;
    DrawRectangle(left - gap, y - gap, width + 2 * gap, total, {26, 30, 46, 255});
    for (int i = 0; i < 3; ++i) {
        DrawRectangle(left, y, width, heights[i], {55, 64, 82, 255});
        DrawRectangle(left, y, int(width * std::clamp(slot.resources[i], 0.f, 1.f)), heights[i], colors[i]);
        y += heights[i] + gap;
    }
}

inline Camera2D fieldCamera() {
    const float zoom = std::min(GetScreenWidth() / 1920.f, GetScreenHeight() / 1080.f);
    return {{(GetScreenWidth() - 1920*zoom)/2, (GetScreenHeight() - 1080*zoom)/2},
            {}, 0, zoom};
}

// These offsets are measured from the boots in units of cropped sprite height.
inline Vector2 wandTip(const Slot& caster, Facing facing, float tilt, float lift) {
    constexpr Vector2 tips[]{{.30f,-.81f}, {.38f,-.92f}, {-.29f,-.29f}};
    auto tip = tips[facing.direction];
    if (facing.flip) tip.x = -tip.x;
    tip = Vector2Rotate(tip, tilt * DEG2RAD);
    tip.y -= lift;
    return Vector2Add(caster.feet, Vector2Scale(tip, caster.height));
}

// Prefer a shallow arc. For long cross-field shots, choose the curve with
// the most clearance through the two ranks. This never changes who is hit.
inline effects::ice_stick::IcePath icePath(Vector2 wand, Vector2 target, const Slot& caster, const Slot& victim, const Board& board) {
    const float span = std::abs(target.x - wand.x);
    effects::ice_stick::IcePath best{wand, target, std::min(42.f, span*.075f)};
    if (span < 450) return best;
    float bestClearance = -1;
    for (float lift : {best.lift, 0.f, -65.f, 110.f, -125.f}) {
        effects::ice_stick::IcePath path{wand, target, lift};
        float clearance = 1;
        for (const auto& team : board.rows) {
            for (const auto& other : team) {
                if (!other.alive) continue;
                if (&other == &caster || &other == &victim) continue;
                const auto feet = other.feet;
                for (int k = 1; k < 20; ++k) {
                    const auto p = path.at(k/20.f);
                    const float x = (p.x - feet.x)/110;
                    const float y = (p.y - feet.y + other.height*.5f)/(other.height*.5f + 35);
                    clearance = std::min(clearance, x*x + y*y);
                }
            }
        }
        if (clearance > bestClearance) {
            best = path;
            bestClearance = clearance;
        }
        if (clearance >= 1) break;
    }
    return best;
}
} // namespace demo::field
