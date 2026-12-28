struct Slot {
    int n;
    constexpr Slot(int x) : n(x) {}
    constexpr Slot(const Slot& other) : n(other.n + 1) {}
};
struct Entry {
    Slot slot;
};
constexpr Entry seed{Slot{2}};
constexpr auto saved = seed;
static_assert(saved.slot.n == 3);
int main() {
    Entry live = saved;
    return live.slot.n;
}
