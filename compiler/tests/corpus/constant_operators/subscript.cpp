struct Slots {
    int values[3];
    constexpr int& operator[](int index) { return values[index]; }
    constexpr int operator[](int index) const { return 2 * values[index]; }
};
constexpr int read(const Slots& slots, int i) {
    return slots[i];
}
constexpr int run() {
    Slots slots{{1, 2, 3}};
    int next = 0;
    slots[++next] += 4;
    return read(slots, next) * 10 + slots[next];
}
static_assert(run() == 126);
static_assert(read(Slots{{4, 5, 6}}, 2) == 12);
int main() {
    return run();
}
