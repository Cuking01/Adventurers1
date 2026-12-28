#include <type_traits>
#include <utility>
struct Field {
    int n;
    constexpr Field(int x) : n(x) {}
    constexpr Field(const Field& x) : n(x.n + 1) {}
    Field(Field&&) = delete;
    constexpr Field& operator=(const Field& x) {
        n = x.n + 2;
        return *this;
    }
    Field& operator=(Field&&) = delete;
};
struct Row {
    Field fields[2];
};
struct Grid {
    Row row;
};
static_assert(!std::is_move_constructible_v<Field>);
static_assert(!std::is_move_assignable_v<Field>);
static_assert(std::is_move_constructible_v<Row>);
static_assert(std::is_move_assignable_v<Row>);
constexpr int score() {
    Grid a{{{3, 7}}};
    Grid b = std::move(a);
    Grid c{{{0, 0}}};
    c = std::move(b);
    return a.row.fields[0].n * 100 + b.row.fields[1].n * 10 + c.row.fields[0].n;
}
static_assert(score() == 386);
int main() {
    return score();
}
