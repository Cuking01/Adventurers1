#include <optional>

int built, destroyed;

struct Tile {
    int code;
    Tile(int a, int b, int c, int d, int e, int f)
        : code(a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f) {
        ++built;
    }
    Tile(const Tile&) = delete;
    Tile(Tile&&) = delete;
    ~Tile() { ++destroyed; }
};

int main() {
    {
        std::optional<Tile> first(std::in_place, 1, 2, 3, 4, 5, 6);
        if (built != 1 || destroyed || first->code != 91) return -1;
        Tile& replacement = first.emplace(6, 5, 4, 3, 2, 1);
        if (built != 2 || destroyed != 1 || replacement.code != 56) return -2;
        auto last = std::make_optional<Tile>(1, 1, 1, 1, 1, 1);
        if (built != 3 || destroyed != 1 || last->code != 21) return -3;
    }
    return built * 10 + destroyed;
}
