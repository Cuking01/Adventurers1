template <typename T, auto N>
constexpr T sum(const T (&values)[N]) {
    T total = 0;
    for (int i = 0; i < N; ++i) total += values[i];
    return total;
}

constexpr int data[] = {2, 5, 7, 13};
static_assert(sum(data) == 27);
constexpr int test() {
    int local[] = {1, 2, 3};
    for (auto& item : local) item *= 2;
    return sum(local);
}
static_assert(test() == 12);

int main() {
    return test() + sum(data);
}
