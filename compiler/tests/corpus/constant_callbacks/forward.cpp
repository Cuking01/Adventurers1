using Rule = int (*)(int);
constexpr int cost(int);
constexpr Rule first = &cost;
constexpr int cost(int v) {
    return v + 3;
}
constexpr Rule second = cost;
static_assert(first == second);
static_assert(first(2) == 5);
int main() {
    return (first == second) ? first(4) : 0;
}
