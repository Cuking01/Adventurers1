struct Slot {
    int value;
    template <class U> constexpr Slot& operator=(U& other) {
        value = other.value + 10;
        return *this;
    }
};
struct Group {
    Slot entries[2];
};

constexpr int read() {
    Group source{{{3}, {5}}}, target{};
    target = source;
    int saved = target.entries[1].value;
    target.entries[1] = source.entries[0];
    return saved + target.entries[1].value;
}
static_assert(read() == 18);
int main() {
    return read();
}
