template <int N> constexpr int weights() {
    if constexpr (N > 0) {
        int a[N] = {3};
        a[N - 1] += 7;
        return a[0] + a[N - 1];
    } else {
        return 1;
    }
}
static_assert(weights<0>() == 1);
static_assert(weights<1>() == 20);
int main() {
    return weights<0>() + weights<1>() + weights<3>();
}
