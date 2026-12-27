template <int N>
int weighted(const int* data) {
    if constexpr (N == 0) {
        return 0;
    } else {
        return N * data[0] + weighted<N - 1>(data + 1);
    }
}

int main() {
    int values[] = {5, 1, 4, 2};
    return weighted<4>(values) * 100 + weighted<2>(values) + weighted<0>(nullptr);
}
