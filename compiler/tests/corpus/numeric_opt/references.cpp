using U = unsigned long long;

U strategy(U x, U y) {
    U& first = x < y ? x : y;
    U& second = x < y ? y : x;
    first += 17;
    y *= 3;
    U price = first;
    second ^= price;
    return x * 11 + y * 13 + first + second;
}

int main() {
    U hash = 0;
    for (U i = 0; i < 16; ++i)
        hash = hash * 7 + strategy(i, 16 - i);
    return int(hash & 65535);
}
