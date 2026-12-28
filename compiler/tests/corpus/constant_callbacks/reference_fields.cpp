using Transform = int(int);

constexpr int inc(int x) {
    return x + 1;
}
constexpr int twice(int x) {
    return 2 * x;
}

struct Filter {
    int cost;
    Transform& apply;
};
constexpr Filter stages[] = {{2, twice}, {1, inc}};

constexpr int total(int x) {
    Filter local{3, inc};
    for (const auto& stage : stages)
        x = stage.apply(x) - stage.cost;
    return local.apply(x) + local.cost;
}
static_assert(total(4) == 10);
static_assert(&stages[1].apply == &inc);
int main() {
    Filter copy = stages[0];
    return total(7) + copy.apply(3) + stages[1].apply(10);
}
