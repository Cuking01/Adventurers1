#include <type_traits>
template<class Element, int N> struct Mark { Element x; };
template<class T> using Duo = Mark<T, 2>;
int main() {
    Duo a{42};
    static_assert(std::is_same_v<decltype(a), Duo<int>>);
    return a.x;
}
