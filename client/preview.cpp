#include "preview.hpp"
#include "effects.hpp"
#include <raymath.h>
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
    auto pose = [](const char* file, float anchor, float heightRatio = 1.f) {
        return Pose{loadArt(file, true), heightRatio, anchor};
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
    // Match hood size and boot spacing across the differently cropped poses.
    attack_ = {
        pose("heroes/sunshine-ice-ready.png", .47f, .94f),
        pose("heroes/sunshine-ice-windup.png", .48f, .87f),
        pose("heroes/sunshine-ice-sink.png", .47f, .78f),
        pose("heroes/sunshine-ice-crouch.png", .46f, .68f),
        pose("heroes/sunshine-ice-push.png", .41f, .74f),
        pose("heroes/sunshine-ice-slash.png", .36f, .86f),
    };
    const auto shaderFile = std::string(GetApplicationDirectory()) + "assets/motion/attack.fs";
    interpolate_ = LoadShader(nullptr, shaderFile.c_str());
    firstPose_ = GetShaderLocation(interpolate_, "firstPose");
    lastPose_ = GetShaderLocation(interpolate_, "lastPose");
    firstFrame_ = GetShaderLocation(interpolate_, "firstFrame");
    lastFrame_ = GetShaderLocation(interpolate_, "lastFrame");
    fraction_ = GetShaderLocation(interpolate_, "phase");
    for (int i = 0; i < int(motion_.size()); ++i) {
        const int from = i == 6 ? 2 : i;
        const int to = i == 6 ? 5 : i+1;
        motion_[i] = loadArt(TextFormat("motion/rogue-%d-%d.png", from, to), false);
    }
    const auto fontFile = std::string(GetApplicationDirectory()) + "assets/fonts/DejaVuSans-BoldOblique.ttf";
    damageFont_ = LoadFontEx(fontFile.c_str(), 112, nullptr, 0);
    SetTextureFilter(damageFont_.texture, TEXTURE_FILTER_BILINEAR);
    flash_ = LoadShaderFromMemory(nullptr, R"(
        #version 330
        in vec2 fragTexCoord;
        uniform sampler2D texture0;
        out vec4 finalColor;
        void main() {
            vec4 pixel = texture(texture0, fragTexCoord);
            finalColor = vec4(mix(pixel.rgb, vec3(1.0), .85), pixel.a);
        }
    )");
    auto valid = [](const auto& poses) {
        return std::ranges::all_of(poses, [](const Pose& p) { return IsTextureValid(p.texture); });
    };
    interpolationAvailable_ = firstPose_ >= 0 && lastPose_ >= 0 && firstFrame_ >= 0 &&
                              lastFrame_ >= 0 && fraction_ >= 0 &&
                              std::ranges::all_of(motion_, IsTextureValid);
    if (!interpolationAvailable_) TraceLog(LOG_WARNING, "Attack interpolation unavailable, using key poses");
    return IsTextureValid(map_) && valid(attack_) && valid(iceCast_) &&
           std::ranges::all_of(idle_, valid);
}

Preview::~Preview() {
    for (const auto& poses : idle_)
        for (const auto& p : poses) UnloadTexture(p.texture);
    for (const auto& p : iceCast_) UnloadTexture(p.texture);
    for (const auto& p : attack_) UnloadTexture(p.texture);
    for (auto field : motion_) UnloadTexture(field);
    UnloadShader(interpolate_);
    UnloadFont(damageFont_);
    UnloadShader(flash_);
    UnloadTexture(map_);
}

void Preview::drawTransition(demo::Transition blend, Vector2 feet, float height, float tilt) const {
    auto index = [](demo::AttackPose frame) {
        return frame == demo::AttackPose::idle ? 0 : 1 + static_cast<int>(frame);
    };
    if (index(blend.from) > index(blend.to)) {
        std::swap(blend.from, blend.to);
        blend.fraction = 1 - blend.fraction;
    }
    const int a = index(blend.from), b = index(blend.to);
    const auto& field = motion_[b == a+1 ? a : 6]; // push to windup during recovery
    auto bind = [&](int key, int texture, int frame) {
        const auto& [sprite, ratio, anchor] = key == 0 ? idle_[2][side] : attack_[key-1];
        const Vector3 bounds{ratio*sprite.width/sprite.height, ratio, anchor};
        SetShaderValueTexture(interpolate_, texture, sprite);
        SetShaderValue(interpolate_, frame, &bounds, SHADER_UNIFORM_VEC3);
    };
    BeginShaderMode(interpolate_);
    bind(a, firstPose_, firstFrame_);
    bind(b, lastPose_, lastFrame_);
    SetShaderValue(interpolate_, fraction_, &blend.fraction, SHADER_UNIFORM_FLOAT);
    const float unit = height / 320;
    DrawTexturePro(field, {0,0,float(field.width),float(field.height)},
                   {feet.x,feet.y,512*unit,384*unit}, {208*unit,352*unit}, tilt, WHITE);
    EndShaderMode();
}

namespace {
Camera2D fieldCamera() {
    const float zoom = std::min(GetScreenWidth() / 1920.f, GetScreenHeight() / 1080.f);
    return {{(GetScreenWidth() - 1920*zoom)/2, (GetScreenHeight() - 1080*zoom)/2},
            {}, 0, zoom};
}

// These offsets are measured from the boots in units of cropped sprite height.
Vector2 wandTip(const Slot& caster, Facing facing, float tilt, float lift) {
    constexpr Vector2 tips[]{{.30f,-.81f}, {.38f,-.92f}, {-.29f,-.29f}};
    auto tip = tips[facing.direction];
    if (facing.flip) tip.x = -tip.x;
    tip = Vector2Rotate(tip, tilt * DEG2RAD);
    tip.y -= lift;
    return Vector2Add(caster.feet, Vector2Scale(tip, caster.height));
}

// Prefer a shallow arc. For long cross-field shots, choose the curve with
// the most clearance through the two ranks. This never changes who is hit.
demo::IcePath icePath(Vector2 wand, Vector2 target, const Slot& caster, const Slot& victim) {
    const float span = std::abs(target.x - wand.x);
    demo::IcePath best{wand, target, std::min(42.f, span*.075f)};
    if (span < 450) return best;
    float bestClearance = -1;
    for (float lift : {best.lift, 0.f, -65.f, 110.f, -125.f}) {
        demo::IcePath path{wand, target, lift};
        float clearance = 1;
        for (const Slot* team : {allies, enemies}) {
            for (int i = 0; i < 3; ++i) {
                const auto& other = team[i];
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
} // namespace

void Preview::update() {
    const float dt = GetFrameTime();
    if (!playback_.clock.paused)
        idleTime_ = std::fmod(idleTime_ + dt, 2*PI/2.8f);
    if (view_ == 0 && IsKeyPressed(KEY_R)) {
        rotation_ = (rotation_ + 1) % 3;
        playback_ = {};
    }
    if (view_ == 0 && IsKeyPressed(KEY_V)) uniformEnemyFacing_ = !uniformEnemyFacing_;
    if (interpolationAvailable_ && IsKeyPressed(KEY_T)) smooth_ = !smooth_;
    if (IsKeyPressed(KEY_H)) bars_ = !bars_;
    if (IsKeyPressed(KEY_M)) mirror_ = !mirror_;
    for (int key = KEY_ZERO; key <= KEY_FOUR; ++key)
        if (IsKeyPressed(key)) view_ = key - KEY_ZERO;

    if (view_ != 0 || !mirror_ || IsKeyPressed(KEY_BACKSPACE)) playback_ = {};
    if (IsKeyPressed(KEY_B) || IsKeyPressed(KEY_I)) {
        view_ = 0;
        mirror_ = true;
        playback_ = {demo::Playback::exchange};
        if (IsKeyPressed(KEY_I)) playback_.tourStep(0);
    } else if (!view_ && mirror_ && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        const Vector2 p = GetScreenToWorld2D(GetMousePosition(), fieldCamera());
        for (int i = 0; i < 3; ++i) {
            for (bool enemy : {false, true}) {
                const auto& slot = enemy ? enemies[i] : allies[i];
                const float h = slot.height;
                if (CheckCollisionPointRec(p, {slot.feet.x-.36f*h, slot.feet.y-h, .72f*h, h})) {
                    playback_.fire({!enemy, i});
                    return;
                }
            }
        }
    }
    if (!playback_.playing()) return;
    auto& clock = playback_.clock;
    if (IsKeyPressed(KEY_P)) clock.paused = !clock.paused;
    if (IsKeyPressed(KEY_ENTER)) clock = {demo::finish, false};
    playback_.advance(dt);
}

void Preview::draw() const {
    const auto canvas = fieldCamera();
    const float scale = canvas.zoom;
    const auto [dx,dy] = canvas.offset;
    DrawTexturePro(map_, {0, 0, float(map_.width), float(map_.height)},
                   {dx, dy, 1920 * scale, 1080 * scale}, {}, 0, WHITE);

    if (view_ == 4) return;

    const auto& clock = playback_.clock;
    const bool combo = playback_.mode == demo::Playback::exchange;
    const bool showing = playback_.mode != demo::Playback::idle;
    const float now = showing ? clock.time : -1.f;
    const bool active = playback_.playing();
    const bool castPreview = !active && IsKeyDown(KEY_SPACE);
    const int rogue = (2 - rotation_ + 3) % 3;
    const int knight = (3 - rotation_) % 3;
    const int mage = (1 - rotation_ + 3) % 3;
    const auto& victim = enemies[knight];
    const auto [enemyCaster, targetIndex] = combo ? demo::Shot{true, rogue} : playback_.shot;
    const auto& caster = enemyCaster ? enemies[mage] : allies[mage];
    const auto& targetSlot = enemyCaster ? allies[targetIndex] : enemies[targetIndex];
    const int targetHero = (targetIndex + rotation_) % 3;
    // Keep the arm on the outside of the silhouette for nearly vertical shots.
    Facing aim = face(caster.feet, targetSlot.feet);
    if (enemyCaster) aim = {southwest, false};
    else if (std::abs(targetSlot.feet.x - caster.feet.x) < 40) aim = {northeast, false};
    const Vector2 contactPoint{victim.feet.x - 157, victim.feet.y + 14};
    const float castSide = (aim.direction == southwest) != aim.flip ? -1.f : 1.f;
    const auto motion = demo::castMotion(now);
    // Once released, the bolt and fading glow stay independent of the recovery.
    const auto emission = demo::castMotion(std::min(now, demo::release));
    const Vector2 wand = wandTip(caster, aim, castSide * emission.tilt, emission.lift);
    const auto chest = [](const Slot& slot) {
        return Vector2{slot.feet.x, slot.feet.y - slot.height*.49f};
    };
    const auto targetChest = chest(targetSlot);
    const auto path = icePath(wand, targetChest, caster, targetSlot);
    const auto flyDir = Vector2Normalize(Vector2Subtract(targetChest, path.at(.99f)));
    const float darkness = demo::phase(now,demo::charge,demo::release) *
                           (1-demo::phase(now,demo::impact,demo::impact+.32f));
    if (darkness > 0)
        DrawRectangleRec({dx,dy,1920*scale,1080*scale},Fade({18,27,77,255},darkness*.35f));

    if (active && now >= demo::charge && now < demo::impact) {
        BeginMode2D(canvas);
        demo::drawTarget(targetSlot.feet, now);
        EndMode2D();
    }
    auto actor = [&](int i, Slot slot, bool enemy, Facing facing) {
        const bool shooter = i == 1 && enemy == enemyCaster;
        const bool casting = (i == 1 && castPreview) || (shooter && active && clock.casting());
        const bool moving = combo && active && !enemy && i == 2;
        const auto [direction, flip] = facing;
        const auto pose = moving ? clock.attackPose() : demo::AttackPose::idle;
        const auto& [t, heightRatio, anchor] = pose == demo::AttackPose::idle
            ? (casting ? iceCast_ : idle_[i])[direction]
            : attack_[static_cast<int>(pose)];
        const float idleHeight = scale * slot.height;
        float h = idleHeight * heightRatio;
        float x = dx + slot.feet.x * scale;
        float y = dy + slot.feet.y * scale;
        float jump = 0, tilt = 0;
        const float barY = y - idleHeight - 44*scale;
        const bool frost = enemy != enemyCaster && i == targetHero;
        const bool hitTarget = frost || (combo && enemy && i == 0);
        const float age = now - (frost ? demo::impact : demo::contact);
        const bool hit = hitTarget && age >= 0 && age < .32f;
        if (showing) {
            if (hitTarget) slot.resources[0] -= clock.hpLoss(frost);
            if (shooter) slot.resources[1] -= .15f*demo::phase(now,demo::release,demo::release+.2f);
            if (combo && !enemy && i==2) slot.resources[2] -= .2f*demo::phase(now,demo::launch,demo::contact);
        }
        const bool dash = moving && now < demo::landed;
        if (dash) {
            const float travel = clock.travel();
            const auto feet = Vector2Lerp(slot.feet,contactPoint,travel);
            x = dx + feet.x*scale;
            y = dy + feet.y*scale;
            const bool returning = now >= demo::retreat;
            const float arc = returning ? demo::phase(now,demo::retreat,demo::landed) : travel;
            jump = 4*arc*(1-arc)*(returning ? 68 : 28)*scale;
            tilt = (returning ? -7.f : 3.f)*jump/(50*scale);
        } else if (casting && active) {
            tilt = castSide * motion.tilt;
            jump = h * motion.lift;
        } else if (!view_ && !casting) {
            const float breath = std::sin(2.8f*idleTime_ + i*2 + enemy);
            // Float at a constant size. Combining zoom with lift made the hat
            // move faster than the boots and modulated fine texture detail.
            if (i == 1) jump = (1 + breath)*4*scale;
            else h *= 1 + .009f*breath;
        }
        if (hit) {
            const Vector2 dir = frost ? flyDir : Vector2{1,0};
            const float recoil = 1-age/.32f;
            const float offset = scale*recoil*(18 + 9*std::sin(age*105));
            x += dir.x*offset;
            y += dir.y*offset;
            tilt = dir.x*recoil*7;
        }
        // Breathing changes height only, so planted feet do not slide sideways.
        const float w = idleHeight*heightRatio*t.width/t.height;
        const float pivot = flip ? 1 - anchor : anchor;
        DrawEllipse(int(x), int(y - idleHeight * .018f), idleHeight*.26f, idleHeight*.05f, {51,31,44,78});
        const bool flash = hit && age < .085f;
        const auto blend = demo::transition(now);
        if (interpolationAvailable_ && smooth_ && dash && blend.from != blend.to) {
            drawTransition(blend, {x,y-jump}, idleHeight, tilt);
        } else {
            if (flash) BeginShaderMode(flash_);
            DrawTexturePro(t, {0,0,flip ? -float(t.width) : float(t.width),float(t.height)},
                           {x,y-jump,w,h}, {w*pivot,h}, tilt, WHITE);
            if (flash) EndShaderMode();
        }
        if (bars_ && !(dash && now >= demo::launch))
            drawBars(int(dx + slot.feet.x*scale),int(barY),scale,slot,enemy);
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
        if (active && enemy == enemyCaster && hero == 1 && clock.casting()) facing = aim;
        if (combo && active && !enemy && hero == 2) facing = {side, false};
        if (!active && IsKeyDown(KEY_F)) facing = {side, enemy};
        actor(hero, slot, enemy, facing);
    };
    if (mirror_) {
        for (int index : {1, 0, 2}) drawSlot(index, true);
    }
    for (int index : {0, 1, 2})
        if (!combo || !active || index != rogue) drawSlot(index, false);
    if (!active) return;
    if (combo) drawSlot(rogue, false);
    BeginMode2D(canvas);
    if (combo) {
        demo::drawSlash(chest(victim), now-demo::contact);
        demo::drawDamage(damageFont_, victim.feet,victim.height,now-demo::contact,false);
    }
    demo::drawIce(path, now);
    demo::drawDamage(damageFont_, targetSlot.feet,targetSlot.height,now-demo::impact,true);
    EndMode2D();
}
