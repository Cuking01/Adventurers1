struct View {
    int* first;
    int* last;
    constexpr int* begin() const { return first; }
    constexpr int* end() const { return last; }
    constexpr int& operator[](int index) const { return first[index]; }
};
constexpr View tail(View v) {
    ++v.first;
    return v;
}
constexpr int run() {
    int scores[]{3, 6, 8};
    View items{scores, scores + 3};
    View rest = tail(items);
    ++rest[0];
    int total = 0;
    for (int value : rest)
        total += value;
    return items[0] * 100 + rest[0] * 10 + total;
}
static_assert(run() == 385);
int main() {
    return run();
}
