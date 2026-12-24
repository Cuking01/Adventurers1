#include "preview.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace {
// Positions are ground contacts in the original 1920 x 1080 composition.
struct Slot {
    Vector2 feet;
    float height;
    std::array<float, 3> resources;
};

constexpr Slot allies[]{
    {{340, 654}, 272, {0.85f, 0.52f, 0.46f}},
    {{620, 805}, 265, {0.72f, 0.65f, 0.28f}},
    {{900, 950}, 246, {0.94f, 0.32f, 0.89f}}
};
constexpr Slot enemies[]{
    {{1160, 540}, 249, {0.58f, 0.48f, 0.85f}},
    {{890, 404}, 232, {0.88f, 0.42f, 0.63f}},
    {{1450, 688}, 245, {0.76f, 0.72f, 0.35f}}
};

enum Direction { side, northeast, southwest };

constexpr Vector2 center(const Slot (&slots)[3]) {
    Vector2 sum{};
    for (const auto& slot : slots) {
        sum.x += slot.feet.x;
        sum.y += slot.feet.y;
    }
    return {sum.x / 3, sum.y / 3};
}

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

void drawBars(int x, int y, float scale, const Slot& slot, bool enemy) {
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
        DrawRectangle(left, y, int(width * slot.resources[i]), heights[i], colors[i]);
        y += heights[i] + gap;
    }
}

Texture2D loadArt(const char* path, bool sprite) {
    auto file = std::string(GetApplicationDirectory()) + "assets/" + path;
    Image image = LoadImage(file.c_str());
    if (!IsImageValid(image)) return {};
    if (sprite) ImageAlphaCrop(&image, 0.05f);
    Texture2D texture = LoadTextureFromImage(image);
    UnloadImage(image);
    if (IsTextureValid(texture)) {
        GenTextureMipmaps(&texture);
        SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
    }
    return texture;
}
} // namespace

bool Preview::load() {
    map_ = loadArt("maps/old-bridge.png", false);
    auto pose = [](const char* file, float anchor) {
        return Pose{loadArt(file, true), anchor};
    };
    // Each row is ordered by Direction. The diagonal art has its own boot anchors.
    idle_[0] = {pose("heroes/copper-king.png", 0.62f),
                pose("heroes/copper-king-ne-idle.png", 0.69f),
                pose("heroes/copper-king-sw-idle.png", 0.61f)};
    idle_[1] = {pose("heroes/ice-stick-idle.png", 0.52f),
                pose("heroes/ice-stick-ne-idle.png", 0.48f),
                pose("heroes/ice-stick-sw-idle.png", 0.42f)};
    idle_[2] = {pose("heroes/sunshine-ice.png", 0.47f),
                pose("heroes/sunshine-ice-ne-idle.png", 0.46f),
                pose("heroes/sunshine-ice-sw-idle.png", 0.46f)};
    iceCast_ = {pose("heroes/ice-stick.png", 0.50f),
                pose("heroes/ice-stick-ne-cast.png", 0.39f),
                pose("heroes/ice-stick-sw-cast.png", 0.46f)};
    auto valid = [](const Directions& poses) {
        return std::ranges::all_of(poses, [](const Pose& p) { return IsTextureValid(p.texture); });
    };
    return IsTextureValid(map_) && valid(iceCast_) && std::ranges::all_of(idle_, valid);
}

Preview::~Preview() {
    for (const auto& poses : idle_)
        for (const auto& p : poses) UnloadTexture(p.texture);
    for (const auto& p : iceCast_) UnloadTexture(p.texture);
    UnloadTexture(map_);
}

void Preview::update() {
    if (view_ == 0 && IsKeyPressed(KEY_R)) rotation_ = (rotation_ + 1) % 3;
    if (view_ == 0 && IsKeyPressed(KEY_V)) uniformEnemyFacing_ = !uniformEnemyFacing_;
    if (IsKeyPressed(KEY_H)) bars_ = !bars_;
    if (IsKeyPressed(KEY_M)) mirror_ = !mirror_;
    for (int key = KEY_ZERO; key <= KEY_FOUR; ++key)
        if (IsKeyPressed(key)) view_ = key - KEY_ZERO;
}

void Preview::draw() const {
    const float scale = std::min(GetScreenWidth() / 1920.f, GetScreenHeight() / 1080.f);
    const float dx = (GetScreenWidth() - 1920 * scale) / 2;
    const float dy = (GetScreenHeight() - 1080 * scale) / 2;
    DrawTexturePro(map_, {0, 0, float(map_.width), float(map_.height)},
                   {dx, dy, 1920 * scale, 1080 * scale}, {}, 0, WHITE);

    if (view_ == 4) return;

    const bool castPreview = IsKeyDown(KEY_SPACE);
    auto actor = [&](int i, const Slot& slot, bool enemy, Facing facing) {
        const bool casting = i == 1 && castPreview;
        const auto [direction, flip] = facing;
        const auto& [t, anchor] = (casting ? iceCast_ : idle_[i])[direction];
        const float h = scale * slot.height;
        const float w = h * t.width / t.height;
        const float x = dx + slot.feet.x * scale;
        const float y = dy + slot.feet.y * scale;
        const float pivot = flip ? 1 - anchor : anchor;
        DrawEllipse(int(x), int(y - h * 0.018f), h * 0.26f, h * 0.05f, {51, 31, 44, 78});
        DrawTexturePro(t, {0, 0, flip ? -float(t.width) : float(t.width), float(t.height)},
                       {x, y, w, h}, {w * pivot, h}, 0, WHITE);
        if (bars_) drawBars(int(x), int(y - h - 44 * scale), scale, slot, enemy);
    };
    if (view_ > 0) {
        const int i = view_ - 1;
        actor(i, {{960, 960}, 700, allies[i].resources}, false, {});
        return;
    }
    constexpr auto allyCenter = center(allies);
    constexpr auto enemyCenter = center(enemies);
    auto drawSlot = [&](int index, bool enemy) {
        const int hero = (index + rotation_) % 3;
        const auto& slot = enemy ? enemies[index] : allies[index];
        // In the preview the two mages cast at each other.
        Vector2 target = enemy ? allyCenter : enemyCenter;
        if (hero == 1 && mirror_ && castPreview)
            target = enemy ? allies[index].feet : enemies[index].feet;
        Facing facing = face(slot.feet, target);
        // Keep allies' eyes visible while idle. Only the caster turns to aim.
        if (!enemy && !(hero == 1 && castPreview) && !IsKeyDown(KEY_C))
            facing = {side, false};
        if (enemy && uniformEnemyFacing_) facing = {southwest, false};
        if (IsKeyDown(KEY_F)) facing = {side, enemy};
        actor(hero, slot, enemy, facing);
    };
    if (mirror_) {
        for (int index : {1, 0, 2}) drawSlot(index, true);
    }
    for (int index : {0, 1, 2}) drawSlot(index, false);
}
