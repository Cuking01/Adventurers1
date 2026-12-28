using U = unsigned long long;
U strategy(U x, U y) {
    U c[8] = {11, 13, 17, 19, 23, 29, 31, 37};
    for (U i = 2; i < 6; ++i)
        c[i] = (x >> (i * 8)) & 255;
    return c[y & 7];
}

int main() {
    U result = 17;
    for (U i = 0; i < 32; ++i)
        result = result * 19 + strategy(result, i);
    return int(result & 65535);
}
