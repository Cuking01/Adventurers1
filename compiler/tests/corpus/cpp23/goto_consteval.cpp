constexpr int score(int n) {
    if consteval {
        return n + 2;
    } else {
        if (n > 3) goto bonus;
        return n;
    bonus:
        return n * 2;
    }
}
static_assert(score(5) == 7);
int main() {
    return score(5);
}
