#include <algorithm>
#include <initializer_list>

template <class T> int unconstrained(T) {
    return 1;
}
template <class T> int count(std::initializer_list<T> a) {
    return static_cast<int>(a.size());
}
template <class T, unsigned N> int length(T (&&)[N]) {
    return static_cast<int>(N);
}
template <class T, unsigned N, unsigned M> int rows(const T (&)[N][M]) {
    return static_cast<int>(N);
}
int modify(int (&a)[2]) {
    return ++a[0];
}
int select(std::initializer_list<int>) {
    return 1;
}
int select(std::initializer_list<double>) {
    return 2;
}

#if REJECT_CASE == 1
int main() {
    return unconstrained({1, 2});
}
#elif REJECT_CASE == 2
int main() {
    return count({1, 2.5});
}
#elif REJECT_CASE == 3
int main() {
    return count({});
}
#elif REJECT_CASE == 4
int main() {
    return count<int>({1, 2.5});
}
#elif REJECT_CASE == 5
int main() {
    return length({1, 2.5});
}
#elif REJECT_CASE == 6
int main() {
    return length({});
}
#elif REJECT_CASE == 7
int main() {
    return length<bool>({1, 2});
}
#elif REJECT_CASE == 8
int main() {
    return rows({{1, 2}, {3, 4, 5}});
}
#elif REJECT_CASE == 9
int main() {
    return modify({1, 2});
}
#elif REJECT_CASE == 10
int main() {
    return select({});
}
#elif REJECT_CASE == 11
constexpr const int* bad(std::initializer_list<int> a) {
    return a.begin();
}
constexpr int use() {
    const int* p = bad({1, 2, 3});
    return *p;
}
static_assert(use() == 1);
int main() {
    return 1;
}
#elif REJECT_CASE == 12
int main() {
    return length<int, 2>({1, 2, 3});
}
#elif REJECT_CASE == 13
int main() {
    return std::min({});
}
#elif REJECT_CASE == 14
template <class T> struct initializer_list {
    T value;
};
template <class T> int fake(initializer_list<T>) {
    return 1;
}
int main() {
    return fake({7});
}
#else
#ifdef __ADVCC__
int empty(int mode) {
    if (mode == 1) return std::min<int>({});
    if (mode == 2) return std::max<int>({});
    return std::minmax<int>({}).first;
}
#endif
int main() {
    return count({1, 2}) + length({1, 2, 3}) + rows({{4, 1}, {2, 6}});
}
#endif
