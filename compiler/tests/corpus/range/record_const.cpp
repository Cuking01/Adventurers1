#include <type_traits>
struct Data {
    int first;
    mutable int second;
    int& third;
};
int main() {
    int z = 9;
    Data record{3, 7, z};
    const auto& [a, b, c] = record;
    static_assert(std::is_same_v<decltype(a), const int>);
    static_assert(std::is_same_v<decltype(b), int>);
    static_assert(std::is_same_v<decltype(c), int&>);
    b += 2;
    c += 3;
    return a + record.second + z;
}
