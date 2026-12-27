constexpr int rank(int x) {
    int score = 0;
    for (int i = 0; i < x; ++i) {
        switch (i % 5) {
        case 0:
        case 1:
            continue;
        case 2:
            score += 2;
            break;
        case 3:
            score += 4;
        default:
            ++score;
        }
        if (score > 10) return i;
    }
    return -score;
}

constexpr bool affordable(int cost, int mp) {
    return !cost || (mp >= cost && mp / cost >= 2);
}

static_assert(rank(5) == -8 && rank(15) == 8);
static_assert(affordable(0, 0) && !affordable(7, 10));

int main() {
    return rank(17) + rank(8);
}
