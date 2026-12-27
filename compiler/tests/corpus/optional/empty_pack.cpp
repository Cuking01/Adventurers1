#include <optional>

int made, live;

struct Stamp {
    int number;
    Stamp() : number(++made) { ++live; }
    Stamp(const Stamp&) = delete;
    Stamp(Stamp&&) = delete;
    ~Stamp() { --live; }
};

int main() {
    {
        std::optional<Stamp> none;
        std::optional<Stamp> first(std::in_place);
        if (none || first->number != 1 || live != 1) return -1;
        auto second = std::make_optional<Stamp>();
        if (second->number != 2 || live != 2) return -2;
        first.emplace();
        if (first->number != 3 || live != 2) return -3;
    }
    if (live != 0 || made != 3) return -4;
    auto zero = std::make_optional<int>();
    *zero = 8;
    zero.emplace();
    return *zero;
}
