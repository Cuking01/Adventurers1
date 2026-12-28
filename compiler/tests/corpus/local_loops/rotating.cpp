using U = unsigned long long;

U strategy(U x, U y) {
    U score = 0;
    for (U i = 0; i < 8; ++i) {
        score += x;
        U old = x;
        x = y;
        y = old;
    }
    return score - x;
}

int main() {
    U result = 1;
    for (U i = 0; i < 32; ++i)
        result += strategy(result, i * 7);
    return int(result & 65535);
}
