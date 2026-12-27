#include <type_traits>
template <class T> struct Missing {
    using type = typename T::missing;
    static constexpr int n = 3;
};
template <class T> int score(T value) {
    if constexpr (std::is_integral_v<T>)
        return value;
    else
        return Missing<T>::n;
}
int main() {
    return score(21);
}
