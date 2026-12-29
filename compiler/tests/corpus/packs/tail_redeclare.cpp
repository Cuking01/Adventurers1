#include <type_traits>

constexpr int bias = 7;
template<class... A, class R = int, R N = bias> constexpr R total(A... values);
template<class... Args, class Result, Result bias> constexpr Result total(Args... values) {
    return (values + ... + bias);
}

struct Sum {
    template<class... Args, int Default = 6> static constexpr int add(int base = Default);
};
template<class... A, int Rename> constexpr int Sum::add(int x) { return x + sizeof...(A); }
static_assert(total() == 7 && total(1, 2) == 10);
static_assert(Sum::add<>() == 6 && Sum::add<double>(1) == 2);
int main() {
    static_assert(std::is_same_v<decltype(total(3)), int>);
    return total(12, 15) + Sum::add<int, int>();
}
