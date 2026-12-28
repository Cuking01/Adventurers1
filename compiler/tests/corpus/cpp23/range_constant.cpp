struct Tray {
    int data[3];
    constexpr const int* begin() const { return data; }
    constexpr const int* end() const { return data + 3; }
    constexpr const Tray& get() const { return *this; }
};
constexpr const Tray& view(const Tray& t) {
    return t;
}
constexpr int total(int x) {
    int result = 0;
#if __cpp_range_based_for >= 202211L
    for (int value : view(Tray{{x, x + 1, x + 2}}.get()))
        result += value;
#else
    // Older hosts keep the intermediate alive explicitly.
    Tray saved{{x, x + 1, x + 2}};
    for (int value : view(saved.get()))
        result += value;
#endif
    return result;
}
static_assert(total(3) == 12);
int main() {
    return total(4);
}
