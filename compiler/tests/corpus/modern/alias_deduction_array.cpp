#include <array>
#include <type_traits>
template<class T> using Trio = std::array<T, 3>;
int main() {
    Trio items{1,2,39};
    static_assert(std::is_same_v<decltype(items), Trio<int>>);
    return items[0]+items[1]+items[2];
}
