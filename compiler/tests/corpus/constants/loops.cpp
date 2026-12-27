constexpr int sum(int limit, int stride = 2) {
    int total = 0;
    for (int i = 0; ; ++i) {
        if (i > limit) break;
        if (i % stride) continue;
        int weight = i;
        if (i > 4) {
            int weight = 3;
            total += weight;
        }
        total += weight;
    }
    return total;
}

constexpr unsigned digits(unsigned n) {
    unsigned count = 0;
    do {
        n /= 10;
        ++count;
    } while (n);
    return count;
}

static_assert(sum(8) == 26);
static_assert(sum(8, 3) == 12);
static_assert(digits(0) == 1 && digits(1305) == 4);

int main() {
    return sum(13) + static_cast<int>(digits(111));
}
