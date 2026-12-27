struct Old {
    static constexpr int step = 3;
};
struct Team : Old {
    constexpr int step(int n) const { return n + Old::step; }
};
struct Fixed : Team {
    static constexpr int step = 9;
};
struct Current : Fixed {
    static constexpr int step(int n) { return Fixed::step + n; }
};

constexpr int total() {
    Current c{};
    auto fn = c.step;
    return fn(c.Fixed::step) + c.Team::step(2) + c.Old::step;
}
static_assert(total() == 26);
int main() {
    return total();
}
