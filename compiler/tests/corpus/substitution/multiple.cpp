#include <type_traits>
template <class T, class = std::void_t<typename T::value, typename T::kind>> int rank(T t) {
    return t.score;
}
struct Full {
    using value = int;
    using kind = bool;
    int score;
};
struct Missing {
    using value = int;
    int score;
};
int rank(const Missing& m) {
    return m.score * 2;
}
int main() {
    return rank(Full{4}) + rank(Missing{5});
}
