#include <utility>

struct Card {
    int value;
    template <class T> constexpr Card& operator=(T&& source) {
        value = source.value + 10;
        return *this;
    }
};
constexpr int read() {
    Card a{3}, b{0};
    b = a;
    int mutableValue = b.value;
    const Card& c = a;
    b = c;
    int frozenValue = b.value;
    b = std::move(a);
    return mutableValue * 10 + frozenValue + b.value;
}
static_assert(read() == 136);
int main() {
    return read();
}
