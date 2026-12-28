#include <initializer_list>
struct Sum {
    int value;
    template <class T> constexpr Sum(std::initializer_list<T> list) : value(0) {
        for (auto item : list)
            value += int(item);
    }
};
struct Score : Sum {
    using Sum::Sum;
    int points = 2 * value;
};
constexpr Score sample{1, 2, 3};
static_assert(sample.points == 12);
int main() {
    return Score{4, 5}.points;
}
