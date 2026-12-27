#include <type_traits>
int main() {
    auto x = 4;
    using T = decltype(x);
    {
        double x = 1.5;
        return std::is_same_v<T, int>;
    }
}
