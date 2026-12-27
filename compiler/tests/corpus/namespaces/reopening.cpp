namespace base {
constexpr int run(double) {
    return 1;
}
template <class T> constexpr int score(T) {
    return 3;
}
} // namespace base
namespace fixed {
using base::run;
using base::score;
} // namespace fixed
namespace dynamic {
using namespace base;
}
namespace base {
constexpr int run(int) {
    return 2;
}
template <class T> constexpr int score(T*) {
    return 4;
}
} // namespace base
namespace fixed {
constexpr int tick() {
    return run(3);
}
} // namespace fixed
namespace dynamic {
constexpr int tick() {
    return run(3);
}
} // namespace dynamic
static_assert(fixed::tick() == 1 && dynamic::tick() == 2);
static_assert(fixed::run(3) == 1 && dynamic::run(3) == 2);
int main() {
    int value = 9;
    return fixed::tick() * 1000 + dynamic::tick() * 100 + fixed::score(&value) * 10 + dynamic::score(&value);
}
