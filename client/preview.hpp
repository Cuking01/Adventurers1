#pragma once

#include <raylib.h>
#include <array>

class Preview {
public:
    Preview() = default;
    Preview(const Preview&) = delete;
    Preview& operator=(const Preview&) = delete;
    ~Preview();

    bool load();
    void update();
    void draw() const;

private:
    Texture2D map_{};
    struct Pose {
        Texture2D texture;
        float anchor; // Boot midpoint as a fraction of cropped width
    };
    using Directions = std::array<Pose, 3>;
    std::array<Directions, 3> idle_{};
    Directions iceCast_{};
    int rotation_ = 0;
    bool uniformEnemyFacing_ = true;
    bool bars_ = true;
    bool mirror_ = true;
    int view_ = 0; // 0 formation, 1..3 individual heroes, 4 map
};
