#include <type_traits>

template<class T> using Plain = typename std::remove_reference<T>::type;
template<class T, int Bonus = Plain<T>::points>
int score(T&&) { return 100 + Bonus; }
int score(double) { return 7; }

struct Trick { enum { points = 6 }; };
enum class Sort { high = 9 };
template<class T> using Label = T;
template<class T> constexpr int rank() { return int(Label<T>::high); }

int main() {
    Trick trick;
    return score(1) + score(trick) + rank<Sort>();
}
