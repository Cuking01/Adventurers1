#include <type_traits>

struct Counter {
    int value;
    constexpr Counter(int n) : value(n) {}
    template <class U, class = std::enable_if_t<std::is_same_v<U, int>>> constexpr Counter& operator=(U n) {
        value = n + 1;
        return *this;
    }
};

struct Entry {
    Counter count;
};
constexpr int read() {
    Entry source{Counter{23}};
    Entry target{Counter{4}};
    target = source;
    return target.count.value;
}

static_assert(read() == 23);
int main() {
    return read();
}
