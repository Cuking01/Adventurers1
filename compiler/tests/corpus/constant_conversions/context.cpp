struct Gate {
    int n;
    constexpr explicit operator bool() const { return n >= 4; }
    constexpr explicit operator int() const { return n; }
};

static_assert(Gate{5});
static_assert(!Gate{3});
constexpr bool open{Gate{4}};
constexpr bool closed(Gate{2});
constexpr int count(Gate{3});
static_assert(open && !closed && count == 3);
constexpr int choose(Gate gate) {
    if (gate && static_cast<bool>(gate)) return int(gate);
    return gate ? -1 : 7;
}
static_assert(choose(Gate{6}) == 6);
static_assert(choose(Gate{1}) == 7);
int main() {
    if constexpr (Gate{5}) return choose(Gate{9}) + count;
    return 0;
}
