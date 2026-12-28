#include <type_traits>

struct Weight {
    int value;
    template <class T, class = std::enable_if_t<std::is_same_v<T, int>>> constexpr Weight& operator=(T n) {
        value = n + 9;
        return *this;
    }
};

constexpr int read() {
    Weight a{5}, b{0};
    b = a;
    int original = b.value;
    b = 2;
    return original + b.value;
}
static_assert(read() == 16);
int main() {
    return read();
}
