constexpr int scores(int seed) {
    int values[5] = {2, 1};
    for (int i = 2; i < 5; ++i)
        values[i] = values[i - 1] + values[i - 2];
    int pos = 1;
    values[pos++] += seed;
    ++values[pos];
    int total = 0;
    for (int n : values) total += n;
    return total;
}

constexpr int result = scores(3);
static_assert(result == 21);

int main() {
    return result + scores(7);
}
