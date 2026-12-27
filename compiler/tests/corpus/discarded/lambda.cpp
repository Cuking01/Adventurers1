#include <type_traits>
struct Entry {
    using key_type = int;
    int key;
};
int main() {
    auto score = [](auto x) {
        using T = decltype(x);
        if constexpr (std::is_same_v<T, int>)
            return x;
        else {
            typename T::key_type key = x.key;
            return key + 1;
        }
    };
    return score(3) + score(Entry{9});
}
