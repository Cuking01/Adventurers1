#include <variant>

// The CLI also calls inspect with the wrong active alternative.
int inspect(int index) {
    std::variant<int, bool> choice = 17;
    if (index == 1) return std::get<1>(choice);
    if (index == 2) return std::get<bool>(choice);
    return std::get<0>(choice);
}
int main() {
#if REJECT_CASE == 1
    std::variant<int, int> ambiguous;
    return std::get<int>(ambiguous);
#elif REJECT_CASE == 2
    std::variant<int, bool> value;
    return std::get<2>(value);
#elif REJECT_CASE == 3
    std::variant<int, bool> value;
    return std::holds_alternative<double>(value);
#elif REJECT_CASE == 4
    std::variant<int, double> mixed;
    return std::visit([](auto x) { return x; }, mixed);
#elif REJECT_CASE == 5
    std::variant<int, bool&> invalid;
    return 0;
#else
    return inspect(0);
#endif
}
