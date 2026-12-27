struct Pair {
    int a, b;
};
struct Wrapper {
    Pair pair;
    int cost;
};
int main() {
    Wrapper value{};
    value = {{2, 3}, 4};
    value.pair = {value.cost + 1, value.pair.b + 3};
    return value.pair.a * 100 + value.pair.b * 10 + value.cost;
}
