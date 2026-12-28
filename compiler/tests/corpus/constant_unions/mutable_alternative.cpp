union Entry {
    mutable int count;
    int id;
};
constexpr Entry counter{4};
constexpr int* alias = &counter.count;
static_assert(&counter.count == alias);
constexpr int simulate() {
    const Entry local{2};
    ++local.count;
    Entry copy = local;
    return ++copy.count + local.count;
}
static_assert(simulate() == 7);
int main() {
    *alias += simulate();
    return counter.count;
}
