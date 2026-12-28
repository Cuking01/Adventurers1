struct Rank {
    const int& value;
};
struct Entry {
    const Rank& rank;
    const int& bonus;
};
struct Table {
    int values[3];
};
struct Token {
    int&& available;
};
constexpr Rank rows[] = {{3}, {5}};
constexpr Entry entry{{7}, Table{{2, 4, 6}}.values[1]};
constexpr Entry copy = entry;
constexpr Token stock{8};
static_assert(rows[1].value == 5 && entry.rank.value == 7);
static_assert(&entry.bonus == &copy.bonus && &entry.rank.value == &copy.rank.value);
static_assert(&entry.bonus + 1 == &copy.bonus + 1);
int main() {
    stock.available += rows[0].value;
    return stock.available + copy.bonus + entry.rank.value + *(&copy.bonus + 1);
}
