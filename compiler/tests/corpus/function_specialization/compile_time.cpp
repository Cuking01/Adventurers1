template <int N> constexpr int weight(int value) {
    return N * value;
}
template <> constexpr int weight<0>(int value) {
    return value + 100;
}
static_assert(weight<0>(3) == 103);
static_assert(weight<2>(3) == 6);
int main() {
    return weight<0>(5) + weight<2>(5);
}
