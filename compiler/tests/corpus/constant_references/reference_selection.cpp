struct Pair {
    int x, y;
};
struct Slot {
    const int& n;
};

constexpr int compute(bool left) {
    const auto& x = left ? Pair{7, 0}.x : Pair{0, 9}.y;
    const int& other = static_cast<const int&>(x + 1);
    const auto& pair = const_cast<const Pair&&>(Pair{2, 5});
    Slot value{left ? Pair{4, 0}.x : Pair{0, 6}.y};
    return x + other + pair.x + value.n;
}

static_assert(compute(true) == 21);
static_assert(compute(false) == 27);

int main() {
    return compute(true) + compute(false);
}
