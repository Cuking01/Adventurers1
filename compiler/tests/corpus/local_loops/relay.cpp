#include <utility>

using U = unsigned long long;
using Lane = std::pair<U, U>;

U strategy(U x, U y) {
    Lane front{x, y}, back{y, x};
    for (U tick = 0; tick < 5; ++tick) {
        Lane next{3 * front.first + back.second, (back.first + tick) ^ front.second};
        front = back;
        back = next;
    }
    return back.first + front.second;
}

int main() {
    U result = ~0ULL;
    for (U i = 0; i < 32; ++i)
        result = result * 17 + strategy(i, result);
    return int(result & 65535);
}
