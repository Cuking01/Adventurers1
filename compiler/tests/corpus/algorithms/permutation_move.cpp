#include <algorithm>

struct Bid {
    int rank;
    explicit Bid(int n) : rank(n) {}
    Bid(const Bid&) = delete;
    Bid& operator=(const Bid&) = delete;
    Bid(Bid&& next) : rank(next.rank) { next.rank = 0; }
    Bid& operator=(Bid&& next) {
        rank = next.rank;
        next.rank = 0;
        return *this;
    }
};

bool higher(const Bid& a, const Bid& b) {
    return a.rank > b.rank;
}
int code(const Bid* b) {
    return b[0].rank * 1000 + b[1].rank * 100 + b[2].rank * 10 + b[3].rank;
}

int main() {
    Bid queue[] = {Bid(3), Bid(1), Bid(2), Bid(4)};
    auto end = queue + 4;
    if (!std::next_permutation(queue, end, higher)) return -1;
    int next = code(queue);
    if (!std::prev_permutation(queue, end, higher) || code(queue) != 3124) return -2;
    return next;
}
