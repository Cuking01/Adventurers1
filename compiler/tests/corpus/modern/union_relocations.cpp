constexpr int plus(int n) {
    return n + 5;
}
constexpr int scale(int n) {
    return 2 * n;
}
using Fn = int (*)(int);
union Entry {
    int id;
    Fn apply;
    const int* address;
};
constexpr int values[] = {10, 15, 20};
constexpr Entry table[] = {{1}, {.apply = plus}, {.address = values + 1}, {.apply = scale}, {99}};
constexpr auto saved = table[3];
constinit Entry copy[3] = {{100}, {.apply = plus}, {.address = values + 2}};
static_assert(table[1].apply(2) == 7 && *table[2].address == 15);
static_assert(saved.apply(4) == 8 && table[4].id == 99);
int main() {
    int n = table[1].apply(table[0].id) + *table[2].address + table[3].apply(table[4].id);
    return n + copy[0].id + copy[1].apply(3) + *copy[2].address;
}
