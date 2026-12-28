#include <utility>
struct Turn {
    int value;
    constexpr Turn(int n) : value(n) {}
    Turn(const Turn&) = default;
    template <class T> constexpr Turn& operator=(T&& other) {
        value = other.value + 3;
        return *this;
    }
};

constexpr int read() {
    Turn first{4}, second{0};
    second = std::move(first);
    return second.value;
}
static_assert(read() == 7);
int main() {
    return read();
}
