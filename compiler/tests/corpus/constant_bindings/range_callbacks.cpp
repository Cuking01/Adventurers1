constexpr int rows[]{7, 3, 9};
constexpr const int* start() {
    return rows;
}
constexpr const int* finish() {
    return rows + 3;
}
struct Entries {
    const int* (*begin)();
    const int* (*end)();
};
constexpr int best() {
    int result = -1;
    for (auto v : Entries{start, finish})
        if (v > result) result = v;
    return result;
}
static_assert(best() == 9);
int main() {
    return best();
}
