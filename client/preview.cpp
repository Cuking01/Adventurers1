#include "preview.hpp"
#include "effects/common.hpp"
#include "effects/ice_stick.hpp"
#include "effects/sunshine_ice.hpp"
#include <raymath.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace fx = demo::effects;

namespace {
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
        DrawRectangle(left, y, int(width * std::clamp(slot.resources[i], 0.f, 1.f)), heights[i], colors[i]);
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
    icePop_ = loadArt("effects/giant-ice-pop.png", true);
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
    return IsTextureValid(map_) && IsTextureValid(icePop_) && valid(attack_) && valid(iceCast_) &&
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
    UnloadTexture(icePop_);
    UnloadTexture(map_);
}

void Preview::drawTransition(demo::Transition blend, Vector2 feet, float height, float tilt, bool flip) const {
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
    DrawTexturePro(field, {0,0,flip ? -float(field.width) : float(field.width),float(field.height)},
                   {feet.x,feet.y,512*unit,384*unit}, {(flip ? 304 : 208)*unit,352*unit}, tilt, WHITE);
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
fx::ice_stick::IcePath icePath(Vector2 wand, Vector2 target, const Slot& caster, const Slot& victim, const Board& board) {
    const float span = std::abs(target.x - wand.x);
    fx::ice_stick::IcePath best{wand, target, std::min(42.f, span*.075f)};
    if (span < 450) return best;
    float bestClearance = -1;
    for (float lift : {best.lift, 0.f, -65.f, 110.f, -125.f}) {
        fx::ice_stick::IcePath path{wand, target, lift};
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

    if (!view_) {
        const int own = IsKeyPressed(KEY_RIGHT) - IsKeyPressed(KEY_LEFT);
        const int other = IsKeyPressed(KEY_UP) - IsKeyPressed(KEY_DOWN);
        if (own || other) {
            if (own) preferred_[0] = -1;
            if (other) preferred_[1] = -1;
            teams_[0].resize(own);
            teams_[1].resize(other);
            playback_ = {};
            mirror_ = true;
        }
    }
    if (IsKeyPressed(KEY_BACKSPACE)) {
        playback_ = {};
        preferred_ = {-1,-1};
        for (auto& team : teams_) team.fallen = {};
    }
    if (view_ != 0 || !mirror_) playback_ = {};

    const Board board(teams_, rotation_);
    if (IsKeyPressed(KEY_B) || IsKeyPressed(KEY_I)) {
        view_ = 0;
        mirror_ = true;
        if (IsKeyPressed(KEY_I)) playback_.startTour(teams_);
        else if (teams_[0].anyAlive() && teams_[1].anyAlive())
            playback_.start(Mode::exchange, {true, board.find(false, 2, preferred_[0])});
    } else if (!view_ && mirror_) {
        const bool left = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        const bool right = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
        const bool death = IsKeyPressed(KEY_D);
        const bool middle = IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE);
        if (left || right || death || middle) {
            const Vector2 cursor = GetScreenToWorld2D(GetMousePosition(), fieldCamera());
            const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            const bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
            const auto mode = death ? Mode::lethal : right ? Mode::melee :
                              ctrl ? Mode::ultimate : shift ? Mode::rain : Mode::single;
            for (bool enemy : {false,true}) {
                for (int i=0; i<teams_[enemy].size; ++i) {
                    const auto& slot = board.rows[enemy][i];
                    const float h = slot.height;
                    if (!CheckCollisionPointRec(cursor, {slot.feet.x-.38f*h, slot.feet.y-h, .76f*h, h+14}))
                        continue;
                    if (middle && slot.alive) {
                        preferred_[enemy] = preferred_[enemy] == i ? -1 : i;
                        playback_ = {};
                    } else if (death && !slot.alive) {
                        teams_[enemy].fallen[i] = false;
                        playback_ = {};
                    } else if (teams_[!enemy].anyAlive() &&
                               (slot.alive || mode == Mode::rain || mode == Mode::ultimate)) {
                        playback_.start(mode, {!enemy, i});
                    }
                    return;
                }
            }
        }
    }
    if (playback_.playing()) {
        if (IsKeyPressed(KEY_P)) playback_.clock.paused = !playback_.clock.paused;
        playback_.advance(dt, teams_, IsKeyPressed(KEY_ENTER));
    }
}

void Preview::draw() const {
    const auto canvas = fieldCamera();
    const float scale = canvas.zoom;
    const auto [dx,dy] = canvas.offset;
    DrawTexturePro(map_, {0, 0, float(map_.width), float(map_.height)},
                   {dx, dy, 1920 * scale, 1080 * scale}, {}, 0, WHITE);

    if (view_ == 4) return;

    Board board(teams_, rotation_);
    const auto& play = playback_;
    const auto& clock = play.clock;
    const bool combo = play.mode == Mode::exchange;
    const bool active = play.playing();
    const bool castPreview = !active && IsKeyDown(KEY_SPACE);
    const bool area = play.area();
    const bool ultimate = play.mode == Mode::ultimate;
    const float now = play.mode != Mode::idle ? clock.time : -1.f;
    const bool bladeEnemy = !combo && play.shot.enemyCaster;
    const bool enemyCaster = play.shot.enemyCaster;
    const int targetIndex = play.shot.targetSlot;
    // All effects refer to concrete positions, even when two heroes share a sprite.
    const int rogue = std::max(0, board.find(bladeEnemy, 2, preferred_[bladeEnemy]));
    const int knight = combo ? std::max(0, board.find(true, 0)) : targetIndex;
    const int mage = std::max(0, board.find(enemyCaster, 1, preferred_[enemyCaster]));
    auto& attacker = board.rows[bladeEnemy][rogue];
    auto& victim = board.rows[!bladeEnemy][knight];
    auto& caster = board.rows[enemyCaster][mage];
    const auto& targetSlot = board.rows[!enemyCaster][targetIndex];
    if (play.usesBlade()) attacker.hero = 2;
    if (play.usesMagic()) caster.hero = 1;
    const Vector2 aimPoint = ultimate ? board.center(!enemyCaster) : targetSlot.feet;
    Facing aim = face(caster.feet, aimPoint);
    if (enemyCaster) aim = {southwest, false};
    else if (std::abs(aimPoint.x - caster.feet.x) < 40) aim = {northeast, false};

    // Approach from the open side of the target's rank. Offset in depth so
    // the blade passes in front of the victim without covering its face.
    const float reach = .60f * attacker.height;
    const Vector2 contactPoint{victim.feet.x + (bladeEnemy ? reach : -reach),
                               victim.feet.y + (bladeEnemy ? -22.f : 22.f)};
    const float castSide = (aim.direction == southwest) != aim.flip ? -1.f : 1.f;
    const float start = play.castStart(), fire = play.fireTime();
    const auto motion = demo::castMotion(now, start, fire);
    const auto emission = demo::castMotion(std::min(now, fire), start, fire);
    const Vector2 wand = wandTip(caster, aim, castSide * emission.tilt, emission.lift);
    const auto targetChest = targetSlot.chest();
    const auto path = icePath(wand, targetChest, caster, targetSlot, board);
    const auto flyDir = Vector2Normalize(Vector2Subtract(targetChest, path.at(.99f)));
    const float magicAge = now - play.hitTime();
    const float bladeAge = now - demo::contact;
    const auto& defenders = teams_[!enemyCaster];
    auto covered = [&](int i) {
        return play.usesMagic() && defenders.covers(targetIndex, play.width(), i);
    };
    auto struck = [&](int i) {
        return play.mode == Mode::lethal ? covered(i) :
               play.usesMagic() && defenders.hits(targetIndex, play.width(), i);
    };
    const float darkness = play.usesMagic() ? demo::phase(now,start,fire) *
                           (1-demo::phase(magicAge,0,.32f)) : 0;
    if (darkness > 0)
        DrawRectangleRec({dx,dy,1920*scale,1080*scale},Fade({18,27,77,255},darkness*(ultimate ? .6f : .35f)));

    BeginMode2D(canvas);
    if (!view_) {
        for (bool enemy : {false, true}) {
            if (enemy && !mirror_) continue;
            for (int i=0; i<teams_[enemy].size; ++i) {
                const auto& s = board.rows[enemy][i];
                if (!s.alive) fx::drawVacancy(s.feet);
                else if (i == preferred_[enemy]) {
                    const Vector2 marker{s.feet.x,s.feet.y+20};
                    DrawPoly(marker,4,12,0,{39,30,56,255});
                    DrawPoly(marker,4,8,0,GOLD);
                }
                if (active && enemy != enemyCaster && covered(i) && now >= start && magicAge < 0)
                    fx::ice_stick::drawTarget(s.feet, now, demo::phase(now,start,fire));
            }
        }
    }
    EndMode2D();
    auto actor = [&](const Slot& unit, int index, bool enemy, Facing facing) {
        Slot slot = unit;
        const int i = slot.hero;
        const bool shooter = play.usesMagic() && &unit == &caster;
        const bool casting = (i == 1 && castPreview) || (shooter && active && play.casting());
        const bool moving = play.usesBlade() && &unit == &attacker;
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
        const bool frost = enemy != enemyCaster && struck(index);
        const bool physical = play.usesBlade() && &unit == &victim;
        const float age = frost ? magicAge : bladeAge;
        const bool hit = (physical || frost) && age >= 0 && age < .32f;
        const bool dying = frost && play.mode == Mode::lethal && age >= 0;
        const float fade = dying ? demo::ease(demo::phase(age,.12f,.72f)) : 0.f;
        if (!unit.alive && (!dying || fade >= 1)) return;
        if (physical) slot.resources[0] -= clock.hpLoss(false);
        if (frost) {
            const float loss = dying ? slot.resources[0] : play.damage()/1000.f;
            slot.resources[0] -= loss*demo::ease(demo::phase(age,0,.22f));
        }
        if (shooter) slot.resources[1] -= play.cost()*demo::phase(now,fire,fire+.2f);
        if (moving) slot.resources[2] -= .2f*demo::phase(now,demo::launch,demo::contact);
        const bool dash = moving && now < demo::landed;
        if (dash) {
            const float travel = clock.travel();
            const auto feet = Vector2Lerp(slot.feet,contactPoint,travel);
            x = dx + feet.x*scale;
            y = dy + feet.y*scale;
            const bool returning = now >= demo::retreat;
            const float arc = returning ? demo::phase(now,demo::retreat,demo::landed) : travel;
            jump = 4*arc*(1-arc)*(returning ? 68 : 28)*scale;
            tilt = (bladeEnemy ? -1 : 1)*(returning ? -7.f : 3.f)*jump/(50*scale);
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
            const Vector2 dir = frost ? (area ? Vector2{0,1} : flyDir) : Vector2{bladeEnemy ? -1.f : 1.f,0};
            const float recoil = 1-age/.32f;
            const float offset = scale*recoil*(18 + 9*std::sin(age*105));
            x += dir.x*offset;
            y += dir.y*offset;
            tilt = dir.x*recoil*7;
        }
        if (dying) {
            tilt += (enemy ? 1 : -1)*68*fade;
            y += fade*12*scale;
        }
        const float w = idleHeight*heightRatio*t.width/t.height;
        const float pivot = flip ? 1 - anchor : anchor;
        DrawEllipse(int(x), int(y - idleHeight*.018f), idleHeight*.26f, idleHeight*.05f,
                    Fade({51,31,44,255}, .31f*(1-fade)));
        const bool flash = hit && age < .085f;
        const auto blend = demo::transition(now);
        if (interpolationAvailable_ && smooth_ && dash && blend.from != blend.to) {
            drawTransition(blend, {x,y-jump}, idleHeight, tilt, flip);
        } else {
            if (flash) BeginShaderMode(flash_);
            DrawTexturePro(t, {0,0,flip ? -float(t.width) : float(t.width),float(t.height)},
                           {x,y-jump,w,h}, {w*pivot,h}, tilt, Fade(WHITE,1-fade));
            if (flash) EndShaderMode();
        }
        if (bars_ && !(dash && now >= demo::launch) && (!dying || age < .24f))
            drawBars(int(dx + slot.feet.x*scale),int(barY),scale,slot,enemy);
    };
    if (view_ > 0) {
        actor({{960,960},700,{.85f,.52f,.46f},view_-1,true}, -1, false, {});
        return;
    }
    auto drawSlot = [&](int index, bool enemy) {
        const auto& slot = board.rows[enemy][index];
        Vector2 target = board.center(!enemy);
        if (slot.hero == 1 && mirror_ && castPreview) {
            int opponent = board.find(!enemy,1);
            if (opponent >= 0) target = board.rows[!enemy][opponent].feet;
        }
        Facing facing = face(slot.feet, target);
        if (!enemy && !(slot.hero == 1 && castPreview) && !IsKeyDown(KEY_C))
            facing = {side, false};
        if (enemy && uniformEnemyFacing_) facing = {southwest, false};
        if (active && &slot == &caster && play.usesMagic() && play.casting()) facing = aim;
        if (active && play.usesBlade() && &slot == &attacker && now < demo::landed)
            facing = {side, bladeEnemy};
        if (!active && IsKeyDown(KEY_F)) facing = {side, enemy};
        actor(slot, index, enemy, facing);
    };
    const bool dashing = active && play.usesBlade() && now < demo::landed;
    for (bool enemy : {true,false}) {
        if (enemy && !mirror_) continue;
        for (int index=0; index<teams_[enemy].size; ++index)
            if (!dashing || enemy != bladeEnemy || index != rogue) drawSlot(index, enemy);
    }
    if (dashing) drawSlot(rogue, bladeEnemy);
    if (!active) return;
    BeginScissorMode(int(dx), int(dy), int(1920*scale), int(1080*scale));
    BeginMode2D(canvas);
    if (play.usesBlade()) {
        fx::sunshine_ice::drawSlash(victim.chest(), bladeAge, bladeEnemy);
        fx::drawDamage(damageFont_, victim.feet, victim.height, bladeAge, false, demo::slashDamage);
    }
    if (play.usesMagic()) {
        if (ultimate) {
            const auto& row = board.rows[!enemyCaster];
            fx::ice_stick::drawUltimate(row.front().feet, row[defenders.size-1].feet, wand, now,
                               iceCast_[southwest].texture, icePop_, enemyCaster);
        } else fx::ice_stick::drawCast(wand, now);
        if (!area) fx::ice_stick::drawIce(path, now);
        for (int i=0; i<defenders.size; ++i) {
            if (!covered(i)) continue;
            const auto& slot = board.rows[!enemyCaster][i];
            if (area) fx::ice_stick::drawRain(slot.feet, slot.height, magicAge, i, struck(i), ultimate);
            if (!struck(i)) continue;
            if (area) fx::drawStatus(slot.feet,slot.height,magicAge,ultimate);
            if (play.mode == Mode::lethal) fx::drawDefeat(slot.feet,magicAge);
            const int damage = play.mode == Mode::lethal ? int(std::round(1000*slot.resources[0])) : play.damage();
            fx::drawDamage(damageFont_, slot.feet,slot.height,magicAge,true,damage);
        }
    }
    EndMode2D();
    EndScissorMode();
}
