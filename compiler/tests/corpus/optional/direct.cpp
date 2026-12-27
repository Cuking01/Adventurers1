#include <optional>

int live;

struct Fixed {
    int x;
    explicit Fixed(int value) : x(value) { ++live; }
    Fixed(const Fixed&) = delete;
    Fixed(Fixed&&) = delete;
    ~Fixed() { --live; }
};

int main() {
    std::optional<Fixed> a(7);
    if (live != 1 || a->x != 7) return -1;
    a.reset();
    if (live) return -2;
    std::optional<int> none;
    std::optional<unsigned> skipped(none);
    if (skipped) return -3;
    none = 12;
    const std::optional<unsigned> converted(none);
    if (!converted || *converted != 12) return -4;
    return *converted;
}
