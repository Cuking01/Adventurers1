#include <initializer_list>
using Row = std::initializer_list<int>;
struct Slots {
    int x;
    Row plans[2];
};
int split(int n) {
    return n * 2;
}
const auto& table = Slots{1, {{split(2), split(3)}, {split(4), split(5)}}};
const Row& get() {
    static const auto& row = Slots{2, {{1, 2}, {split(6), split(7)}}}.plans[1];
    return row;
}
// Force a new frame to overwrite any storage incorrectly kept on the stack.
int scrub(int i) {
    int work[80] = {};
    for (int n = 0; n < 80; ++n)
        work[n] = i + n;
    return work[i];
}
int main() {
    auto& saved = get();
    if (scrub(7) != 14) return -1;
    return table.plans[1].begin()[1] * 100 + saved.begin()[0];
}
