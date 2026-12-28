#include <utility>

struct Slot {
    int n;
    template <class T> constexpr Slot& operator=(const T& source) {
        n = source.n + 8;
        return *this;
    }
};

constexpr int read() {
    Slot a{3}, b{0}, c{0};
    Slot& alias = (c = b = a);
    ++alias.n;
    Slot& other = (std::move(b) = c);
    ++other.n;
    return a.n * 100 + b.n * 10 + c.n;
}

static_assert(read() == 354);
int main() {
    return read();
}
