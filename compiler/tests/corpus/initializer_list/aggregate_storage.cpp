#include <initializer_list>
using Row = std::initializer_list<int>;
struct Pair {
    int factor;
    Row row;
};
struct Book {
    Pair a[2];
};
int seed = 0;
int split() {
    return ++seed;
}
Book plan{{{1, {split(), split()}}, {2, {split(), split()}}}};
const Book& state() {
    static Book local{{{5, {split(), split()}}, {6, {split(), split()}}}};
    return local;
}
// Force a new frame to overwrite any storage incorrectly kept on the stack.
int scrub(int i) {
    int work[80] = {};
    for (int n = 0; n < 80; ++n)
        work[n] = i + n;
    return work[i];
}
int score(const Book& book, int i) {
    return book.a[0].row.begin()[i] * 10 + book.a[1].row.begin()[i];
}
int main() {
    auto& first = state();
    if (scrub(seed) != 16) return -1;
    return score(plan, 0) * 100 + score(first, 1);
}
