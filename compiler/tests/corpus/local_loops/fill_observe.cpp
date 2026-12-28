using U = unsigned long long;
// Updating one column still needs the next row's original value.
U strategy(U x, U y) {
    U hp[5] = {11, 13, 17, 19, 23};
    for (U i = 0; i < 5; ++i) {
        hp[i] = x + (hp[(i + 1) % 5] & 255);
        if (i == y) break;
    }
    return hp[(x + y) % 5];
}
int main() {
    U result = 53;
    for (U i = 0; i < 16; ++i)
        result = result * 19 + strategy(i * 7, i / 3);
    return int(result & 65535);
}
