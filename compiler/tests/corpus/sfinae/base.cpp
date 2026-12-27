#include <type_traits>
#include <utility>

template <class T, class = void> struct Scorable : std::false_type {};

template <class T>
struct Scorable<T, std::void_t<decltype(std::declval<const T&>().score())>>
    : std::is_same<decltype(std::declval<const T&>().score()), int> {};

template <class T, std::enable_if_t<Scorable<T>::value, int> = 0> int points(const T& x) {
    return x.score();
}

template <class T, std::enable_if_t<!Scorable<T>::value, int> = 0> int points(const T&) {
    return 0;
}

struct Skill {
    int score() const { return 7; }
};
int main() {
    return points(Skill{}) + points(3);
}
