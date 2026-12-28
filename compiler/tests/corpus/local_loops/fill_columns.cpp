#include <array>
using U = unsigned long long;

U strategy(U x, U y) {
    std::array<U, 5> hp{}, armor{};
    for (int i = 0; i < 5; ++i) {
        hp[i] = (x >> (i * 8)) & 255;
        armor[i] = (y >> (i * 8)) & 255;
    }
    return hp[y % 5] + armor[x % 5];
}

int main() {
    U result = 0;
    for (U i = 0; i < 25; ++i)
        result = result * 11 + strategy(0x2659385970ULL + i, 0x7058492556ULL + i / 5);
    return int(result & 65535);
}
