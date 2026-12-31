#pragma once

#include <raylib.h>
#include "match.hpp"
#include <array>

class Preview {
public:
    Preview() = default;
    Preview(const Preview&) = delete;
    Preview& operator=(const Preview&) = delete;
    ~Preview();

    Font uiFont() const { return matchFont_; }
    bool load();
    void update();
    void draw() const;

private:
    Texture2D map_{};
    Texture2D icePop_{};
    Texture2D copperActions_{};
    struct Pose {
        Texture2D texture;
        float heightRatio; // Cropped pose height relative to the idle sprite
        float anchor; // Boot midpoint as a fraction of cropped width
    };
    using Directions = std::array<Pose, 3>;
    std::array<Directions, 3> idle_{};
    Directions iceCast_{};
    // Idle uses the existing directional texture.
    std::array<Pose, static_cast<int>(demo::AttackPose::idle)> attack_{};
    std::array<Texture2D, 7> motion_{};
    Shader interpolate_{};
    int firstPose_, lastPose_, firstFrame_, lastFrame_, fraction_;
    bool interpolationAvailable_ = false;
    bool smooth_ = true;
    void drawTransition(demo::Transition blend, Vector2 feet, float height, float tilt, bool flip, Color tint = WHITE) const;
    Shader flash_{};
    Font damageFont_{}, matchFont_{};
    std::optional<adventure::mixed::Lineup> lineup_;
    std::optional<demo::Match> match_;
    bool draggingSpeed_ = false;
    void updateSpeed();
    void drawMatch(Camera2D canvas) const;
    demo::Teams teams_{};
    demo::Playback playback_{};
    float idleTime_ = 0;
    std::array<int,2> preferred_{{-1,-1}};
    int rotation_ = 0;
    bool uniformEnemyFacing_ = true;
    bool bars_ = true;
    bool mirror_ = true;
    int view_ = 0; // 0 formation, 1..3 individual heroes, 4 map
};
