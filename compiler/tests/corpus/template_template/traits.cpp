#include <type_traits>
template <template <class> class Transform, class T> using Result = Transform<T>;
template <template <class> class Transform>
constexpr bool stripsConst = std::is_same_v<Result<Transform, const int>, int>;
static_assert(stripsConst<std::remove_const_t>);
int main() {
    return stripsConst<std::remove_const_t> + stripsConst<std::remove_reference_t>;
}
