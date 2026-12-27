constexpr int score(int n) {
    int total = 0;
    while (int x = n--) {
        if (x == 2) continue;
        total += x;
    }
    for (int i = 3; int x = i; i = x - 1) total += x;
    if (int bound = 9; int extra = total - bound) total += extra;
    switch (int remainder = total % 4) {
    case 0:
        break;
    default:
        total += remainder;
    }
    return total;
}

static_assert(score(3) == 14);
int main() {
    int total = score(3) + score(4);
    if constexpr (const int x = score(3)) total += x;
    if constexpr (constexpr bool active = false) total = 0;
    return total;
}
