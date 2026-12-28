#include <type_traits>

template <class T> struct View {
    T* data;
    constexpr explicit View(T* p) : data(p) {}
    template <class R, class = std::enable_if_t<std::is_same_v<R, int>>>
    constexpr explicit View(R) : data(nullptr) {}
};

constexpr int read() {
    int value = 12;
    View<int> source(&value);
    View<int> copy = source;
    auto probe = [copy] { return *copy.data; };
    return probe();
}

static_assert(read() == 12);
int main() {
    return read();
}
