#include <compare>
#include <type_traits>

template<class T, class U, class = void> struct has_result : std::false_type {};
template<class T, class U> struct has_result<T, U, std::void_t<std::compare_three_way_result_t<T, U>>>
    : std::true_type {};

struct Empty {};
struct Penalty {
    int value;
    constexpr int operator<=>(Penalty other) const { return value - other.value; }
};

static_assert(!has_result<Empty, Empty>::value);
static_assert(!has_result<bool, int>::value);
static_assert(!has_result<double, int*>::value);
static_assert(!has_result<int*, double*>::value);
static_assert(!has_result<int Penalty::*, int Penalty::*>::value);
static_assert(has_result<int*, const int*>::value);
static_assert(std::is_same_v<std::compare_three_way_result_t<Penalty>, int>);

int main() {
    int v[] = {3, 4};
    int* begin = v;
    const int* other = v + 1;
    if ((begin <=> other) >= 0) return 1;
    return Penalty{57} <=> Penalty{15};
}
