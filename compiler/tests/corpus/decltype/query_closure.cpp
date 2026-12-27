#include <type_traits>
int main() {
    int n = 3;
    auto by_value = [=]() { return std::is_same_v<decltype((n)), const int&>; };
    auto by_ref = [&]() { return std::is_same_v<decltype((n)), int&>; };
    auto no_capture = []() { return std::is_same_v<decltype(n), int>; };
    return by_value() * 100 + by_ref() * 10 + no_capture();
}
