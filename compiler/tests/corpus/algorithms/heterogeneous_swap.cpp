#include <algorithm>

namespace game {
struct A { int value; };
struct B { int score; };

void swap(A& a, B& b) {
    int n = a.value;
    a.value = b.score;
    b.score = n;
}
void swap(B& b, A& a) { swap(a, b); }
} // namespace game

int main() {
    game::A a[]{{1}, {2}};
    game::B b[]{{3}, {4}};
    std::iter_swap(b, a);
    std::swap_ranges(a, a + 2, b);
    return 10 * a[1].value + b[1].score;
}
