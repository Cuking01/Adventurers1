#include <initializer_list>
template <class T> struct Ratings {
    int total;
    constexpr Ratings(std::initializer_list<T> a) : total(0) {
        for (auto v : a)
            total += v;
    }
};
constexpr Ratings mixed{8, 3, 4};
static_assert(mixed.total == 15);
int main() {
    Ratings a({5, 3});
    Ratings b{4, 1};
    return mixed.total + a.total * 10 + b.total;
}
