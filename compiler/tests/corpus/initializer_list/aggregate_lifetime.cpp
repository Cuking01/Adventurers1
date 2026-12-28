#include <initializer_list>

int live = 0, removed = 0;
struct Piece {
    int id;
    Piece(int i) : id(i) { ++live; }
    Piece(const Piece&) = delete;
    ~Piece() {
        --live;
        removed = removed * 10 + id;
    }
};
using Row = std::initializer_list<Piece>;
struct Pair {
    int n;
    Row row;
};
struct Group : Pair {
    Row more;
};
struct Item {
    Row row;
    int n;
};

int main() {
    {
        Group g{{1, {1, 2}}, {3}};
        if (live != 3 || g.row.begin()[1].id != 2 || g.more.begin()->id != 3) return -1;
        auto copy = g;
        if (copy.more.begin() != g.more.begin()) return -2;
        {
            Pair plans[] = {{1, {4}}, {2, {5}}};
            if (live != 5 || plans[1].row.begin()->id != 5) return -3;
        }
        if (live != 3 || removed != 54) return -4;
    }
    if (live != 0 || removed != 54321) return -5;
    removed = 0;
    {
        std::initializer_list<Item> items = {{{2, 3}, 4}, {{5}, 6}};
        if (live != 3 || items.begin()[1].row.begin()->id != 5) return -6;
    }
    if (live != 0 || removed != 532) return -7;
    return removed;
}
