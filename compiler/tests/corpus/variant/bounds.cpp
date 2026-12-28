#include <variant>

struct Skip {};
struct OnlyNumbers {
    int operator()(int x, int y) const { return x + y; }
};
struct Consume {
    int operator()(int&& x, int&& y) const { return x + y; }
};

#if REJECT_CASE == 17
struct Private : private std::variant<int> {};
#elif REJECT_CASE == 18
struct Mixed : std::variant<int>, std::variant<bool> {};
#elif REJECT_CASE == 19
struct Left : std::variant<int> {};
struct Right : std::variant<int> {};
struct Diamond : Left, Right {};
#elif REJECT_CASE == 20 || REJECT_CASE == 21
struct Count {
    int size;
    explicit Count(std::initializer_list<int> values) : size(values.size()) {}
};
#endif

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
#elif REJECT_CASE == 6
    std::variant<int, double> a = 2, b = 3;
    return std::visit([](auto x, auto y) { return x + y; }, a, b);
#elif REJECT_CASE == 7
    std::variant<int> a = 2;
    std::variant<int, Skip> b = 3;
    return std::visit(OnlyNumbers{}, a, b);
#elif REJECT_CASE == 8
    std::variant<int> a = 2;
    return std::visit<const int&>([](int n) { return n; }, a);
#elif REJECT_CASE == 9
    std::variant<int> a = 2;
    return std::visit<const double&>([](int& n) -> int& { return n; }, a);
#elif REJECT_CASE == 10
    std::variant<int> a = 2;
    return std::visit<int>([](int n) {}, a);
#elif REJECT_CASE == 11
    std::variant<int> a = 2, b = 3;
    return std::visit(Consume{}, a, b);
#elif REJECT_CASE == 12
    std::variant<int> a = 2;
    std::variant<int, Skip> b = 3;
    std::visit<void>(OnlyNumbers{}, a, b);
    return 0;
#elif REJECT_CASE == 13
    return std::invoke_r<int&&>([] { return 42; });
#elif REJECT_CASE == 14
    std::variant<int, Skip> a = 2, b = 3;
    return a == b;
#elif REJECT_CASE == 15
    std::variant<int, bool> a = 2;
    std::variant<bool, int> b = 3;
    return a < b;
#elif REJECT_CASE == 16
    std::variant<int, bool> value = 2;
    return value == 2;
#elif REJECT_CASE == 17
    Private value;
    return std::visit([](int n) { return n; }, value);
#elif REJECT_CASE == 18
    Mixed value;
    return std::visit([](int n) { return n; }, value);
#elif REJECT_CASE == 19
    Diamond value;
    return std::visit([](int n) { return n; }, value);
#elif REJECT_CASE == 20
    std::variant<Count> value(std::in_place_index<0>, {1, 2.0});
    return std::get<0>(value).size;
#elif REJECT_CASE == 21
    std::variant<int, Count> value;
    return value.emplace<Count>({}).size;
#else
    return inspect(0);
#endif
}
