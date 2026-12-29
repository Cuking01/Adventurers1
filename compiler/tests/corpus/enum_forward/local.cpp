#include <type_traits>

enum class E { base = 20 };

template <class T> int test(T v) {
    enum class E;
    enum class E { hit = 3 };
    E first = E::hit;
    int n = int(first);
    {
        enum class E : unsigned;
        enum class E : unsigned { hit = 6 };
        static_assert(!std::is_same_v<decltype(first), E>);
        n += int(E::hit);
    }
    return n + int(v);
}

int main() {
    return int(E::base) + test(1) + test(3u);
}
