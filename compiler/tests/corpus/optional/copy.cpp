#include <optional>

int copies, assigned, live;

struct Score {
    int points;
    explicit Score(int value) : points(value) { ++live; }
    Score(const Score& other) : points(other.points) {
        ++live;
        ++copies;
    }
    Score& operator=(const Score& other) {
        ++assigned;
        points = other.points;
        return *this;
    }
    ~Score() { --live; }
};

int main() {
    {
        const std::optional<Score> source(std::in_place, 7);
        std::optional<Score> target, none;
        target = source;
        if (live != 2 || copies != 1 || assigned != 0) return -1;
        target->points = 15;
        std::optional<Score> snapshot(target);
        if (snapshot->points != 15 || source->points != 7) return -2;
        target = source;
        if (target->points != 7 || assigned != 1 || copies != 2) return -3;
        snapshot = none;
        if (live != 2 || snapshot) return -4;
        snapshot = source.value();
        target = *snapshot;
        if (live != 3 || assigned != 2 || copies != 3) return -5;
    }
    if (live) return -6;
    return copies * 10 + assigned;
}
