struct Pair { int x, y; };
struct Record : Pair { Pair body; int tag = 9; };

constexpr int score(Record row) {
    return row.x + row.y * 2 + row.body.x * 3 + row.body.y * 5 + row.tag;
}
constexpr Record row{1, 2, 3, 4, 5};
constexpr Pair table[]{1, 2, 3, 4, 5};
static_assert(sizeof(table) == 3 * sizeof(Pair));
static_assert(table[1].y == 4 && table[2].x == 5 && table[2].y == 0);
static_assert(score(row) == 39);
static_assert(score({1, 2, 3, 4}) == 43);

int consume(Record item) { return score(item); }
int consume(int) { return -1; }
int calls;
Pair make() { ++calls; return {3, 4}; }
int main() {
    Pair from{1, 2};
    Pair pairs[]{from, 7, 8, make(), {9, 11}};
    static_assert(sizeof(pairs) == 4 * sizeof(Pair));
    Record values[]{{1, 2, from}, 2, 3, make(), 8};
    int result = consume({1, 2, 3, 4}) + consume({from, make(), 8});
    return result + score(values[0]) + score(values[1]) + pairs[3].y + calls;
}
